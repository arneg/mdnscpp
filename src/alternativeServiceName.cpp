#include "alternativeServiceName.h"

namespace mdnscpp
{
  namespace
  {
    constexpr size_t maxLabelLength = 63;

    bool isDigit(char c) { return c >= '0' && c <= '9'; }

    // Parses a " (N)" suffix with N >= 2. Returns the length of the base
    // name and sets *number, or returns name.size() if there is none.
    size_t splitSuffix(const std::string &name, unsigned long *number)
    {
      *number = 1;

      if (name.size() < 4 || name.back() != ')')
        return name.size();

      size_t open = name.rfind(" (");
      if (open == std::string::npos)
        return name.size();

      const size_t first = open + 2;
      const size_t last = name.size() - 1;

      // 1 to 9 digits without a leading zero.
      if (first == last || last - first > 9 || name[first] == '0')
        return name.size();

      unsigned long value = 0;
      for (size_t i = first; i < last; i++)
      {
        if (!isDigit(name[i]))
          return name.size();
        value = value * 10 + static_cast<unsigned long>(name[i] - '0');
      }

      if (value < 2)
        return name.size();

      *number = value;
      return open;
    }

    // Shortens s to at most length bytes without splitting a UTF-8
    // character.
    std::string truncateUtf8(const std::string &s, size_t length)
    {
      if (s.size() <= length)
        return s;

      // Continuation bytes are 10xxxxxx.
      while (
          length > 0 && (static_cast<unsigned char>(s[length]) & 0xC0) == 0x80)
        length--;

      return s.substr(0, length);
    }
  } // namespace

  std::string alternativeServiceName(const std::string &name)
  {
    unsigned long number;
    const size_t baseLength = splitSuffix(name, &number);

    const std::string suffix = " (" + std::to_string(number + 1) + ")";
    const std::string base = name.substr(0, baseLength);

    return truncateUtf8(base, maxLabelLength - suffix.size()) + suffix;
  }
} // namespace mdnscpp
