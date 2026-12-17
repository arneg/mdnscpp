#include "DnsSdConnection.h"
#include "DnsSdRef.h"

#include "../../debug.h"

namespace mdnscpp
{
  std::shared_ptr<DnsSdConnection> DnsSdConnection::create(
      EventLoop &loop, DNSServiceErrorType *error)
  {
    DNSServiceRef mainRef = nullptr;
    *error = DNSServiceCreateConnection(&mainRef);

    if (*error != kDNSServiceErr_NoError)
    {
      MDNSCPP_ERROR << "DNSServiceCreateConnection() failed with " << *error
                    << MDNSCPP_ENDL;
      return nullptr;
    }

    return std::make_shared<DnsSdConnection>(loop, mainRef);
  }

  DnsSdConnection::DnsSdConnection(EventLoop &loop, DNSServiceRef mainRef)
      : mainRef_(mainRef)
  {
    watch_ = loop.createWatch(DNSServiceRefSockFD(mainRef_),
        EventLoop::EventType::TYPE_READ,
        [this](EventLoop::EventType) { process(); });
  }

  DnsSdConnection::~DnsSdConnection()
  {
    // Requests hold a shared_ptr to the connection, so all slots have been
    // released.
    watch_ = nullptr;
    for (Slot *slot : slots_)
      delete slot;
    if (mainRef_)
      DNSServiceRefDeallocate(mainRef_);
  }

  DnsSdConnection::Slot *DnsSdConnection::createSlot(DnsSdRef *owner)
  {
    Slot *slot = new Slot{owner};
    slots_.insert(slot);
    return slot;
  }

  void DnsSdConnection::release(Slot *slot)
  {
    slot->owner = nullptr;

    if (mainRef_ && processing_)
    {
      pendingRelease_.push_back(slot);
      return;
    }

    // Without the main ref, the subordinate refs are gone already.
    if (mainRef_ && slot->ref)
      DNSServiceRefDeallocate(slot->ref);
    slots_.erase(slot);
    delete slot;
  }

  void DnsSdConnection::releasePending()
  {
    auto slots = std::move(pendingRelease_);
    pendingRelease_.clear();
    for (Slot *slot : slots)
    {
      if (slot->ref)
        DNSServiceRefDeallocate(slot->ref);
      slots_.erase(slot);
      delete slot;
    }
  }

  void DnsSdConnection::process()
  {
    if (!mainRef_)
      return;

    // A callback may drop the last request and with it the connection.
    auto self = shared_from_this();

    processing_ = true;
    DNSServiceErrorType error = DNSServiceProcessResult(mainRef_);
    processing_ = false;

    if (error == kDNSServiceErr_NoError)
    {
      releasePending();
      return;
    }

    MDNSCPP_ERROR << "DNSServiceProcessResult() failed on the shared "
                     "connection with "
                  << error << MDNSCPP_ENDL;
    failAll(error);
  }

  void DnsSdConnection::failAll(DNSServiceErrorType error)
  {
    // Without closing, the socket stays readable (POLLHUP) and the loop
    // calls process() without end. Deallocating the main ref also
    // deallocates all subordinate refs.
    watch_ = nullptr;
    DNSServiceRefDeallocate(mainRef_);
    mainRef_ = nullptr;
    pendingRelease_.clear();

    // An owner's error handling may close other requests, which then
    // release() their slots. So take one slot at a time.
    while (!slots_.empty())
    {
      Slot *slot = *slots_.begin();
      slots_.erase(slots_.begin());
      DnsSdRef *owner = slot->owner;
      delete slot;
      if (owner)
        owner->onConnectionError(error);
    }
  }
} // namespace mdnscpp
