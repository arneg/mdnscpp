#include "Win32Platform.h"
#include "Win32Announcement.h"
#include "Win32Browser.h"

#include "../../debug.h"

namespace mdnscpp
{
  Win32Platform::Win32Platform(EventLoop &loop) : Platform(loop), queue_(loop)
  {
  }

  std::shared_ptr<Browser> Win32Platform::createBrowser(const std::string &type,
      const std::string &protocol,
      Browser::ResultsChangedCallback onResultsChanged,
      const std::string &domain, size_t interfaceIndex, IPProtocol ipProtocol)
  {
    return std::make_shared<Win32Browser>(shared_from_this(), type, protocol,
        onResultsChanged, domain, interfaceIndex, ipProtocol);
  }

  std::shared_ptr<Announcement> Win32Platform::createAnnouncement(
      AnnouncementOptions options,
      Announcement::StateChangedCallback onStateChanged)
  {
    return std::make_shared<Win32Announcement>(
        shared_from_this(), std::move(options), std::move(onStateChanged));
  }

  std::shared_ptr<Win32Registration> Win32Platform::startRegistration(
      Win32Registration::Service service, Win32Registration::Listener *listener)
  {
    auto registration = std::make_shared<Win32Registration>(
        *this, std::move(service), listener);
    NameEntry &entry = names_[registration->getKey()];

    if (entry.current)
    {
      MDNSCPP_INFO << registration->describe()
                   << " waits for the previous registration" << MDNSCPP_ENDL;
      entry.waiting.push_back(registration);
    }
    else
    {
      entry.current = registration;
      registration->begin();
    }

    return registration;
  }

  void Win32Platform::onRegistrationFinished(Win32Registration *registration)
  {
    auto it = names_.find(registration->getKey());
    if (it == names_.end())
      return;

    NameEntry &entry = it->second;
    std::shared_ptr<Win32Registration> next;

    if (entry.current.get() == registration)
    {
      entry.current = nullptr;

      // Hand the name to the next registration that still wants it.
      while (!entry.waiting.empty() && !next)
      {
        auto waiting = std::move(entry.waiting.front());
        entry.waiting.pop_front();
        if (!waiting->isStopping())
          next = std::move(waiting);
      }
      entry.current = next;
    }
    else
    {
      for (auto waiting = entry.waiting.begin(); waiting != entry.waiting.end();
          ++waiting)
      {
        if (waiting->get() == registration)
        {
          entry.waiting.erase(waiting);
          break;
        }
      }
    }

    if (!entry.current && entry.waiting.empty())
      names_.erase(it);

    // begin() reports failures through the queue, so this does not call
    // back into onRegistrationFinished().
    if (next)
      next->begin();
  }
} // namespace mdnscpp
