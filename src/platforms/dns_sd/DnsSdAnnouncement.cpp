#include "DnsSdAnnouncement.h"

#include "../../debug.h"
#include "../../guardCallback.h"
#include "DnsSdPlatform.h"

#include <mdnscpp/Error.h>

#include <arpa/inet.h>

namespace mdnscpp
{
  namespace
  {
    // TXTRecordRef with RAII.
    class TxtRecordBuffer
    {
    public:
      TxtRecordBuffer() { TXTRecordCreate(&ref_, 0, nullptr); }
      ~TxtRecordBuffer() { TXTRecordDeallocate(&ref_); }

      TxtRecordBuffer(const TxtRecordBuffer &) = delete;
      TxtRecordBuffer &operator=(const TxtRecordBuffer &) = delete;

      DNSServiceErrorType set(const TxtRecord &record)
      {
        // A missing value gives "key", an empty one "key=".
        if (!record.value)
          return TXTRecordSetValue(&ref_, record.key.c_str(), 0, nullptr);

        return TXTRecordSetValue(&ref_, record.key.c_str(),
            static_cast<uint8_t>(record.value->size()), record.value->data());
      }

      uint16_t length() const { return TXTRecordGetLength(&ref_); }
      const void *bytes() const { return TXTRecordGetBytesPtr(&ref_); }

    private:
      TXTRecordRef ref_;
    };
  } // namespace

  DnsSdAnnouncement::DnsSdAnnouncement(std::shared_ptr<DnsSdPlatform> platform,
      AnnouncementOptions options, StateChangedCallback onStateChanged)
      : Announcement(std::move(options), std::move(onStateChanged),
            platform->getEventLoop()),
        DnsSdRef(platform)
  {
    MDNSCPP_INFO << "DnsSdAnnouncement()" << MDNSCPP_ENDL;

    TxtRecordBuffer txt;
    for (const auto &record : options_.txtRecords)
    {
      DNSServiceErrorType error = txt.set(record);
      if (error != kDNSServiceErr_NoError)
      {
        failWith(error,
            "TXTRecordSetValue failed with error " + std::to_string(error));
        return;
      }
    }

    const std::string regType = options_.type + "." + options_.protocol;
    const DNSServiceFlags extraFlags =
        options_.allowRename ? 0 : kDNSServiceFlagsNoAutoRename;

    DNSServiceErrorType error =
        start([&](DNSServiceRef *sdRef, DNSServiceFlags flags, void *context) {
          return DNSServiceRegister(sdRef, flags | extraFlags,
              static_cast<uint32_t>(options_.interfaceIndex),
              options_.name.c_str(), regType.c_str(),
              options_.domain.empty() ? nullptr : options_.domain.c_str(),
              options_.host.empty() ? nullptr : options_.host.c_str(),
              htons(options_.port), txt.length(), txt.bytes(),
              registerReplyCallback, context);
        });

    if (error != kDNSServiceErr_NoError)
    {
      failWith(error,
          "DNSServiceRegister failed with error " + std::to_string(error));
    }
  }

  DnsSdAnnouncement::~DnsSdAnnouncement()
  {
    MDNSCPP_INFO << "~DnsSdAnnouncement()" << MDNSCPP_ENDL;
    clearCallback();
    // ~DnsSdRef() withdraws the records (goodbye packets). Later requests on
    // the shared connection are handled after this.
  }

  std::string DnsSdAnnouncement::describe() const
  {
    return "DnsSdAnnouncement(" + getName() + "." + options_.type + "." +
           options_.protocol + ", port " + std::to_string(options_.port) + ")";
  }

  std::shared_ptr<Announcement> DnsSdAnnouncement::getSharedFromThis()
  {
    return shared_from_this();
  }

  void DnsSdAnnouncement::failWith(
      DNSServiceErrorType error, const std::string &message)
  {
    MDNSCPP_ERROR << describe() << " " << message << MDNSCPP_ENDL;
    close();
    fail(PlatformError(PlatformType::DnsSd, error, message));
  }

  void DnsSdAnnouncement::onRefError(DNSServiceErrorType error)
  {
    // The request is closed already.
    fail(PlatformError(PlatformType::DnsSd, error,
        error == kDNSServiceErr_NameConflict
            ? std::string("Name conflict")
            : "DNSServiceRegister stopped with error " +
                  std::to_string(error)));
  }

  void DnsSdAnnouncement::onRegisterReply(
      DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name)
  {
    if (errorCode != kDNSServiceErr_NoError)
    {
      // e.g. kDNSServiceErr_NameConflict with kDNSServiceFlagsNoAutoRename.
      failFromCallback(errorCode);
      return;
    }

    if (flags & kDNSServiceFlagsAdd)
    {
      MDNSCPP_INFO << describe() << " registered as " << (name ? name : "")
                   << MDNSCPP_ENDL;
      setRegistered(name ? name : options_.name);
    }
    else
    {
      // The name was lost, e.g. to a conflict, and is probed again.
      MDNSCPP_INFO << describe() << " lost its registration" << MDNSCPP_ENDL;
      setRegistering();
    }
  }

  void DnsSdAnnouncement::registerReplyCallback(DNSServiceRef,
      DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name,
      const char *, const char *, void *context)
  {
    guardCallback("DnsSdAnnouncement::registerReplyCallback", [&] {
      auto *ref = fromContext(context);
      if (!ref)
        return;
      static_cast<DnsSdAnnouncement *>(ref)->onRegisterReply(
          flags, errorCode, name);
    });
  }
} // namespace mdnscpp
