#pragma once

// Profiler zones in the client's main loop: WXL_CORE_ZONE("World.Update") at the head of a
// function makes the rest of its body a zone on the profiler's timeline, beside the runtime's
// zones for events and mods. The profiler is WarcraftXL.dll's (wxl/core/profile.h); the macro is
// empty on Win32, which carries no runtime, and when the runtime is built with WXL_PROFILE off.
//
// On x64 every zone is also a section of the stutter breakdown (WarcraftXL/FrameBreakdown.h),
// which writes slow frames to Logs/FrameStutter.log without any profiler attached.

#include "WarcraftXL/FrameBreakdown.h"

#if defined(WOWDECOMP_ARCH_64)
#include "wxl/core/profile.h"

#if defined(WXL_CORE_PROFILE) && WXL_CORE_PROFILE
#undef WXL_CORE_ZONE
#define WXL_CORE_ZONE(name)                                                                         \
    static const ::wxl_core_zone_site WXL_CORE_ZONE_CONCAT(wxl_core_zone_site_, __LINE__){          \
        name, __func__, __FILE__, static_cast<uint32_t>(__LINE__), 0};                              \
    const ::wxl::core::ClientZone WXL_CORE_ZONE_CONCAT(wxl_core_zone_, __LINE__)(                   \
        &WXL_CORE_ZONE_CONCAT(wxl_core_zone_site_, __LINE__));                                      \
    WXL_FRAME_SCOPE(name)
#undef WXL_CORE_ZONE_VAR
#define WXL_CORE_ZONE_VAR(var, name)                                                                \
    static const ::wxl_core_zone_site WXL_CORE_ZONE_CONCAT(wxl_core_zone_site_, __LINE__){          \
        name, __func__, __FILE__, static_cast<uint32_t>(__LINE__), 0};                              \
    const ::wxl::core::ClientZone var(&WXL_CORE_ZONE_CONCAT(wxl_core_zone_site_, __LINE__));        \
    WXL_FRAME_SCOPE(name)
#else
#undef WXL_CORE_ZONE
#define WXL_CORE_ZONE(name) WXL_FRAME_SCOPE(name)
#undef WXL_CORE_ZONE_VAR
#define WXL_CORE_ZONE_VAR(var, name) WXL_FRAME_SCOPE(name)
#endif

#else
#define WXL_CORE_ZONE(name) static_cast<void>(0)
#define WXL_CORE_ZONE_VAR(var, name) static_cast<void>(0)
#define WXL_CORE_ZONE_LIVE(var) false
#define WXL_CORE_ZONE_TEXT(var, text, size) static_cast<void>(0)
#endif

// Stage 8: the GPU's work from here to the next WXL_GPU_SECTION is timed under the name (a string
// literal; nullptr ends it) and reported per frame in gxStats beside the passes.
#if defined(WOWDECOMP_ARCH_64)
#define WXL_GPU_SECTION(name) ::WarcraftXLGpuSection(name)
#else
#define WXL_GPU_SECTION(name) static_cast<void>(0)
#endif
