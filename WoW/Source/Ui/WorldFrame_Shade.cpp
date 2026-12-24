#include "WoW/Source/Ui/WorldFrame_Shade.h"
#include <algorithm>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Gx/Gx.h"
#include "WoW/Source/WorldClient/DayNight__DNInfo.h"

// Past this many yards the shading is too small to see, fog or not.
static const float FARTHEST = 400.0f;

static CVar* s_cvShade;
static CVar* s_cvStrength;
static CVar* s_cvReach;

static CVar* RegisterShade(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void WorldShadeRegisterCVars() {
    s_cvShade = RegisterShade("worldShade", "Soft shading of the world's corners and contacts (Vulkan only)", "0");
    s_cvStrength = RegisterShade("worldShadeStrength", "Soft shading: how dark it gets (0 - 1)", "0.7");
    s_cvReach = RegisterShade("worldShadeReach", "Soft shading: how far it goes, in yards (0.5 - 4)", "2");
}

void WorldShadeDraw() {
    if (!s_cvShade || !s_cvShade->m_intValue || s_cvStrength->m_floatValue <= 0.0f) {
        return;
    }

    // The fog is in the picture already, and must not get darker: the shading goes away as it thickens.
    const DayNight::DNInfo* info = DayNight::GetInfo();
    GxWorldShade shade;
    shade.strength = std::clamp(s_cvStrength->m_floatValue, 0.0f, 1.0f);
    shade.reach = std::clamp(s_cvReach->m_floatValue, 0.5f, 4.0f);
    shade.fadeEnd = std::clamp(info->m_fog.m_end, 1.0f, FARTHEST);
    shade.fadeStart = std::clamp(info->m_fog.m_start, 0.0f, shade.fadeEnd * 0.5f);
    GxWorldShadeDraw(shade);
}
