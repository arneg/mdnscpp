#pragma once

#include <functional>
#include <memory>

#include <dns_sd.h>

#include "DnsSdConnection.h"

namespace mdnscpp
{
  class DnsSdPlatform;

  /**
   * One request (browse, resolve, ...) on the platform's shared connection.
   */
  class DnsSdRef
  {
  public:
    explicit DnsSdRef(std::shared_ptr<DnsSdPlatform> platform);
    virtual ~DnsSdRef();

    DnsSdRef(const DnsSdRef &) = delete;
    DnsSdRef &operator=(const DnsSdRef &) = delete;

    /**
     * Ends the request. No callbacks arrive afterwards, also not while the
     * connection is processing replies.
     */
    void close();

    std::shared_ptr<DnsSdPlatform> getPlatform() const;

    // False if the request was never started, failed to start or has been
    // closed.
    bool ok() const { return slot_ != nullptr; }

  protected:
    std::shared_ptr<DnsSdPlatform> platform_;

    /**
     * Makes the DNSService* call: must pass sdRef, flags and context through
     * unchanged and return its error.
     */
    using StartFunction = std::function<DNSServiceErrorType(
        DNSServiceRef *sdRef, DNSServiceFlags flags, void *context)>;

    /**
     * Starts the request on the shared connection, closing a previous one.
     * Returns the error of creating the connection or of the call. The
     * request is not ok() after an error.
     */
    DNSServiceErrorType start(const StartFunction &startFunction);

    /**
     * Returns the request a callback belongs to, or nullptr if it was
     * closed. Callbacks must ignore the reply in that case.
     */
    static DnsSdRef *fromContext(void *context);

    /**
     * Closes the request and calls onRefError(). Can be used from within a
     * callback.
     */
    void failFromCallback(DNSServiceErrorType error);

    /**
     * Called after the request was closed because of an error, either of the
     * request (failFromCallback()) or of the connection, for example when
     * mDNSResponder restarted.
     */
    virtual void onRefError(DNSServiceErrorType error);

  private:
    friend class DnsSdConnection;

    std::shared_ptr<DnsSdConnection> connection_;
    DnsSdConnection::Slot *slot_ = nullptr;

    // Called by the connection after it failed. The slot is gone already.
    void onConnectionError(DNSServiceErrorType error);
  };
} // namespace mdnscpp
