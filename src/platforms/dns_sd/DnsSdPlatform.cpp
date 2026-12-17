#include "DnsSdPlatform.h"
#include "DnsSdAnnouncement.h"
#include "DnsSdBrowser.h"
#include "DnsSdRef.h"

#include <dns_sd.h>

#include "../../debug.h"

namespace mdnscpp
{
  DnsSdPlatform::DnsSdPlatform(EventLoop &loop) : Platform(loop) {}

  std::shared_ptr<Browser> DnsSdPlatform::createBrowser(const std::string &type,
      const std::string &protocol,
      Browser::ResultsChangedCallback onResultsChanged,
      const std::string &domain, size_t interfaceIndex, IPProtocol ipProtocol)
  {
    return std::make_shared<DnsSdBrowser>(shared_from_this(), type, protocol,
        onResultsChanged, domain, interfaceIndex, ipProtocol);
  }

  std::shared_ptr<Announcement> DnsSdPlatform::createAnnouncement(
      AnnouncementOptions options,
      Announcement::StateChangedCallback onStateChanged)
  {
    return std::make_shared<DnsSdAnnouncement>(
        shared_from_this(), std::move(options), std::move(onStateChanged));
  }

  std::shared_ptr<DnsSdConnection> DnsSdPlatform::getConnection(
      DNSServiceErrorType *error)
  {
    auto connection = connection_.lock();

    if (connection && connection->ok())
      return connection;

    connection = DnsSdConnection::create(loop_, error);
    connection_ = connection;
    return connection;
  }
} // namespace mdnscpp
