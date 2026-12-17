#pragma once

#include <unordered_map>
#include <utility>

#include <dns_sd.h>

#include <mdnscpp/Platform.h>

#include "DnsSdConnection.h"
#include "DnsSdRef.h"

namespace mdnscpp
{
  class DnsSdPlatform : public Platform,
                        public std::enable_shared_from_this<DnsSdPlatform>
  {
  public:
    DnsSdPlatform(EventLoop &loop);

    std::shared_ptr<Browser> createBrowser(const std::string &type,
        const std::string &protocol,
        Browser::ResultsChangedCallback onResultsChanged,
        const std::string &domain = "", size_t interfaceIndex = 0,
        IPProtocol ipProtocol = IPProtocol::Both) override;

    std::shared_ptr<Announcement> createAnnouncement(
        AnnouncementOptions options,
        Announcement::StateChangedCallback onStateChanged) override;

    /**
     * The connection shared by all announcements. Returns nullptr and sets
     * *error if the daemon cannot be reached.
     */
    std::shared_ptr<DnsSdConnection> getConnection(DNSServiceErrorType *error);

  private:
    // Owned by the announcements using it. A new one is created once all
    // are gone or it failed.
    std::weak_ptr<DnsSdConnection> connection_;
  };
} // namespace mdnscpp
