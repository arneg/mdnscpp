#include "Win32Announcement.h"
#include "Win32HostName.h"
#include "Win32Platform.h"

#include "../../debug.h"
#include "toWideString.h"

#include <mdnscpp/Error.h>

namespace mdnscpp
{
  namespace
  {
    std::string stripTrailingDot(std::string name)
    {
      if (!name.empty() && name.back() == '.')
        name.pop_back();
      return name;
    }
  } // namespace

  Win32Announcement::Win32Announcement(std::shared_ptr<Win32Platform> platform,
      AnnouncementOptions options, StateChangedCallback onStateChanged)
      : Announcement(std::move(options), std::move(onStateChanged),
            platform->getEventLoop()),
        platform_(std::move(platform)), currentName_(options_.name)
  {
    start();
  }

  Win32Announcement::~Win32Announcement()
  {
    clearCallback();
    // The registration lives on in the platform until the service has been
    // withdrawn.
    if (registration_)
      registration_->stop();
  }

  std::shared_ptr<Announcement> Win32Announcement::getSharedFromThis()
  {
    return shared_from_this();
  }

  void Win32Announcement::failWith(DWORD status, const std::string &message)
  {
    MDNSCPP_ERROR << "Win32Announcement(" << currentName_ << ") " << message
                  << MDNSCPP_ENDL;
    fail(PlatformError(PlatformType::Win32, static_cast<int>(status), message));
  }

  void Win32Announcement::start()
  {
    Win32Registration::Service service;

    std::wstring hostName;
    if (options_.host.empty())
    {
      auto name = getMdnsHostName();
      if (!name)
      {
        failWith(ERROR_NOT_FOUND,
            "Cannot determine the DNS host name of this computer.");
        return;
      }
      service.hostName = std::move(*name);
    }
    else
    {
      // Valid UTF-8, see validateAnnouncementArguments().
      service.hostName =
          toWideString(stripTrailingDot(options_.host)).value_or(L"");
    }

    const std::string suffix =
        "." + options_.type + "." + options_.protocol + "." +
        (options_.domain.empty() ? std::string("local")
                                 : stripTrailingDot(options_.domain));

    service.fullName = toWideString(currentName_ + suffix).value_or(L"");

    // Windows cannot tell a missing value from an empty one.
    for (const auto &record : options_.txtRecords)
    {
      service.txtKeys.push_back(toWideString(record.key).value_or(L""));
      service.txtValues.push_back(
          toWideString(record.value.value_or("")).value_or(L""));
    }

    service.port = options_.port;
    service.interfaceIndex = options_.interfaceIndex;

    registration_ = platform_->startRegistration(std::move(service), this);
  }

  void Win32Announcement::onRegistrationDone(
      DWORD status, const std::string &message)
  {
    if (status == ERROR_SUCCESS)
      setRegistered(currentName_);
    else
      failWith(status, message);
  }
} // namespace mdnscpp
