#pragma once

#include <string>

namespace mdnscpp
{
  /**
   * Returns the next name to try after a service name conflict, like
   * mDNSResponder does: "name" becomes "name (2)", "name (2)" becomes
   * "name (3)". The result is at most 63 bytes, the base name is shortened
   * at a UTF-8 character boundary if needed.
   */
  std::string alternativeServiceName(const std::string &name);
} // namespace mdnscpp
