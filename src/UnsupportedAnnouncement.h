#pragma once

#include <memory>

#include <mdnscpp/Announcement.h>

namespace mdnscpp
{
  /**
   * Placeholder for platforms without announcement support. Fails right
   * away, the error is reported through the callback.
   */
  class UnsupportedAnnouncement
      : public Announcement,
        public std::enable_shared_from_this<UnsupportedAnnouncement>
  {
  public:
    UnsupportedAnnouncement(PlatformType platform, AnnouncementOptions options,
        StateChangedCallback onStateChanged, EventLoop &loop)
        : Announcement(std::move(options), std::move(onStateChanged), loop)
    {
      fail(PlatformError(platform, 0,
          "Announcements are not supported on this platform yet."));
    }

    ~UnsupportedAnnouncement() { clearCallback(); }

  protected:
    std::shared_ptr<Announcement> getSharedFromThis() override
    {
      return shared_from_this();
    }
  };
} // namespace mdnscpp
