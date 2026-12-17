#include "DnsSdRef.h"
#include "DnsSdPlatform.h"

#include "../../debug.h"

namespace mdnscpp
{
  DnsSdRef::DnsSdRef(std::shared_ptr<DnsSdPlatform> platform)
      : platform_(std::move(platform))
  {
  }

  DnsSdRef::~DnsSdRef() { close(); }

  void DnsSdRef::close()
  {
    if (slot_)
    {
      connection_->release(slot_);
      slot_ = nullptr;
    }
    connection_ = nullptr;
  }

  std::shared_ptr<DnsSdPlatform> DnsSdRef::getPlatform() const
  {
    return platform_;
  }

  DNSServiceErrorType DnsSdRef::start(const StartFunction &startFunction)
  {
    close();

    DNSServiceErrorType error = kDNSServiceErr_NoError;
    auto connection = platform_->getConnection(&error);
    if (!connection)
      return error;

    DnsSdConnection::Slot *slot = connection->createSlot(this);
    // Shared connection: sdRef starts as a copy of the main ref and is
    // replaced by the subordinate ref.
    DNSServiceRef sdRef = connection->getMainRef();
    error = startFunction(&sdRef, kDNSServiceFlagsShareConnection, slot);

    if (error != kDNSServiceErr_NoError)
    {
      connection->release(slot);
      return error;
    }

    slot->ref = sdRef;
    slot_ = slot;
    connection_ = std::move(connection);
    return kDNSServiceErr_NoError;
  }

  DnsSdRef *DnsSdRef::fromContext(void *context)
  {
    return static_cast<DnsSdConnection::Slot *>(context)->owner;
  }

  void DnsSdRef::failFromCallback(DNSServiceErrorType error)
  {
    MDNSCPP_ERROR << "DNSService operation failed with " << error
                  << MDNSCPP_ENDL;
    close();
    onRefError(error);
  }

  void DnsSdRef::onRefError(DNSServiceErrorType) {}

  void DnsSdRef::onConnectionError(DNSServiceErrorType error)
  {
    slot_ = nullptr;
    connection_ = nullptr;
    onRefError(error);
  }
} // namespace mdnscpp
