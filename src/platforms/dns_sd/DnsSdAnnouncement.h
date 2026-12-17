#pragma once

#include <memory>
#include <string>

#include <dns_sd.h>

#include <mdnscpp/Announcement.h>

#include "DnsSdConnection.h"

namespace mdnscpp
{
  class DnsSdPlatform;

  class DnsSdAnnouncement
      : public Announcement,
        DnsSdConnection::Client,
        public std::enable_shared_from_this<DnsSdAnnouncement>
  {
  public:
    DnsSdAnnouncement(std::shared_ptr<DnsSdPlatform> platform,
        AnnouncementOptions options, StateChangedCallback onStateChanged);
    ~DnsSdAnnouncement();

    std::string describe() const;

  protected:
    std::shared_ptr<Announcement> getSharedFromThis() override;
    void onConnectionError(DNSServiceErrorType error) override;

  private:
    std::shared_ptr<DnsSdPlatform> platform_;
    std::shared_ptr<DnsSdConnection> connection_;
    DNSServiceRef sdRef_ = nullptr;

    void start();
    void stop();
    void failWith(DNSServiceErrorType error, const std::string &message);
    void onRegisterReply(
        DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name);

    static void registerReplyCallback(DNSServiceRef sdRef,
        DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name,
        const char *regtype, const char *domain, void *context);
  };
} // namespace mdnscpp
