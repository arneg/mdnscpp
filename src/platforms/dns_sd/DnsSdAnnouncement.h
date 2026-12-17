#pragma once

#include <memory>
#include <string>

#include <dns_sd.h>

#include <mdnscpp/Announcement.h>

#include "DnsSdRef.h"

namespace mdnscpp
{
  class DnsSdPlatform;

  class DnsSdAnnouncement
      : public Announcement,
        DnsSdRef,
        public std::enable_shared_from_this<DnsSdAnnouncement>
  {
  public:
    DnsSdAnnouncement(std::shared_ptr<DnsSdPlatform> platform,
        AnnouncementOptions options, StateChangedCallback onStateChanged);
    ~DnsSdAnnouncement();

    std::string describe() const;

  protected:
    std::shared_ptr<Announcement> getSharedFromThis() override;
    void onRefError(DNSServiceErrorType error) override;

  private:
    void failWith(DNSServiceErrorType error, const std::string &message);
    void onRegisterReply(
        DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name);

    static void registerReplyCallback(DNSServiceRef sdRef,
        DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name,
        const char *regtype, const char *domain, void *context);
  };
} // namespace mdnscpp
