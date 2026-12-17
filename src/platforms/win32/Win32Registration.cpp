#include "Win32Registration.h"
#include "Win32Platform.h"

#include "../../debug.h"
#include "fromWideString.h"

#include <cwctype>

namespace mdnscpp
{
  namespace
  {
    // How long DnsServiceRegister() and DnsServiceDeRegister() may take. A
    // registration that has not even started after this time fails, too.
    constexpr long timeoutSeconds = 30;

    std::wstring toLower(std::wstring s)
    {
      for (auto &c : s)
        c = static_cast<wchar_t>(std::towlower(c));
      return s;
    }
  } // namespace

  Win32Registration::Win32Registration(
      Win32Platform &platform, Service service, Listener *listener)
      : platform_(platform), service_(std::move(service)),
        key_(toLower(service_.fullName)), listener_(listener),
        timer_(
            platform.getEventLoop().createTimeout(EventLoop::TimeoutDisabled{},
                [this](EventLoop::Timeout &) { onTimeout(); }))
  {
    // Covers waiting for the name as well as the registration.
    armTimer();
  }

  Win32Registration::~Win32Registration()
  {
    MDNSCPP_INFO << describe() << " destroyed" << MDNSCPP_ENDL;
    if (instance_)
      DnsServiceFreeInstance(instance_);
  }

  std::string Win32Registration::describe() const
  {
    return "Win32Registration(" +
           fromWideString(service_.fullName).value_or("?") + ")";
  }

  void Win32Registration::armTimer()
  {
    struct timeval time{};
    time.tv_sec = timeoutSeconds;
    timer_->update(EventLoop::TimeoutRelative{time});
  }

  void Win32Registration::notify(DWORD status, const std::string &message)
  {
    if (status != ERROR_SUCCESS)
    {
      MDNSCPP_ERROR << describe() << " " << message << MDNSCPP_ENDL;
      stopping_ = true;
    }

    // Once only.
    Listener *listener = listener_;
    listener_ = nullptr;
    if (listener)
      listener->onRegistrationDone(status, message);
  }

  void Win32Registration::begin()
  {
    if (state_ != State::Waiting)
      return;

    state_ = State::Registering;
    keepAlive_ = platform_.shared_from_this();
    armTimer();

    std::vector<PCWSTR> keys, values;
    for (const auto &key : service_.txtKeys)
      keys.push_back(key.c_str());
    for (const auto &value : service_.txtValues)
      values.push_back(value.c_str());

    instance_ = DnsServiceConstructInstance(service_.fullName.c_str(),
        service_.hostName.c_str(), nullptr, nullptr, service_.port, 0, 0,
        static_cast<DWORD>(keys.size()), keys.empty() ? nullptr : keys.data(),
        values.empty() ? nullptr : values.data());

    if (!instance_)
    {
      DWORD error = GetLastError();
      post(&Win32Registration::onRegisterComplete,
          error != ERROR_SUCCESS ? error : ERROR_OUTOFMEMORY);
      return;
    }

    request_ = {};
    request_.Version = DNS_QUERY_REQUEST_VERSION1;
    request_.InterfaceIndex = static_cast<ULONG>(service_.interfaceIndex);
    request_.pServiceInstance = instance_;
    request_.pRegisterCompletionCallback = registerCallback;
    request_.pQueryContext = this;
    request_.hCredentials = nullptr;
    request_.unicastEnabled = FALSE;

    MDNSCPP_INFO << describe() << " registering" << MDNSCPP_ENDL;
    DWORD status = DnsServiceRegister(&request_, nullptr);

    // Anything else is an error without a callback. ERROR_SUCCESS is not
    // documented, the callback might still come, so it is waited for.
    if (status != DNS_REQUEST_PENDING && status != ERROR_SUCCESS)
      post(&Win32Registration::onRegisterComplete, status);
  }

  void Win32Registration::stop()
  {
    auto self = shared_from_this();

    listener_ = nullptr;
    if (stopping_)
      return;
    stopping_ = true;

    switch (state_)
    {
    case State::Waiting:
      finish();
      break;
    case State::Registered:
      deregister();
      break;
    case State::Registering:
      // Withdrawn once the registration has completed.
    case State::Deregistering:
    case State::Done:
      break;
    }
  }

