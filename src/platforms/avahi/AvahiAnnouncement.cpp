#include "AvahiAnnouncement.h"
#include "AvahiPlatform.h"
#include "AvahiUtils.h"

#include "../../alternativeServiceName.h"
#include "../../debug.h"
#include "../../guardCallback.h"

#include <avahi-common/error.h>
#include <avahi-common/strlst.h>
#include <mdnscpp/Error.h>

namespace mdnscpp
{
  namespace
  {
    // Upper bound for picking alternative names after local collisions.
    constexpr int maxRenameAttempts = 100;

    // AvahiStringList with RAII.
    class StringList
    {
    public:
      explicit StringList(const std::vector<TxtRecord> &records)
      {
        // avahi_string_list_add_*() prepends, so the list ends up reversed.
        // That is what Avahi expects when publishing:
        // avahi_string_list_serialize() writes the list in reverse, so the
        // records go out in their original order. (Resolver results, in
        // contrast, are lists in wire order.)
        for (auto it = records.begin(); it != records.end(); ++it)
        {
          // A missing value gives "key", an empty one "key=".
          list_ =
              it->value
                  ? avahi_string_list_add_pair_arbitrary(list_, it->key.c_str(),
                        reinterpret_cast<const uint8_t *>(it->value->data()),
                        it->value->size())
                  : avahi_string_list_add(list_, it->key.c_str());
        }
      }
      ~StringList() { avahi_string_list_free(list_); }

      StringList(const StringList &) = delete;
      StringList &operator=(const StringList &) = delete;

      AvahiStringList *get() const { return list_; }

    private:
      AvahiStringList *list_ = nullptr;
    };

  } // namespace

  AvahiAnnouncement::AvahiAnnouncement(std::shared_ptr<AvahiPlatform> platform,
      AnnouncementOptions options, StateChangedCallback onStateChanged)
      : Announcement(std::move(options), std::move(onStateChanged),
            platform->getEventLoop()),
        platform_(std::move(platform)), currentName_(options_.name)
  {
    MDNSCPP_INFO << describe() << " created" << MDNSCPP_ENDL;
  }

  AvahiAnnouncement::~AvahiAnnouncement()
  {
    clearCallback();
    platform_->removeAnnouncement(this);
    pause();
    MDNSCPP_INFO << describe() << " destroyed" << MDNSCPP_ENDL;
  }

  std::shared_ptr<Announcement> AvahiAnnouncement::getSharedFromThis()
  {
    return shared_from_this();
  }

  std::string AvahiAnnouncement::describe() const
  {
    return "AvahiAnnouncement(" + currentName_ + "." + options_.type + "." +
           options_.protocol + ", port " + std::to_string(options_.port) + ")";
  }

  void AvahiAnnouncement::pause()
  {
    if (group_)
    {
      // Frees the group in the daemon, which withdraws the records. Later
      // requests on the same D-Bus connection are handled after this.
      avahi_entry_group_free(group_);
      group_ = nullptr;
      setRegistering();
      MDNSCPP_INFO << describe() << " withdrawn" << MDNSCPP_ENDL;
    }
  }

  void AvahiAnnouncement::failWithError(int err, const std::string &message)
  {
    MDNSCPP_ERROR << describe() << " " << message << MDNSCPP_ENDL;
    pause();
    fail(PlatformError(PlatformType::Avahi, err, message));
  }

  bool AvahiAnnouncement::unpause()
  {
    if (hasError() || group_)
      return true;

    AvahiClient *client = platform_->getAvahiClient();
    if (!client)
    {
      MDNSCPP_ERROR << describe() << " cannot start: no Avahi client."
                    << MDNSCPP_ENDL;
      return false;
    }

    // The callback can run from within avahi_entry_group_new(), before
    // group_ is set. It uses its group argument.
    AvahiEntryGroup *group =
        avahi_entry_group_new(client, avahiEntryGroupCallback, this);
    if (!group)
    {
      MDNSCPP_ERROR << describe() << " failed to create entry group: "
                    << avahi_strerror(avahi_client_errno(client))
                    << MDNSCPP_ENDL;
      return false;
    }
    group_ = group;

    int err = addService(group);
    if (err != AVAHI_OK)
    {
      failWithError(err,
          err == AVAHI_ERR_COLLISION
              ? std::string("Name conflict")
              : std::string("Failed to add service: ") + avahi_strerror(err));
    }

    return true;
  }

