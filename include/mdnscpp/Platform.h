#pragma once

#include <functional>
#include <memory>
#include <string>

#include "Announcement.h"
#include "Browser.h"
#include "EventLoop.h"

namespace mdnscpp
{
  class Platform
  {
  public:
    Platform(EventLoop &loop);
    virtual ~Platform() = default;

    /**
     * Starts browsing for services.
     *
     * See validateBrowseArguments() (validation.h) for the accepted values.
     * Invalid arguments throw std::out_of_range (interfaceIndex) or
     * std::invalid_argument (all others) when exceptions are enabled.
     */
    virtual std::shared_ptr<Browser> createBrowser(const std::string &type,
        const std::string &protocol,
        Browser::ResultsChangedCallback onResultsChanged,
        const std::string &domain = "", size_t interfaceIndex = 0,
        IPProtocol ipProtocol = IPProtocol::Both) = 0;

    /**
     * Announces a service. The announcement is withdrawn when the last
     * shared_ptr to it is destroyed.
     *
     * See validateAnnouncementArguments() (validation.h) for the accepted
     * values. Invalid arguments throw std::out_of_range (port,
     * interfaceIndex) or std::invalid_argument (all others) when exceptions
     * are enabled. Failures of the platform are reported through the
     * callback, see Announcement::getError().
     */
    virtual std::shared_ptr<Announcement> createAnnouncement(
        AnnouncementOptions options,
        Announcement::StateChangedCallback onStateChanged) = 0;

    EventLoop &getEventLoop() const;

  protected:
    EventLoop &loop_;
  };

  std::shared_ptr<Platform> createPlatform(EventLoop &loop);
} // namespace mdnscpp
