#pragma once

#include <memory>
#include <unordered_set>
#include <vector>

#include <dns_sd.h>

#include <mdnscpp/EventLoop.h>

namespace mdnscpp
{
  /**
   * A shared connection to the daemon (DNSServiceCreateConnection), used
   * with kDNSServiceFlagsShareConnection.
   *
   * All requests on one connection go through the same socket, so the
   * daemon handles them in the order they were made. A registration that
   * was deallocated is gone before a new registration with the same name
   * arrives, which is not guaranteed with one socket per request.
   */
  class DnsSdConnection : public std::enable_shared_from_this<DnsSdConnection>
  {
  public:
    class Client
    {
    public:
      /**
       * The connection failed. All subordinate refs are invalid, the client
       * must drop them without deallocating.
       */
      virtual void onConnectionError(DNSServiceErrorType error) = 0;

    protected:
      ~Client() = default;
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

    /**
     * Deallocates a subordinate ref. While a reply is processed this is
     * deferred until DNSServiceProcessResult() has returned.
     */
    void release(DNSServiceRef ref);

    void addClient(Client *client);
    void removeClient(Client *client);

  private:
    DNSServiceRef mainRef_;
    std::shared_ptr<EventLoop::Watch> watch_;
    std::unordered_set<Client *> clients_;
    std::vector<DNSServiceRef> pendingRelease_;
    bool processing_ = false;

    void process();
    void releasePending();
    void close();
  };
} // namespace mdnscpp
