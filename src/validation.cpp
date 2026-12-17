#include <mdnscpp/validation.h>

#include <algorithm>
#include <cstdint>

namespace mdnscpp
{
  namespace
  {
    // Limits from RFC 1035 / RFC 6335 / RFC 6763.
    constexpr size_t maxServiceNameLength = 15;
    constexpr size_t maxLabelLength = 63;
    // Length of a name in presentation format, without the trailing dot.
    constexpr size_t maxNameLength = 253;
    constexpr size_t maxInterfaceIndex = 0x7FFFFFFF;
    // One TXT entry is a length byte followed by "key=value".
    constexpr size_t maxTxtEntryLength = 255;
    // Limit of the TXTRecordRef API (dns_sd.h).
    constexpr size_t maxTxtLength = 0xFFFF;

    bool isServiceNameChar(char c)
    {
      return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
             (c >= '0' && c <= '9') || c == '-';
    }

    // Strict: rejects overlong encodings, surrogates and values above
    // U+10FFFF.
    bool isValidUtf8(const std::string &s)
    {
      size_t i = 0;
      const size_t n = s.size();

      while (i < n)
      {
        const unsigned char c = static_cast<unsigned char>(s[i]);

        if (c < 0x80)
        {
          i++;
          continue;
        }

        size_t length;
        uint32_t codePoint;

        if (c >= 0xC2 && c <= 0xDF)
        {
          length = 2;
          codePoint = c & 0x1F;
        }
        else if (c >= 0xE0 && c <= 0xEF)
        {
          length = 3;
          codePoint = c & 0x0F;
        }
        else if (c >= 0xF0 && c <= 0xF4)
        {
          length = 4;
          codePoint = c & 0x07;
        }
        else
        {
          return false;
        }

        if (i + length > n)
          return false;

        for (size_t k = 1; k < length; k++)
        {
          const unsigned char continuation =
              static_cast<unsigned char>(s[i + k]);
          if ((continuation & 0xC0) != 0x80)
            return false;
          codePoint = (codePoint << 6) | (continuation & 0x3F);
        }

        if (length == 3 &&
            (codePoint < 0x800 || (codePoint >= 0xD800 && codePoint <= 0xDFFF)))
          return false;
        if (length == 4 && (codePoint < 0x10000 || codePoint > 0x10FFFF))
          return false;

        i += length;
      }

      return true;
    }

    // The validators below return an error message, or std::nullopt.
    using Message = std::optional<std::string>;

    Message validateType(const std::string &type)
    {
      const char *message = "type must be '_' followed by 1 to 15 letters, "
                            "digits or hyphens, e.g. '_http'.";

      if (type.size() < 2 || type.size() > 1 + maxServiceNameLength ||
          type[0] != '_')
        return message;

      for (size_t i = 1; i < type.size(); i++)
      {
        if (!isServiceNameChar(type[i]))
          return message;
      }

      return std::nullopt;
    }

    Message validateProtocol(const std::string &protocol)
    {
      if (protocol != "_tcp" && protocol != "_udp")
        return "protocol must be '_tcp' or '_udp'.";

      return std::nullopt;
    }

    bool hasControlCharacter(const std::string &s)
    {
      for (char c : s)
      {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F)
          return true;
      }
      return false;
    }

    // Checks a DNS name in presentation format without escapes. `what` is
    // the argument name used in messages. On success *nameLength is the
    // length without a trailing dot, 0 for the empty name.
    Message validateDnsName(
        const std::string &value, const std::string &what, size_t *nameLength)
    {
      *nameLength = 0;

      // The default is used.
      if (value.empty())
        return std::nullopt;

      std::string name = value;

      // One trailing dot (fully qualified name) is accepted.
      if (name.back() == '.')
        name.pop_back();

      if (name.empty())
        return what + " must not be empty.";

      if (!isValidUtf8(name))
        return what + " is not valid UTF-8.";

      if (hasControlCharacter(name))
        return what + " must not contain control characters.";

      if (name.find('\\') != std::string::npos)
        return what + " must not contain backslashes.";

      if (name.size() > maxNameLength)
        return what + " is too long (at most 253 bytes).";

      size_t labelLength = 0;
      for (char c : name)
      {
        if (c == '.')
        {
          if (labelLength == 0)
            return what + " must not contain empty labels.";
          labelLength = 0;
        }
        else if (++labelLength > maxLabelLength)
        {
          return what + " contains a label longer than 63 bytes.";
        }
      }

      if (labelLength == 0)
        return what + " must not contain empty labels.";

      *nameLength = name.size();
      return std::nullopt;
    }

    Message validateInterfaceIndex(size_t interfaceIndex)
    {
      if (interfaceIndex > maxInterfaceIndex)
        return "interfaceIndex must be between 0 and 2147483647.";
      return std::nullopt;
    }

