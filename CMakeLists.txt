cmake_minimum_required(VERSION 3.16)

project(libmdnscpp LANGUAGES CXX)

LIST(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(MDNSCPP_BUILD_TESTS "Build the C++ tests (see tests/CMakeLists.txt)" OFF)
option(MDNSCPP_VERBOSE "Write debug output to stderr" OFF)
option(MDNSCPP_WITH_LIBUV "Build LibuvLoop when libuv is available" ON)
option(MDNSCPP_FETCH_LIBUV "Fetch a pinned libuv if find_package does not find one" OFF)

# find_package only, unless a caller (the Windows example) sets
# MDNSCPP_FETCH_LIBUV. The node addon compiles LibuvLoop against Node's
# libuv and does not use this file.
if(MDNSCPP_WITH_LIBUV)
  find_package(libuv QUIET)
  if(NOT libuv_FOUND AND MDNSCPP_FETCH_LIBUV)
    include(FetchLibuv)
  endif()
endif()

add_library(libmdnscpp)

target_sources(libmdnscpp PRIVATE
  include/mdnscpp/BrowseResult.h
  include/mdnscpp/Announcement.h
  include/mdnscpp/Browser.h
  include/mdnscpp/Platform.h
  include/mdnscpp/EventLoop.h
  include/mdnscpp/CallQueue.h
  include/mdnscpp/utils.h
  include/mdnscpp/DefaultLoop.h
  include/mdnscpp/IPAddress.h
  include/mdnscpp/Error.h
  include/mdnscpp/validation.h
  src/validation.cpp
  src/BrowseResult.cpp
  src/TxtRecord.cpp
  src/Announcement.cpp
  src/Browser.cpp
  src/Platform.cpp
  src/EventLoop.cpp
  src/CallQueue.cpp
  src/IPAddress.cpp
  src/sockAddrToString.h
  src/sockAddrToString.cpp
  src/sockAddrToIPProtocol.h
  src/sockAddrToIPProtocol.cpp
  src/utils.cpp
  src/alternativeServiceName.h
  src/alternativeServiceName.cpp
  src/throw.h
  src/guardCallback.h
)

if(MDNSCPP_VERBOSE)
  target_compile_definitions(libmdnscpp PRIVATE MDNSCPP_ENABLE_VERBOSE_DEBUG)
endif()

find_library(LIB_DNS_SD NAMES dns_sd)
find_library(LIB_AVAHI NAMES avahi-client)


if(NOT WIN32)
  target_sources(libmdnscpp PRIVATE
    include/mdnscpp/PollLoop.h
    src/PollLoop.cpp
  )
  target_compile_definitions(libmdnscpp PUBLIC LIBMDNS_LOOP_POLL)
endif()

if(MDNSCPP_WITH_LIBUV AND libuv_FOUND)
  message(STATUS "Using libuv")
  target_sources(libmdnscpp PRIVATE
    include/mdnscpp/LibuvLoop.h
    src/LibuvLoop.cpp
  )
  # FetchContent builds the uv / uv_a targets. find_package(libuv) only sets
  # the Find-module variables.
  if(TARGET uv_a)
    target_link_libraries(libmdnscpp PUBLIC uv_a)
  elseif(TARGET uv)
    target_link_libraries(libmdnscpp PUBLIC uv)
  else()
    target_link_libraries(libmdnscpp PUBLIC "${libuv_LIBRARIES}")
    target_include_directories(libmdnscpp PUBLIC "${libuv_INCLUDE_DIRS}")
  endif()
  target_compile_definitions(libmdnscpp PUBLIC LIBMDNS_LOOP_LIBUV)
endif()

if(LIB_AVAHI)
  message("Found avahi.")

  target_sources(libmdnscpp PRIVATE
    src/platforms/avahi/AvahiPlatform.h
    src/platforms/avahi/AvahiPlatform.cpp
    src/platforms/avahi/AvahiAnnouncement.h
    src/platforms/avahi/AvahiAnnouncement.cpp
    src/platforms/avahi/AvahiBrowser.h
    src/platforms/avahi/AvahiBrowser.cpp
    src/platforms/avahi/AvahiResolver.h
    src/platforms/avahi/AvahiResolver.cpp
    src/platforms/avahi/AvahiUtils.h
    src/platforms/avahi/AvahiUtils.cpp
  )
  target_compile_definitions(libmdnscpp PUBLIC LIBMDNS_PLATFORM_AVAHI)
  target_link_libraries(libmdnscpp PRIVATE avahi-client avahi-common)
elseif(LIB_DNS_SD OR APPLE)
  message("Found libdns_sd.")
  target_sources(libmdnscpp PRIVATE
    src/platforms/dns_sd/DnsSdPlatform.h
    src/platforms/dns_sd/DnsSdPlatform.cpp
    src/platforms/dns_sd/DnsSdRef.h
    src/platforms/dns_sd/DnsSdRef.cpp
    src/platforms/dns_sd/DnsSdConnection.h
    src/platforms/dns_sd/DnsSdConnection.cpp
    src/platforms/dns_sd/DnsSdAnnouncement.h
    src/platforms/dns_sd/DnsSdAnnouncement.cpp
    src/platforms/dns_sd/DnsSdBrowser.h
    src/platforms/dns_sd/DnsSdBrowser.cpp
    src/platforms/dns_sd/DnsSdResolve.h
    src/platforms/dns_sd/DnsSdResolve.cpp
    src/platforms/dns_sd/DnsSdGetAddrInfo.h
    src/platforms/dns_sd/DnsSdGetAddrInfo.cpp
  )
  target_compile_definitions(libmdnscpp PUBLIC LIBMDNS_PLATFORM_DNSSD)

  if(LIB_DNS_SD)
    target_link_libraries(libmdnscpp PRIVATE "${LIB_DNS_SD}")
  endif(LIB_DNS_SD)
elseif(WIN32)
  message("Detected win32 platform.")
  target_sources(libmdnscpp PRIVATE 
    src/platforms/win32/Win32Browser.cpp
    src/platforms/win32/Win32Browser.h
    src/platforms/win32/Win32Platform.cpp
    src/platforms/win32/Win32Announcement.cpp
    src/platforms/win32/Win32Announcement.h
    src/platforms/win32/Win32Registration.cpp
    src/platforms/win32/Win32Registration.h
    src/platforms/win32/Win32HostName.cpp
    src/platforms/win32/Win32HostName.h
    src/platforms/win32/Win32Platform.h
    src/platforms/win32/toWideString.cpp
    src/platforms/win32/toWideString.h
    src/platforms/win32/fromWideString.cpp
    src/platforms/win32/fromWideString.h
    src/platforms/win32/dnsTypeToString.cpp
    src/platforms/win32/dnsTypeToString.h
    src/platforms/win32/Win32Resolve.cpp
    src/platforms/win32/Win32Resolve.h
  )
  target_link_libraries(libmdnscpp PUBLIC dnsapi.dll Ws2_32.dll)
  target_compile_definitions(libmdnscpp PUBLIC LIBMDNS_PLATFORM_WIN32)
  target_compile_definitions(libmdnscpp PRIVATE UNICODE)
  target_compile_definitions(libmdnscpp PRIVATE _UNICODE)
else()
  message(FATAL_ERROR "No platform support found.")
endif()

target_compile_features(libmdnscpp PUBLIC cxx_std_17)
target_include_directories(libmdnscpp PUBLIC include)

if(MDNSCPP_BUILD_TESTS)
  add_subdirectory(tests)
endif()
