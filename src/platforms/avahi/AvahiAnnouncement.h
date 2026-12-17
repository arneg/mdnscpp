#pragma once

#include <memory>
#include <string>

#include <avahi-client/publish.h>

#include <mdnscpp/Announcement.h>

namespace mdnscpp
{
  class AvahiPlatform;

  /**
   * An announcement as an Avahi entry group.
   *
   * The group only exists while the Avahi client is running. The platform
   * pauses all announcements when the client goes away (daemon restart, host
   * name collision) and unpauses them when it is running again, which
   * registers the service again under the current name.
   */
  class AvahiAnnouncement
      : public Announcement,
        public std::enable_shared_from_this<AvahiAnnouncement>
  {
  public:
    AvahiAnnouncement(std::shared_ptr<AvahiPlatform> platform,
        AnnouncementOptions options, StateChangedCallback onStateChanged);
    ~AvahiAnnouncement();

    std::string describe() const;

    /** Withdraws the service and frees the entry group. */
    void pause();

    /**
     * Creates the entry group and registers the service. Returns false if
     * that fails, the error is in the client's errno. Does not throw: it is
     * also called from the Avahi client callback. An announcement that
     * already failed is left alone and this returns true.
     */
    bool unpause();

    /** Withdraws the service and records a fatal error. */
    void failWithError(int err, const std::string &message);

  protected:
    std::shared_ptr<Announcement> getSharedFromThis() override;

  private:
    std::shared_ptr<AvahiPlatform> platform_;
    AvahiEntryGroup *group_ = nullptr;
    // The name to register. Differs from options_.name after a rename.
    std::string currentName_;

    /**
     * Adds the service to the (empty) group and commits it. Picks a new
     * name on a local collision if allowed. Returns an Avahi error code.
     */
    int addService(AvahiEntryGroup *group);
    void renameAfterCollision();

    void onGroupState(AvahiEntryGroup *group, AvahiEntryGroupState state);

    static void avahiEntryGroupCallback(
        AvahiEntryGroup *group, AvahiEntryGroupState state, void *userdata);
  };
} // namespace mdnscpp
