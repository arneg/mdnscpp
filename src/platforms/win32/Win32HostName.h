#pragma once

#include <optional>
#include <string>

namespace mdnscpp
{
  /**
   * The host name to put into the SRV record of an announcement:
   * "<host>.local".
   *
   * Uses the physical DNS host name, or else the DNS host name: Windows
   * answers mDNS address queries for it. Never the NetBIOS name, which can
   * differ (shortened, changed) and would not resolve. Returns std::nullopt
   * if neither is available.
   */
  std::optional<std::wstring> getMdnsHostName();
} // namespace mdnscpp
