#pragma once

#include <deque>
#include <memory>
#include <string>
#include <unordered_map>

#include <mdnscpp/CallQueue.h>
#include <mdnscpp/Platform.h>

#include "Win32Registration.h"

namespace mdnscpp
{
  class Win32Platform : public Platform,
                        public std::enable_shared_from_this<Win32Platform>
  {
  public:
    Win32Platform(EventLoop &loop);

    std::shared_ptr<Browser> createBrowser(const std::string &type,
        const std::string &protocol,
        Browser::ResultsChangedCallback onResultsChanged,
        const std::string &domain = "", size_t interfaceIndex = 0,
        IPProtocol ipProtocol = IPProtocol::Both) override;

    std::shared_ptr<Announcement> createAnnouncement(
        AnnouncementOptions options,
        Announcement::StateChangedCallback onStateChanged) override;

    /** Completions of Windows calls are posted to this queue. */
    CallQueue &getQueue() { return queue_; }

    /**
     * Registers the service, after a previous registration with the same
     * name has been withdrawn completely. Registrations of one name never
     * overlap, so Windows cannot mistake the new one for the old one.
     *
     * Two announcements with the same name at the same time are a mistake of
     * the application: the second waits for the first and times out.
     */
    std::shared_ptr<Win32Registration> startRegistration(
        Win32Registration::Service service,
        Win32Registration::Listener *listener);

    /** Called by a registration that is done. */
    void onRegistrationFinished(Win32Registration *registration);

  private:
    struct NameEntry
    {
      // Registered, or being registered or withdrawn.
      std::shared_ptr<Win32Registration> current;
      // Waiting for current to be withdrawn.
      std::deque<std::shared_ptr<Win32Registration>> waiting;
    };

    CallQueue queue_;
    // By Win32Registration::getKey().
    std::unordered_map<std::wstring, NameEntry> names_;
  };
} // namespace mdnscpp