    Message validateInstanceName(const std::string &name)
    {
      if (name.empty())
        return "name must not be empty.";
      if (name.size() > maxLabelLength)
        return "name is too long (at most 63 bytes).";
      if (!isValidUtf8(name))
        return "name is not valid UTF-8.";
      if (hasControlCharacter(name))
        return "name must not contain control characters.";
      // Not forbidden by RFC 6763, but the win32 API takes the full name
      // as a string, where they would have to be escaped.
      if (name.find('.') != std::string::npos)
        return "name must not contain dots.";
      if (name.find('\\') != std::string::npos)
        return "name must not contain backslashes.";
      return std::nullopt;
    }

    char toLowerAscii(char c)
    {
      return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }

    Message validateTxtRecords(const std::vector<TxtRecord> &records)
    {
      size_t totalSize = 0;

      for (size_t i = 0; i < records.size(); i++)
      {
        const TxtRecord &record = records[i];

        if (record.key.empty())
          return "txtRecords: key must not be empty.";

        for (char c : record.key)
        {
          // RFC 6763 section 6.4: printable US-ASCII except '='.
          if (c < 0x20 || c > 0x7E || c == '=')
            return "txtRecords: key must consist of printable ASCII "
                   "characters other than '='.";
        }

        size_t entrySize = record.key.size();

        if (record.value)
        {
          // Binary values are allowed by RFC 6763, but not every platform
          // API can pass them.
          if (!isValidUtf8(*record.value))
            return "txtRecords: value is not valid UTF-8.";
          if (record.value->find('\0') != std::string::npos)
            return "txtRecords: value must not contain NUL characters.";
          entrySize += 1 + record.value->size();
        }

        if (entrySize > maxTxtEntryLength)
          return "txtRecords: key and value together are too long (at most "
                 "255 bytes).";

        for (size_t k = 0; k < i; k++)
        {
          const std::string &other = records[k].key;
          if (other.size() == record.key.size() &&
              std::equal(other.begin(), other.end(), record.key.begin(),
                  [](char a, char b) {
                    return toLowerAscii(a) == toLowerAscii(b);
                  }))
            return "txtRecords: keys must be unique (ignoring case).";
        }

        totalSize += 1 + entrySize;
      }

      if (totalSize > maxTxtLength)
        return "txtRecords are too long (at most 65535 bytes).";

      return std::nullopt;
    }
  } // namespace

  std::optional<BrowseArgumentError> validateBrowseArguments(
      const std::string &type, const std::string &protocol,
      const std::string &domain, size_t interfaceIndex)
  {
    using Argument = BrowseArgumentError::Argument;

    if (auto message = validateType(type))
      return BrowseArgumentError{Argument::Type, *message};

    if (auto message = validateProtocol(protocol))
      return BrowseArgumentError{Argument::Protocol, *message};

    size_t domainLength;
    if (auto message = validateDnsName(domain, "domain", &domainLength))
      return BrowseArgumentError{Argument::Domain, *message};

    // The name that is actually queried: <type>.<protocol>.<domain>
    if (type.size() + 1 + protocol.size() + 1 + domainLength > maxNameLength)
      return BrowseArgumentError{
          Argument::Domain, "type, protocol and domain together are too long."};

    if (auto message = validateInterfaceIndex(interfaceIndex))
      return BrowseArgumentError{Argument::InterfaceIndex, *message};

    return std::nullopt;
  }

  std::optional<AnnouncementArgumentError> validateAnnouncementArguments(
      const AnnouncementOptions &options)
  {
    using Argument = AnnouncementArgumentError::Argument;

    using Argument = AnnouncementArgumentError::Argument;

    if (auto message = validateInstanceName(options.name))
      return AnnouncementArgumentError{Argument::Name, *message};

    if (auto message = validateType(options.type))
      return AnnouncementArgumentError{Argument::Type, *message};

    if (auto message = validateProtocol(options.protocol))
      return AnnouncementArgumentError{Argument::Protocol, *message};

    if (options.port == 0)
      return AnnouncementArgumentError{
          Argument::Port, "port must be between 1 and 65535."};

    if (auto message = validateTxtRecords(options.txtRecords))
      return AnnouncementArgumentError{Argument::TxtRecords, *message};

    size_t domainLength;
    if (auto message = validateDnsName(options.domain, "domain", &domainLength))
      return AnnouncementArgumentError{Argument::Domain, *message};

    // The announced name: <name>.<type>.<protocol>.<domain>, with "local"
    // as the default domain.
    if (domainLength == 0)
      domainLength = 5;
    if (options.name.size() + 1 + options.type.size() + 1 +
            options.protocol.size() + 1 + domainLength >
        maxNameLength)
      return AnnouncementArgumentError{Argument::Domain,
          "name, type, protocol and domain together are too long."};

    size_t hostLength;
    if (auto message = validateDnsName(options.host, "host", &hostLength))
      return AnnouncementArgumentError{Argument::Host, *message};

    if (auto message = validateInterfaceIndex(options.interfaceIndex))
      return AnnouncementArgumentError{Argument::InterfaceIndex, *message};

    return std::nullopt;
  }
} // namespace mdnscpp
