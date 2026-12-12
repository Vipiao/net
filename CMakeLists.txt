cmake_minimum_required(VERSION 3.16)
# C for GameNetworkingSockets' own sources
project(Net VERSION 0.1.0 LANGUAGES CXX C)

# Shared networking library: one transport interface for the games, its backends, and the
# decorators that delay or record traffic. Consumers add it with add_subdirectory and link
#   Net::net    the interface, DelayedTransport, ReplayTransport (no dependencies)
#   Net::gns    GnsTransport, direct IP (NET_WITH_GNS, GameNetworkingSockets built from source)
#   Net::steam  SteamTransport, peer to peer through Steam (when the Steamworks SDK is found)
# GameNetworkingSockets is the open-source build of Steam's own networking: the two define the
# same symbols, so a program links Net::gns or Net::steam, never both.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND NOT CMAKE_BUILD_TYPE
   AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_library(net STATIC
    src/net/DelayedTransport.cpp
    src/net/ReplayTransport.cpp)
add_library(Net::net ALIAS net)
target_include_directories(net PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(net PUBLIC cxx_std_20)

# --- GameNetworkingSockets (BSD-3) -----------------------------------------------------------
# Built from source via FetchContent; needs system protobuf + OpenSSL:
#   apt install libprotobuf-dev protobuf-compiler libssl-dev
option(NET_WITH_GNS "Build GnsTransport over GameNetworkingSockets (direct IP)" OFF)
if(NET_WITH_GNS)
    if(NOT TARGET GameNetworkingSockets::static)
        include(FetchContent)
        set(GAMENETWORKINGSOCKETS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        set(GAMENETWORKINGSOCKETS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(BUILD_STATIC_LIB ON CACHE BOOL "" FORCE)
        set(BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(GameNetworkingSockets
            GIT_REPOSITORY https://github.com/ValveSoftware/GameNetworkingSockets.git
            GIT_TAG        v1.4.1
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(GameNetworkingSockets)
        # Third-party code builds silently: the consumer's warning flags are directory-scoped
        # and would otherwise apply to Valve's sources too.
        if(TARGET GameNetworkingSockets_s)
            if(MSVC)
                target_compile_options(GameNetworkingSockets_s PRIVATE /w)
            else()
                target_compile_options(GameNetworkingSockets_s PRIVATE -w)
            endif()
        endif()
    endif()
    add_library(net_gns STATIC
        src/net/GnsTransport.cpp
        src/net/sockets/SocketsCore.cpp)
    add_library(Net::gns ALIAS net_gns)
    target_link_libraries(net_gns PUBLIC net PRIVATE GameNetworkingSockets::static)
    # A server and a client process on this machine, when the library is built on its own
    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        add_executable(gns_loop tests/gns_loop.cpp)
        target_link_libraries(gns_loop PRIVATE net_gns)
    endif()
endif()

# --- Steamworks SDK --------------------------------------------------------------------------
# Downloaded from partner.steamgames.com and unpacked to external/steamworks_sdk (the contents
# of its sdk/ folder), kept out of git. Without it there is no Net::steam.
set(STEAMWORKS_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/steamworks_sdk" CACHE PATH
    "Path to the Steamworks SDK (the folder holding public/ and redistributable_bin/)")
option(NET_WITH_STEAM "Build SteamTransport when the Steamworks SDK is found" ON)
if(NET_WITH_STEAM AND EXISTS "${STEAMWORKS_SDK_DIR}/public/steam/steam_api.h")
    if(NET_WITH_GNS)
        message(FATAL_ERROR "NET_WITH_GNS and NET_WITH_STEAM define the same symbols; "
                            "turn one off")
    endif()
    # steam_api, imported and global so a program can copy the library beside itself with
    # $<TARGET_FILE:steam_api>
    if(WIN32)
        set(NET_STEAM_BIN "${STEAMWORKS_SDK_DIR}/redistributable_bin/win64")
        add_library(steam_api SHARED IMPORTED GLOBAL)
        set_target_properties(steam_api PROPERTIES
            IMPORTED_LOCATION "${NET_STEAM_BIN}/steam_api64.dll"
            IMPORTED_IMPLIB "${NET_STEAM_BIN}/steam_api64.lib")
    else()
        add_library(steam_api SHARED IMPORTED GLOBAL)
        set_target_properties(steam_api PROPERTIES
            IMPORTED_LOCATION "${STEAMWORKS_SDK_DIR}/redistributable_bin/linux64/libsteam_api.so")
    endif()
    set_target_properties(steam_api PROPERTIES
        INTERFACE_INCLUDE_DIRECTORIES "${STEAMWORKS_SDK_DIR}/public")
    add_library(net_steam STATIC
        src/net/SteamTransport.cpp
        src/net/sockets/SocketsCore.cpp)
    add_library(Net::steam ALIAS net_steam)
    # steam_api PUBLIC: a program using SteamTransport starts Steam itself (SteamAPI_Init)
    target_link_libraries(net_steam PUBLIC net steam_api)
    message(STATUS "Net: SteamTransport with the Steamworks SDK in ${STEAMWORKS_SDK_DIR}")
elseif(NET_WITH_STEAM)
    message(STATUS "Net: no Steamworks SDK in ${STEAMWORKS_SDK_DIR}, so no SteamTransport")
endif()
