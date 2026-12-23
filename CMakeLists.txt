cmake_minimum_required(VERSION 3.10)

if (${CMAKE_SOURCE_DIR} STREQUAL ${CMAKE_BINARY_DIR})
    message(FATAL_ERROR
        "In-source builds not allowed.
        Please make a new directory (called a build directory) and run CMake from there.
        You may need to remove CMakeCache.txt."
    )
endif ()

project(wowdecomp CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (NOT CMAKE_SYSTEM_NAME MATCHES "Windows")
    message(FATAL_ERROR "wowdecomp targets Windows only.")
endif ()

# x64 is the target. Win32 stays buildable: it is the configuration whose struct layouts can be
# checked against Wow.exe 3.3.5a (12340).
if (CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(WOWDECOMP_ARCH_64 1)
    add_compile_definitions(WOWDECOMP_ARCH_64=1)
elseif (CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(WOWDECOMP_ARCH_32 1)
    add_compile_definitions(WOWDECOMP_ARCH_32=1)
    # x87 floating point like the VS2005 original; keeps Win32 code comparable with the binary (re/tools/verify.py).
    if (MSVC)
        add_compile_options(/arch:IA32 /fp:fast)
    endif ()
    # 32-bit time_t like the original build: time/localtime/mktime resolve to _time32/_localtime32/_mktime32.
    add_compile_definitions(_USE_32BIT_TIME_T)
else ()
    message(FATAL_ERROR "Unsupported pointer size.")
endif ()

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_compile_definitions(
    WIN32
    _WINDOWS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
)

# Off by default: the client checks MPQ file MD5s (signaturefile) and GlueXML/FrameXML/AddOn .toc.sig files like the
# original. ON accepts unsigned or modified game data and interface files.
option(WOWDECOMP_DISABLE_SIGNATURE_CHECKS "Skip MPQ file signature and .toc signature checks" OFF)
if (WOWDECOMP_DISABLE_SIGNATURE_CHECKS)
    add_compile_definitions(DISABLE_SIGNATURE_CHECKS=1)
endif ()

# On by default: 3.3.5 never sets the second moon's color, so it stays invisible. OFF keeps that behavior.
option(WOWDECOMP_FIX_SECOND_MOON "Fix second moon color and flash lighting" ON)
if (WOWDECOMP_FIX_SECOND_MOON)
    add_compile_definitions(FIX_SECOND_MOON=1)
endif ()

# Local development only: lets tools drive the client over \\.\pipe\wowdecomp-dev (see WoW/Source/DevRemote.h).
option(WOWDECOMP_DEV_REMOTE "Run Lua and console commands sent over a local named pipe" OFF)
if (WOWDECOMP_DEV_REMOTE)
    add_compile_definitions(WOWDECOMP_DEV_REMOTE=1)
endif ()

# Off by default: serves retail/<FileDataID> paths and aliased stock paths from Blizzard's CASC storage or CDN
# (Engine/Source/Retail). ON downloads CascLib at configure time.
option(WOWDECOMP_RETAIL_ASSETS "Load retail assets from CASC storage or the CDN" OFF)

# Off by default: debug features (0.5.3 debug commands, CVars and render modes stripped from the 3.3.5 release build)
# are compiled only when ON, and the console is then always available (no -console argument needed).
# The release build stays identical to the original.
option(WOWDECOMP_DEBUG_FEATURES "Build the debug-feature shells stripped from the release client" OFF)
if (WOWDECOMP_DEBUG_FEATURES)
    add_compile_definitions(WOWDECOMP_DEBUG_FEATURES=1)
endif ()

# Off by default: the in-game world editor (WoW/Source/Ui/WorldEdit.h): pick objects, NPCs and map objects in the world,
# move them with a gizmo, and draw the map object edits the server sends (WoW/Source/WorldClient/MapEdits.h). Every player
# who should see those map object edits needs a client built with it.
option(WOWDECOMP_WORLD_EDIT "Build the in-game world editor and the map object edits it makes" OFF)
if (WOWDECOMP_WORLD_EDIT)
    add_compile_definitions(WOWDECOMP_WORLD_EDIT=1)
endif ()

# Game identity (build 12340, version 3.3.5, client name) lives in GameVersion.h at the repository root.
# WaystoneVersion.h is regenerated from git on every build; the login screen shows its build number.
set(WAYSTONE_VERSION_HEADER ${CMAKE_BINARY_DIR}/generated/WaystoneVersion.h)
add_custom_target(WaystoneVersion
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DOUTPUT=${WAYSTONE_VERSION_HEADER} -P ${CMAKE_SOURCE_DIR}/cmake/GenerateWaystoneVersion.cmake
    BYPRODUCTS ${WAYSTONE_VERSION_HEADER}
    VERBATIM
)
include_directories(${CMAKE_BINARY_DIR}/generated)

# Third-party code is linked, not decompiled, for now.
if (EXISTS ${CMAKE_SOURCE_DIR}/ThirdParty/CMakeLists.txt)
    add_subdirectory(ThirdParty)
endif ()

# Before the engine, so BlizzardCore can link RetailAssets.
if (WOWDECOMP_RETAIL_ASSETS)
    include(cmake/RetailAssets.cmake)
endif ()

add_subdirectory(Engine/Source/BLPFile)
add_subdirectory(Engine/Source/Base)
add_subdirectory(Engine/Source/BlizzardCore)
add_subdirectory(Engine/Source/ComSat)
add_subdirectory(Engine/Source/ConsoleBase)
add_subdirectory(Engine/Source/Event)
add_subdirectory(Engine/Source/FFX)
add_subdirectory(Engine/Source/Frame)
add_subdirectory(Engine/Source/FrameScript)
add_subdirectory(Engine/Source/FrameXML)
add_subdirectory(Engine/Source/Gx)
add_subdirectory(Engine/Source/Gxu)
add_subdirectory(Engine/Source/Images)
add_subdirectory(Engine/Source/jpeg)
add_subdirectory(Engine/Source/lua-5.1)
add_subdirectory(Engine/Source/Model2)
add_subdirectory(Engine/Source/Os)
add_subdirectory(Engine/Source/pcre)
add_subdirectory(Engine/Source/Scrn)
add_subdirectory(Engine/Source/Services)
add_subdirectory(Engine/Source/ShaderEffect)
add_subdirectory(Engine/Source/SoundEngine)
add_subdirectory(Engine/Source/SteelseriesMouse)
add_subdirectory(Engine/Source/Storm)
add_subdirectory(Engine/Source/Tempest)
add_subdirectory(WoW/Common)
add_subdirectory(WoW/Source/Battlenet)
add_subdirectory(WoW/Source/Console)
add_subdirectory(WoW/Source/ConsoleDevice)
add_subdirectory(WoW/Source/DB)
add_subdirectory(WoW/Source/Game)
add_subdirectory(WoW/Source/Glue)
add_subdirectory(WoW/Source/Magic)
add_subdirectory(WoW/Source/LiquidSystem)
add_subdirectory(WoW/Source/Minigame)
add_subdirectory(WoW/Source/Net)
add_subdirectory(WoW/Source/Object)
add_subdirectory(WoW/Source/ObjectAlloc)
add_subdirectory(WoW/Source/ObjectMgrClient)
add_subdirectory(WoW/Source/SoundInterface)
add_subdirectory(WoW/Source/UIUtil)
add_subdirectory(WoW/Source/Ui)
add_subdirectory(WoW/Source/WorldClient)
add_subdirectory(WoW/Source/WowServices)
add_subdirectory(WoW/Source/WowSvcs)
add_subdirectory(WoW/Source)
if (WIN32)
    add_subdirectory(Tools/WowClient)
endif ()
if (WOWDECOMP_ARCH_64)
    add_subdirectory(Tools/XvidDecoder)
endif ()
add_subdirectory(WarcraftXL)

enable_testing()
add_subdirectory(Tools/Tests)

add_dependencies(Glue WaystoneVersion)
add_dependencies(Ui WaystoneVersion)

foreach (target Wow WowClient MapViewer M2Viewer GxTest MpqTest BlpTest DbcTest AssetCheck)
    if (TARGET ${target})
        target_sources(${target} PRIVATE ${CMAKE_SOURCE_DIR}/waystone.rc)
    endif ()
endforeach ()
