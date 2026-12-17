#include "debug.h"
#include "guardCallback.h"
#include "throw.h"
#include <mdnscpp/Announcement.h>
#include <mdnscpp/validation.h>
#include <utility>

namespace mdnscpp
{
  Announcement::Announcement(AnnouncementOptions options,
      StateChangedCallback onStateChanged, EventLoop &loop)
      : options_(std::move(options)),
        onStateChanged_(std::move(onStateChanged)),
        notifyTimer_(loop.createTimeout(EventLoop::TimeoutDisabled{},
            [this](EventLoop::Timeout &) { notify(); })),
        name_(options_.name)
  {
    if (auto error = validateAnnouncementArguments(options_))
    {
      if (error->argument ==
              AnnouncementArgumentError::Argument::InterfaceIndex ||
          error->argument == AnnouncementArgumentError::Argument::Port)
      {
        MDNSCPP_THROW(std::out_of_range, error->message);
      }
      else
      {
        MDNSCPP_THROW(std::invalid_argument, error->message);
      }
    }
  }

  const PlatformError &Announcement::getError() const
  {
    MDNSCPP_ASSERT(error_);
    return *error_;
  }

  void Announcement::setRegistered(const std::string &name)
  {
    if (error_)
      return;
    if (state_ == State::Registered && name_ == name)
      return;
    state_ = State::Registered;
    name_ = name;
    triggerNotify();
  }

  void Announcement::setRegistering()
  {
    if (error_ || state_ == State::Registering)
      return;
    state_ = State::Registering;
    triggerNotify();
  }

  void Announcement::fail(PlatformError error)
  {
    if (error_)
      return;
    error_ = std::move(error);
    state_ = State::Failed;
    triggerNotify();
  }

  void Announcement::notify()
  {
    notifyPending_ = false;
    if (!onStateChanged_)
      return;

    guardCallback(
        "Announcement::notify", [&] { onStateChanged_(getSharedFromThis()); });
  }

  void Announcement::triggerNotify()
  {
    if (!onStateChanged_ || notifyPending_)
      return;
    notifyPending_ = true;
    notifyTimer_->updateImmediate();
  }
} // namespace mdnscpp
