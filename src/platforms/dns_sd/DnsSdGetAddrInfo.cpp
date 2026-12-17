#include "DnsSdGetAddrInfo.h"

#include "../../sockAddrToIPProtocol.h"
#include "../../sockAddrToString.h"
#include "DnsSdBrowser.h"
#include "DnsSdPlatform.h"
#include "DnsSdResolve.h"

#include <mdnscpp/BrowseResult.h>

#include "../../debug.h"
#include "../../guardCallback.h"

#include <netdb.h>

#include <arpa/inet.h>

namespace mdnscpp
{
  static DNSServiceProtocol getDnsServiceProtocol(IPProtocol proto)
  {
    switch (proto)
    {
    case IPProtocol::IPv4:
      return kDNSServiceProtocol_IPv4;
    case IPProtocol::IPv6:
      return kDNSServiceProtocol_IPv6;
    case IPProtocol::Both:
      return kDNSServiceProtocol_IPv4 | kDNSServiceProtocol_IPv6;
    }

    return 0;
  }

  static bool isInetAddress(const struct sockaddr *address)
  {
    return address &&
           (address->sa_family == AF_INET || address->sa_family == AF_INET6);
  }

  DnsSdGetAddrInfo::DnsSdGetAddrInfo(std::shared_ptr<DnsSdResolve> resolve,
      size_t interfaceIndex, const std::string &hostname, uint16_t port)
      : DnsSdRef(resolve->getPlatform()), resolve_(resolve),
        interfaceIndex_(interfaceIndex), hostname_(hostname), port_(port)
  {
    MDNSCPP_INFO << describe() << " created " << MDNSCPP_ENDL;

    auto browser = resolve->getBrowser();
    if (!browser)
    {
      MDNSCPP_ERROR << describe() << " cannot start: parent browser is gone."
                    << MDNSCPP_ENDL;
      return;
    }

    const DNSServiceProtocol protocol =
        getDnsServiceProtocol(browser->getIPProtocol());
    auto error =
        start([&](DNSServiceRef *sdRef, DNSServiceFlags flags, void *context) {
          return DNSServiceGetAddrInfo(sdRef, flags,
              static_cast<uint32_t>(interfaceIndex), protocol, hostname.c_str(),
              getAddrInfoResultCallback, context);
        });

    if (kDNSServiceErr_NoError != error)
    {
      MDNSCPP_ERROR << describe() << " DNSServiceGetAddrInfo failed with error "
                    << error << MDNSCPP_ENDL;
    }
  }

  DnsSdGetAddrInfo::~DnsSdGetAddrInfo()
  {
    MDNSCPP_INFO << "~" << describe() << MDNSCPP_ENDL;
  }

  std::string DnsSdGetAddrInfo::describe() const
  {
    std::string result = "DnsSdGetAddrInfo(";
    result += "if ";
    result += std::to_string(interfaceIndex_);
    result += ", ";
    result += hostname_;
    result += ")";
    return result;
  }

  std::shared_ptr<DnsSdResolve> DnsSdGetAddrInfo::getResolve()
  {
    return resolve_.lock();
  }

  void DnsSdGetAddrInfo::onResult(DNSServiceFlags flags,
      uint32_t interfaceIndexIndex, DNSServiceErrorType errorCode,
      const char *hostname, const struct sockaddr *address, uint32_t ttl)
  {
    // Apple documents the other parameters as undefined when errorCode is
    // non-zero (e.g. a host with no AAAA record).
    if (errorCode != kDNSServiceErr_NoError)
    {
      MDNSCPP_ERROR << describe() << ".onResult() failed with error "
                    << errorCode << MDNSCPP_ENDL;
      return;
    }

    if (!isInetAddress(address))
    {
      MDNSCPP_ERROR << describe()
                    << ".onResult() ignored: missing or non-IP address."
                    << MDNSCPP_ENDL;
      return;
    }

    auto ipAddress = sockAddrToString(address);
    MDNSCPP_INFO << describe() << ".onResult(" << ipAddress << ")"
                 << MDNSCPP_ENDL;

    // Without kDNSServiceFlagsAdd the address is no longer valid. Dropping
    // its removal context removes the corresponding result.
    if (!(flags & kDNSServiceFlagsAdd))
    {
      resultRemovalContext_.erase(ipAddress);
      return;
    }

    if (!hostname)
    {
      MDNSCPP_ERROR << describe() << ".onResult() ignored: missing hostname."
                    << MDNSCPP_ENDL;
      return;
    }

    addResult(hostname, ipAddress, sockAddrToIPProtocol(address));
  }

  void DnsSdGetAddrInfo::addResult(const std::string &hostname,
      const std::string &ipAddress, IPProtocol ipProtocol)
  {
    auto resolve = getResolve();
    if (!resolve)
      return;

    auto browser = resolve->getBrowser();
    if (!browser)
      return;

    // The new result is added before the old one is removed, so the address
    // never drops out of the browser's results.
    resultRemovalContext_[ipAddress] =
        browser->addResult(std::make_shared<BrowseResult>(
            resolve->getTxtRecords(), browser->getType(),
            browser->getProtocol(), resolve->getName(), resolve->getDomain(),
            hostname, ipAddress, resolve->getInterface(), ipProtocol, port_));
  }

  void DnsSdGetAddrInfo::refresh(uint16_t port)
  {
    port_ = port;

    auto resolve = getResolve();
    if (!resolve)
      return;

    auto browser = resolve->getBrowser();
    if (!browser)
      return;

    std::vector<
        std::pair<std::string, std::shared_ptr<Browser::ResultRemovalContext>>>
        entries(resultRemovalContext_.begin(), resultRemovalContext_.end());

    for (const auto &[ipAddress, ctx] : entries)
    {
      auto old = ctx->getResult();
      // Keep identity fields; replace TXT and port from the latest resolve.
      resultRemovalContext_[ipAddress] = browser->addResult(
          std::make_shared<BrowseResult>(resolve->getTxtRecords(),
              old->getType(), old->getProtocol(), old->getName(),
              old->getDomain(), old->getHostname(), old->getAddress(),
              old->getInterface(), old->getIPProtocol(), port_));
    }
  }

  void DnsSdGetAddrInfo::getAddrInfoResultCallback(DNSServiceRef sdRef,
      DNSServiceFlags flags, uint32_t interfaceIndexIndex,
      DNSServiceErrorType errorCode, const char *hostname,
      const struct sockaddr *address, uint32_t ttl, void *context)
  {
    guardCallback("DnsSdGetAddrInfo::getAddrInfoResultCallback", [&] {
      auto *ref = fromContext(context);
      if (!ref)
        return;
      static_cast<DnsSdGetAddrInfo *>(ref)->onResult(
          flags, interfaceIndexIndex, errorCode, hostname, address, ttl);
    });
  }
} // namespace mdnscpp
