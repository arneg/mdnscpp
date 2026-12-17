#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "Error.h"
#include "EventLoop.h"
#include "TxtRecord.h"

namespace mdnscpp
{
  /**
   * Describes a service to announce. See validateAnnouncementArguments()
   * (validation.h) for the accepted values.
   */
  struct AnnouncementOptions
  {
    /** Instance name, e.g. "My App". */
    std::string name;
    /** Service type, e.g. "_http". */
    std::string type;
    /** "_tcp" or "_udp". */
    std::string protocol;
    uint16_t port = 0;
    std::vector<TxtRecord> txtRecords;
    /** Empty means the default domain ("local"). */
    std::string domain;
    /**
     * Target host of the SRV record. Empty means this machine. The host must
     * resolve, the platform does not announce addresses for it.
     */
    std::string host;
    /** 0 means all interfaces. */
    size_t interfaceIndex = 0;
    /**
     * On a name conflict, register under a new name such as "My App (2)"
     * instead of failing. getName() returns the name in use.
     *
     * Windows does not report conflicts, there this has no effect. Avoiding
     * duplicate names, also within one process, is up to the application.
     */
    bool allowRename = true;
  };

  /**
   * An announced service. Destroying the last shared_ptr withdraws the
   * announcement.
   *
   * An announcement with the same name can be created right after the
   * previous one was destroyed. It is not seen as a conflict with the old
   * one, even where withdrawing is asynchronous.
   */
  class Announcement
  {
  public:
    enum class State : uint8_t
    {
      /** Probing for the name or waiting for the platform. */
      Registering,
      /**
       * The service is announced under getName(). A conflict found later,
       * also with a registration made on this machine shortly afterwards,
       * can move it back to Registering and then rename it (or fail it,
       * without allowRename).
       */
      Registered,
      /** Stopped for good, see getError(). Create a new one to retry. */
      Failed,
    };

    /**
     * Called on the event loop when the state or the name changed. Changes
     * that happen in quick succession are reported once.
     */
    using StateChangedCallback =
        std::function<void(std::shared_ptr<Announcement>)>;

    Announcement(AnnouncementOptions options,
        StateChangedCallback onStateChanged, EventLoop &loop);
    virtual ~Announcement() = default;

    Announcement(const Announcement &) = delete;
    Announcement &operator=(const Announcement &) = delete;

    State getState() const { return state_; }

    /**
     * The registered name. Equals getOptions().name unless the service was
     * renamed after a conflict.
     */
    const std::string &getName() const { return name_; }

    const AnnouncementOptions &getOptions() const { return options_; }

    bool hasError() const { return error_.has_value(); }

    /** Requires hasError(). */
    const PlatformError &getError() const;

  protected:
    const AnnouncementOptions options_;

    virtual std::shared_ptr<Announcement> getSharedFromThis() = 0;

    /** Records a successful registration under name. */
    void setRegistered(const std::string &name);

    /** Back to Registering, e.g. while probing for a new name. */
    void setRegistering();

    /**
     * Records a fatal platform error and notifies. First call wins. The
     * caller must withdraw the registration itself.
     */
    void fail(PlatformError error);

    /** Used by destructors to suppress notifications. */
    void clearCallback() { onStateChanged_ = nullptr; }

  private:
    StateChangedCallback onStateChanged_;
    std::shared_ptr<EventLoop::Timeout> notifyTimer_;
    bool notifyPending_ = false;
    State state_ = State::Registering;
    std::string name_;
    std::optional<PlatformError> error_;

    void notify();
    void triggerNotify();
  };

  static inline const char *describeAnnouncementState(Announcement::State state)
  {
    switch (state)
    {
    case Announcement::State::Registering:
      return "registering";
    case Announcement::State::Registered:
      return "registered";
    case Announcement::State::Failed:
      return "failed";
    }
    return "unknown";
  }
} // namespace mdnscpp
