#include "Win32HostName.h"

#include <WinSock2.h>
#include <Windows.h>

#include <cwctype>

namespace mdnscpp
{
  namespace
  {
    std::wstring stripTrailingDots(std::wstring name)
    {
      while (!name.empty() && name.back() == L'.')
        name.pop_back();
      return name;
    }

    std::optional<std::wstring> getComputerName(COMPUTER_NAME_FORMAT format)
    {
      DWORD size = 0;
      if (!GetComputerNameExW(format, nullptr, &size) &&
          (GetLastError() != ERROR_MORE_DATA || size == 0))
        return std::nullopt;

      std::wstring name(size, L'\0');
      DWORD length = size;
      if (!GetComputerNameExW(format, name.data(), &length))
        return std::nullopt;

      name.resize(length);
      name = stripTrailingDots(std::move(name));
      if (name.empty())
        return std::nullopt;
      return name;
    }

    bool endsWithLocal(const std::wstring &name)
    {
      const std::wstring suffix = L".local";
      if (name.size() < suffix.size())
        return false;
      for (size_t i = 0; i < suffix.size(); i++)
      {
        if (std::towlower(name[name.size() - suffix.size() + i]) != suffix[i])
          return false;
      }
      return true;
    }
  } // namespace

  std::optional<std::wstring> getMdnsHostName()
  {
    // No fallback to the NetBIOS name: Windows does not answer mDNS address
    // queries for it, so a SRV record pointing to it would not resolve.
    for (auto format :
        {ComputerNamePhysicalDnsHostname, ComputerNameDnsHostname})
    {
      if (auto name = getComputerName(format))
        return endsWithLocal(*name) ? *name : *name + L".local";
    }
    return std::nullopt;
  }
} // namespace mdnscpp
