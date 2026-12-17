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
        platform_(std::move(platform))
  {
    MDNSCPP_INFO << "DnsSdAnnouncement()" << MDNSCPP_ENDL;
    start();
  }

  DnsSdAnnouncement::~DnsSdAnnouncement()
  {
    MDNSCPP_INFO << "~DnsSdAnnouncement()" << MDNSCPP_ENDL;
    clearCallback();
    stop();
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

  void DnsSdAnnouncement::start()
  {
    DNSServiceErrorType error = kDNSServiceErr_NoError;
    connection_ = platform_->getConnection(&error);

    if (!connection_)
    {
      failWith(error, "DNSServiceCreateConnection failed with error " +
                          std::to_string(error));
      return;
    }

    TxtRecordBuffer txt;
    for (const auto &record : options_.txtRecords)
    {
      error = txt.set(record);
      if (error != kDNSServiceErr_NoError)
      {
        failWith(error,
            "TXTRecordSetValue failed with error " + std::to_string(error));
        return;
      }
    }

    const std::string regType = options_.type + "." + options_.protocol;
    DNSServiceFlags flags = kDNSServiceFlagsShareConnection;
    if (!options_.allowRename)
      flags |= kDNSServiceFlagsNoAutoRename;

    // Shared connection: sdRef starts as the main ref and is replaced by the
    // subordinate ref.
    DNSServiceRef sdRef = connection_->getMainRef();
    error = DNSServiceRegister(&sdRef, flags,
        static_cast<uint32_t>(options_.interfaceIndex), options_.name.c_str(),
        regType.c_str(),
        options_.domain.empty() ? nullptr : options_.domain.c_str(),
        options_.host.empty() ? nullptr : options_.host.c_str(),
        htons(options_.port), txt.length(), txt.bytes(), registerReplyCallback,
        this);

    if (error != kDNSServiceErr_NoError)
    {
      failWith(error,
          "DNSServiceRegister failed with error " + std::to_string(error));
      return;
    }

    sdRef_ = sdRef;
    connection_->addClient(this);
  }

  void DnsSdAnnouncement::stop()
  {
    if (!connection_)
      return;

    connection_->removeClient(this);
    // Withdraws the records (goodbye packets) in the daemon. Later requests
    // on the same connection are handled after this.
    connection_->release(sdRef_);
    sdRef_ = nullptr;
    connection_ = nullptr;
  }

  void DnsSdAnnouncement::failWith(
      DNSServiceErrorType error, const std::string &message)
  {
    MDNSCPP_ERROR << describe() << " " << message << MDNSCPP_ENDL;
    stop();
    fail(PlatformError(PlatformType::DnsSd, error, message));
  }

  void DnsSdAnnouncement::onConnectionError(DNSServiceErrorType error)
  {
    // The subordinate ref was deallocated with the connection.
    sdRef_ = nullptr;
    connection_ = nullptr;
    fail(PlatformError(PlatformType::DnsSd, error,
        "DNSServiceRegister stopped with error " + std::to_string(error)));
  }

  void DnsSdAnnouncement::onRegisterReply(
      DNSServiceFlags flags, DNSServiceErrorType errorCode, const char *name)
  {
    if (errorCode != kDNSServiceErr_NoError)
    {
      // kDNSServiceErr_NameConflict with kDNSServiceFlagsNoAutoRename.
      // stop() defers the deallocation, we are inside
      // DNSServiceProcessResult().
      failWith(errorCode, errorCode == kDNSServiceErr_NameConflict
                              ? std::string("Name conflict")
                              : "DNSServiceRegister failed with error " +
                                    std::to_string(errorCode));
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
      reinterpret_cast<DnsSdAnnouncement *>(context)->onRegisterReply(
          flags, errorCode, name);
    });
  }
} // namespace mdnscpp