  void Win32Registration::deregister()
  {
    state_ = State::Deregistering;
    keepAlive_ = platform_.shared_from_this();
    armTimer();

    request_.pRegisterCompletionCallback = deregisterCallback;

    MDNSCPP_INFO << describe() << " deregistering" << MDNSCPP_ENDL;
    DWORD status = DnsServiceDeRegister(&request_, nullptr);

    if (status != DNS_REQUEST_PENDING && status != ERROR_SUCCESS)
      post(&Win32Registration::onDeregisterComplete, status);
  }

  void Win32Registration::finish()
  {
    state_ = State::Done;
    timer_->update(EventLoop::TimeoutDisabled{});
    // May drop the last reference to this object. Callers hold one.
    platform_.onRegistrationFinished(this);
  }

  void Win32Registration::abandon()
  {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      abandoned_ = true;
    }

    MDNSCPP_ERROR << describe()
                  << " Windows did not answer in time, giving up on it."
                  << MDNSCPP_ENDL;

    // Leaked on purpose: a late callback still has a valid context, and
    // the request and instance it refers to stay valid.
    new std::shared_ptr<Win32Registration>(shared_from_this());

    // Released after finish(), which still uses the platform.
    auto keepAlive = std::move(keepAlive_);
    finish();
  }

  void Win32Registration::onTimeout()
  {
    auto self = shared_from_this();
    timeouts_++;

    switch (state_)
    {
    case State::Waiting:
      notify(ERROR_TIMEOUT, "Timed out waiting for another announcement "
                            "with the same name to be withdrawn.");
      finish();
      break;

    case State::Registering:
      if (timeouts_ == 1)
      {
        // Fail now, but wait once more for the callback. If it comes, the
        // service is withdrawn again.
        notify(ERROR_TIMEOUT, "DnsServiceRegister did not complete in time.");
        armTimer();
      }
      else
      {
        abandon();
      }
      break;

    case State::Deregistering:
      abandon();
      break;

    case State::Registered:
    case State::Done:
      break;
    }
  }

  void Win32Registration::onRegisterComplete(DWORD status)
  {
    // keepAlive is released before self, after the platform was used.
    auto self = shared_from_this();
    auto keepAlive = std::move(keepAlive_);

    if (abandoned_ || state_ != State::Registering)
      return;

    timer_->update(EventLoop::TimeoutDisabled{});

    if (status != ERROR_SUCCESS)
    {
      notify(status,
          "DnsServiceRegister failed with error " + std::to_string(status));
      finish();
      return;
    }

    if (stopping_)
    {
      deregister();
      return;
    }

    MDNSCPP_INFO << describe() << " registered" << MDNSCPP_ENDL;
    state_ = State::Registered;
    notify(ERROR_SUCCESS, "");
  }

  void Win32Registration::onDeregisterComplete(DWORD status)
  {
    auto self = shared_from_this();
    auto keepAlive = std::move(keepAlive_);

    if (abandoned_ || state_ != State::Deregistering)
      return;

    if (status != ERROR_SUCCESS)
    {
      MDNSCPP_ERROR << describe() << " DnsServiceDeRegister failed with error "
                    << status << MDNSCPP_ENDL;
    }
    else
    {
      MDNSCPP_INFO << describe() << " deregistered" << MDNSCPP_ENDL;
    }

    finish();
  }

  void Win32Registration::post(
      void (Win32Registration::*handler)(DWORD), DWORD status)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (abandoned_)
      return;

    // The platform keeps this object until the handler has run, and
    // keepAlive_ keeps the platform and its queue.
    platform_.getQueue().schedule(
        [this, handler, status]() { (this->*handler)(status); });
  }

  // Runs on a Windows thread.
  //
  // instance is not freed: whether it is a copy owned by the caller is not
  // documented. The request's own instance is freed by the destructor.
  VOID WINAPI Win32Registration::registerCallback(
      DWORD status, PVOID context, PDNS_SERVICE_INSTANCE)
  {
    static_cast<Win32Registration *>(context)->post(
        &Win32Registration::onRegisterComplete, status);
  }

  VOID WINAPI Win32Registration::deregisterCallback(
      DWORD status, PVOID context, PDNS_SERVICE_INSTANCE)
  {
    static_cast<Win32Registration *>(context)->post(
        &Win32Registration::onDeregisterComplete, status);
  }
} // namespace mdnscpp
