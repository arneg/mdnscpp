#pragma once

#include <memory>
#include <unordered_set>
#include <vector>

#include <dns_sd.h>

#include <mdnscpp/EventLoop.h>

namespace mdnscpp
{
  class DnsSdRef;

  /**
   * A shared connection to the daemon (DNSServiceCreateConnection). All
   * requests of a platform use it with kDNSServiceFlagsShareConnection.
   *
   * - One socket for all requests, instead of one per browse, resolve,
   *   getaddrinfo and registration.
   * - The daemon handles requests in the order they were made. A
   *   registration that was withdrawn is gone before a new one with the same
   *   name arrives.
   *
   * Every request has a Slot, which is the context pointer of its callback.
   * Closing a request clears the slot's owner right away, so callbacks that
   * are still queued for it are ignored. The subordinate ref is deallocated
   * after DNSServiceProcessResult() returned, so that this does not depend on
   * whether dns_sd allows deallocating refs from within callbacks.
   */
  class DnsSdConnection : public std::enable_shared_from_this<DnsSdConnection>
  {
  public:
    struct Slot
    {
      DnsSdRef *owner;
      DNSServiceRef ref = nullptr;
    };

    /**
     * Returns nullptr and sets *error if the daemon cannot be reached.
     */
    static std::shared_ptr<DnsSdConnection> create(
        EventLoop &loop, DNSServiceErrorType *error);

    DnsSdConnection(EventLoop &loop, DNSServiceRef mainRef);
    ~DnsSdConnection();

    DnsSdConnection(const DnsSdConnection &) = delete;
    DnsSdConnection &operator=(const DnsSdConnection &) = delete;

    bool ok() const { return mainRef_ != nullptr; }

    /**
     * The ref to pass (as a copy) to a DNSService* call with
     * kDNSServiceFlagsShareConnection. Requires ok().
     */
    DNSServiceRef getMainRef() const { return mainRef_; }

    /** Creates the slot for a new request. Requires ok(). */
    Slot *createSlot(DnsSdRef *owner);

    /**
     * Ends a request and frees its slot: deallocates the subordinate ref,
     * if any. Deferred while a reply is processed.
     */
    void release(Slot *slot);

  private:
    DNSServiceRef mainRef_;
    std::shared_ptr<EventLoop::Watch> watch_;
    std::unordered_set<Slot *> slots_;
    std::vector<Slot *> pendingRelease_;
    bool processing_ = false;

    void process();
    void releasePending();
    void failAll(DNSServiceErrorType error);
  };
} // namespace mdnscpp
