#pragma once

#include <memory>
#include <string>

#include <mdnscpp/Announcement.h>

#include "Win32Registration.h"

namespace mdnscpp
{
  class Win32Platform;

  /**
   * An announcement with DnsServiceRegister().
   *
   * Windows does not report name conflicts, so allowRename has no effect.
   */
  class Win32Announcement
      : public Announcement,
        Win32Registration::Listener,
        public std::enable_shared_from_this<Win32Announcement>
  {
  public:
    Win32Announcement(std::shared_ptr<Win32Platform> platform,
        AnnouncementOptions options, StateChangedCallback onStateChanged);
    ~Win32Announcement();

  protected:
    std::shared_ptr<Announcement> getSharedFromThis() override;
    void onRegistrationDone(DWORD status, const std::string &message) override;

  private:
    std::shared_ptr<Win32Platform> platform_;
    std::shared_ptr<Win32Registration> registration_;
    std::string currentName_;

    void start();
    void failWith(DWORD status, const std::string &message);
  };
} // namespace mdnscpp
