#include "TestHarness.h"

#include "alternativeServiceName.h"

#include <string>

using mdnscpp::alternativeServiceName;

TEST_CASE(alternative_service_name_appends_and_increments)
{
  CHECK(alternativeServiceName("My App") == "My App (2)");
  CHECK(alternativeServiceName("My App (2)") == "My App (3)");
  CHECK(alternativeServiceName("My App (9)") == "My App (10)");
  CHECK(alternativeServiceName("My App (99)") == "My App (100)");
}

TEST_CASE(alternative_service_name_ignores_other_parentheses)
{
  CHECK(alternativeServiceName("App (beta)") == "App (beta) (2)");
  CHECK(alternativeServiceName("App (1)") == "App (1) (2)");
  CHECK(alternativeServiceName("App (02)") == "App (02) (2)");
  CHECK(alternativeServiceName("App(2)") == "App(2) (2)");
  CHECK(alternativeServiceName("(2)") == "(2) (2)");
}

TEST_CASE(alternative_service_name_stays_within_63_bytes)
{
  const std::string long63(63, 'a');
  CHECK(alternativeServiceName(long63) == std::string(59, 'a') + " (2)");
  CHECK(alternativeServiceName(std::string(59, 'a') + " (9)") ==
        std::string(58, 'a') + " (10)");
}

TEST_CASE(alternative_service_name_does_not_split_utf8)
{
  // 30 two-byte characters (60 bytes) and "xyz": 63 bytes. Room for 59
  // bytes keeps 29 characters, not 29.5.
  std::string name;
  for (int i = 0; i < 30; i++)
    name += "\xD0\xBA";
  name += "xyz";

  std::string expected;
  for (int i = 0; i < 29; i++)
    expected += "\xD0\xBA";
  expected += " (2)";

  CHECK(alternativeServiceName(name) == expected);
}
