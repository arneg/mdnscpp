#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <mdnscpp/EventLoop.h>

#include <WinSock2.h>
#include <Windows.h>
// windows.h comes first.
#include <WinDNS.h>

namespace mdnscpp
{
  class Win32Platform;

  /**
   * One DnsServiceRegister() / DnsServiceDeRegister() cycle of a service.
   *
   * Both calls complete asynchronously on a Windows thread, and the request
   * and instance must stay valid until they did. So this object outlives the
   * announcement that created it: the platform keeps it until the service
   * has been withdrawn (or Windows did not answer in time).
   *
   * Lifecycle, all on the event loop:
   *
   *   Waiting       the platform has not handed out the name yet, because a
   *                 registration with the same name is still being
   *                 withdrawn. Windows might otherwise see both at once.
   *   Registering   DnsServiceRegister() is pending.
   *   Registered    announced. stop() withdraws it.
   *   Deregistering DnsServiceDeRegister() is pending.
   *   Done          the platform has dropped it.
   *
   * stop() during Registering withdraws the service once the registration
   * completed. DnsServiceRegisterCancel() is not used: whether the callback
   * still runs after it is not documented.
   */
  class Win32Registration
      : public std::enable_shared_from_this<Win32Registration>
  {
  public:
    class Listener
    {
    public:
      /**
       * Called once: with ERROR_SUCCESS when registered, otherwise with the
       * error. Not called after Win32Registration::stop().
       */
      virtual void onRegistrationDone(
          DWORD status, const std::string &message) = 0;

    protected:
      ~Listener() = default;
    };

    struct Service
    {
      /** <name>.<type>.<protocol>.<domain> */
      std::wstring fullName;
      std::wstring hostName;
      uint16_t port = 0;
      std::vector<std::wstring> txtKeys;
      std::vector<std::wstring> txtValues;
      size_t interfaceIndex = 0;
    };

    Win32Registration(
        Win32Platform &platform, Service service, Listener *listener);
    ~Win32Registration();

    Win32Registration(const Win32Registration &) = delete;
    Win32Registration &operator=(const Win32Registration &) = delete;

    /** The name in lower case, used by the platform to order registrations. */
    const std::wstring &getKey() const { return key_; }

    /** True once stop() was called or the registration failed. */
    bool isStopping() const { return stopping_; }

    /** Called by the platform once the name is free. */
    void begin();

    /** Detaches the listener and withdraws the service. */
    void stop();

    std::string describe() const;

  private:
    enum class State : uint8_t
    {
      Waiting,
      Registering,
      Registered,
      Deregistering,
      Done,
    };

    Win32Platform &platform_;
    const Service service_;
    const std::wstring key_;
    Listener *listener_;
    State state_ = State::Waiting;
    bool stopping_ = false;
    int timeouts_ = 0;

    PDNS_SERVICE_INSTANCE instance_ = nullptr;
    DNS_SERVICE_REGISTER_REQUEST request_{};
    std::shared_ptr<EventLoop::Timeout> timer_;

    // Keeps the platform, and with it the queue the Windows callback posts
    // to, alive while a call is pending.
    std::shared_ptr<Win32Platform> keepAlive_;

    // Set when Windows did not answer in time. The object is then never
    // freed, and a late callback does nothing. Protected by mutex_, as the
    // callback runs on a Windows thread.
    std::mutex mutex_;
    bool abandoned_ = false;

    void armTimer();
    void onTimeout();
    void notify(DWORD status, const std::string &message);
    void deregister();
    void finish();
    void abandon();
    void onRegisterComplete(DWORD status);
    void onDeregisterComplete(DWORD status);
    void post(void (Win32Registration::*handler)(DWORD), DWORD status);

    static VOID WINAPI registerCallback(
        DWORD status, PVOID context, PDNS_SERVICE_INSTANCE instance);
    static VOID WINAPI deregisterCallback(
        DWORD status, PVOID context, PDNS_SERVICE_INSTANCE instance);
  };
} // namespace mdnscpp
