#include "WoW/Source/Ui/WorldFrame_Psx.h"
#include <algorithm>
#include <cstdint>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Gx/Gx.h"

static CVar* s_cvShader;
static CVar* s_cvResolution;
static CVar* s_cvColorBits;
static CVar* s_cvDither;
static CVar* s_cvWobble;
static CVar* s_cvWarp;

// PsxWorldBegin gave the renderer a look that is not ended yet.
static bool s_open;

static CVar* RegisterPsx(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void PsxRegisterCVars() {
    s_cvShader = RegisterPsx("psxShader", "PlayStation look of the world (Vulkan only)", "0");
    s_cvResolution = RegisterPsx("psxResolution", "PlayStation look: lines of the world (120 - 1080)", "240");
    s_cvColorBits = RegisterPsx("psxColorBits", "PlayStation look: bits per colour channel (3 - 8)", "5");
    s_cvDither = RegisterPsx("psxDither", "PlayStation look: ordered dither", "1");
    s_cvWobble = RegisterPsx("psxWobble", "PlayStation look: vertex wobble (0 - 1)", "0.5");
    s_cvWarp = RegisterPsx("psxWarp", "PlayStation look: texture warp (0 - 1)", "0.5");
}

bool PsxIsOn() {
    return s_cvShader && s_cvShader->m_intValue;
}

void PsxWorldBegin() {
    s_open = false;

    if (!PsxIsOn()) {
        return;
    }

    GxPsxLook look;
    look.lines = static_cast<uint32_t>(std::clamp(s_cvResolution->m_intValue, 120, 1080));
    look.colorBits = static_cast<uint32_t>(std::clamp(s_cvColorBits->m_intValue, 3, 8));
    look.dither = s_cvDither->m_intValue != 0;
    look.wobble = std::clamp(s_cvWobble->m_floatValue, 0.0f, 1.0f);
    look.warp = std::clamp(s_cvWarp->m_floatValue, 0.0f, 1.0f);
    s_open = GxPsxBegin(&look);
}

void PsxWorldEnd() {
    if (s_open) {
        GxPsxEnd();
        s_open = false;
    }
}

bool PsxWorldIsOpen() {
    return s_open;
}

void PsxWorldCancel() {
    if (s_open) {
        GxPsxBegin(nullptr);
        s_open = false;
    }
}
