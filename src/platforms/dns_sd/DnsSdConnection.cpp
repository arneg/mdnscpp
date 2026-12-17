#include "DnsSdConnection.h"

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
    // Clients hold a shared_ptr to the connection, so none are left.
    close();
  }

  void DnsSdConnection::release(DNSServiceRef ref)
  {
    if (!ref || !mainRef_)
      return;

    if (processing_)
      pendingRelease_.push_back(ref);
    else
      DNSServiceRefDeallocate(ref);
  }

  void DnsSdConnection::addClient(Client *client) { clients_.insert(client); }

  void DnsSdConnection::removeClient(Client *client) { clients_.erase(client); }

  void DnsSdConnection::releasePending()
  {
    auto refs = std::move(pendingRelease_);
    pendingRelease_.clear();
    for (DNSServiceRef ref : refs)
      DNSServiceRefDeallocate(ref);
  }

  void DnsSdConnection::close()
  {
    watch_ = nullptr;
    // Deallocating the main ref also deallocates all subordinate refs.
    pendingRelease_.clear();
    if (mainRef_)
    {
      DNSServiceRefDeallocate(mainRef_);
      mainRef_ = nullptr;
    }
  }

  void DnsSdConnection::process()
  {
    if (!mainRef_)
      return;

    // A callback may drop the last client and with it the connection.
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

    // Without closing, the socket stays readable (POLLHUP) and the loop
    // calls process() without end.
    close();

    auto clients = std::move(clients_);
    clients_.clear();
    for (Client *client : clients)
      client->onConnectionError(error);
  }
} // namespace mdnscpp
