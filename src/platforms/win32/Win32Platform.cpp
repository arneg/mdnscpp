#include "Win32Platform.h"
#include "Win32Browser.h"

#include "../../UnsupportedAnnouncement.h"
#include "../../debug.h"

namespace mdnscpp
{
  Win32Platform::Win32Platform(EventLoop &loop) : Platform(loop) {}

  std::shared_ptr<Browser> Win32Platform::createBrowser(const std::string &type,
      const std::string &protocol,
      Browser::ResultsChangedCallback onResultsChanged,
      const std::string &domain, size_t interfaceIndex, IPProtocol ipProtocol)
  {
    return std::make_shared<Win32Browser>(shared_from_this(), type, protocol,
        onResultsChanged, domain, interfaceIndex, ipProtocol);
  }

  // TODO: Not implemented yet.
  std::shared_ptr<Announcement> Win32Platform::createAnnouncement(
      AnnouncementOptions options,
      Announcement::StateChangedCallback onStateChanged)
  {
    return std::make_shared<UnsupportedAnnouncement>(PlatformType::Win32,
        std::move(options), std::move(onStateChanged), loop_);
  }
} // namespace mdnscpp