  int AvahiAnnouncement::addService(AvahiEntryGroup *group)
  {
    const std::string type = options_.type + "." + options_.protocol;
    StringList txt(options_.txtRecords);

    for (int attempt = 0;; attempt++)
    {
      int err = avahi_entry_group_add_service_strlst(group,
          toAvahiInterfaceIndex(options_.interfaceIndex), AVAHI_PROTO_UNSPEC,
          static_cast<AvahiPublishFlags>(0), currentName_.c_str(), type.c_str(),
          options_.domain.empty() ? nullptr : options_.domain.c_str(),
          options_.host.empty() ? nullptr : options_.host.c_str(),
          options_.port, txt.get());

      // A service with this name is registered on this machine already.
      if (err == AVAHI_ERR_COLLISION && options_.allowRename &&
          attempt < maxRenameAttempts)
      {
        currentName_ = alternativeServiceName(currentName_);
        MDNSCPP_INFO << describe() << " local collision, renamed"
                     << MDNSCPP_ENDL;
        continue;
      }

      if (err != AVAHI_OK)
        return err;

      return avahi_entry_group_commit(group);
    }
  }

  void AvahiAnnouncement::onGroupState(
      AvahiEntryGroup *group, AvahiEntryGroupState state)
  {
    switch (state)
    {
    case AVAHI_ENTRY_GROUP_ESTABLISHED:
      MDNSCPP_INFO << describe() << " established" << MDNSCPP_ENDL;
      setRegistered(currentName_);
      break;

    case AVAHI_ENTRY_GROUP_COLLISION: {
      // Another host announces this name. The group must not be freed in
      // its own callback, reset() withdraws what is left of it.
      avahi_entry_group_reset(group);

      if (!options_.allowRename)
      {
        MDNSCPP_ERROR << describe() << " name conflict" << MDNSCPP_ENDL;
        fail(PlatformError(
            PlatformType::Avahi, AVAHI_ERR_COLLISION, "Name conflict"));
        break;
      }

      currentName_ = alternativeServiceName(currentName_);
      MDNSCPP_INFO << describe() << " collision, renamed" << MDNSCPP_ENDL;
      setRegistering();

      int err = addService(group);
      if (err != AVAHI_OK)
      {
        avahi_entry_group_reset(group);
        fail(PlatformError(PlatformType::Avahi, err,
            std::string("Failed to add service: ") + avahi_strerror(err)));
      }
      break;
    }

    case AVAHI_ENTRY_GROUP_FAILURE: {
      AvahiClient *client = avahi_entry_group_get_client(group);
      int err = client ? avahi_client_errno(client) : AVAHI_ERR_FAILURE;
      MDNSCPP_ERROR << describe() << " failed: " << avahi_strerror(err)
                    << MDNSCPP_ENDL;
      fail(PlatformError(PlatformType::Avahi, err,
          std::string("Avahi entry group failed: ") + avahi_strerror(err)));
      break;
    }

    case AVAHI_ENTRY_GROUP_UNCOMMITED:
    case AVAHI_ENTRY_GROUP_REGISTERING:
      break;
    }
  }

  void AvahiAnnouncement::avahiEntryGroupCallback(
      AvahiEntryGroup *group, AvahiEntryGroupState state, void *userdata)
  {
    guardCallback("AvahiAnnouncement::avahiEntryGroupCallback", [&] {
      reinterpret_cast<AvahiAnnouncement *>(userdata)->onGroupState(
          group, state);
    });
  }
} // namespace mdnscpp
