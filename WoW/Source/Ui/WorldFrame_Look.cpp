#include "WoW/Source/Ui/WorldFrame_Look.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/Types.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Gxu/GlyphStyle.h"
#include "Engine/Source/Os/Time.h"
#include "Engine/Source/Tempest/C3Vector.h"
#include "WoW/Source/Object/ObjectClient/Player_C.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/Ui/WorldFrame_Psx.h"

static const uint32_t LOOK_SPIRIT = 2;
static const uint32_t LOOK_PIXEL = 11;
// The clock starts over after this many seconds, for the programs' floats.
static const uint32_t CLOCK_SECONDS = 3600;

static CVar* s_cvLook;
static CVar* s_cvStrength;
static CVar* s_cvDetail;
static CVar* s_cvColor;
static CVar* s_cvGhost;
static CVar* s_cvRetro;
static CVar* s_cvRetroSize;
static CVar* s_cvRetroColors;
static CVar* s_cvRetroDither;
static CVar* s_cvText;
static CVar* s_cvTextSize;

// The look of the world being drawn; 0 outside it.
static uint32_t s_look;

static CVar* RegisterLook(const char* name, const char* help, const char* value) {
    return CVar::Register(name, help, CVAR_FLAGS::CVAR_ARCHIVE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void WorldLookRegisterCVars() {
    s_cvLook = RegisterLook("worldLook", "Look of the world by number, 0 for none (Vulkan only)", "0");
    s_cvStrength = RegisterLook("worldLookStrength", "Look of the world: how much of it shows (0 - 1)", "1");
    s_cvDetail = RegisterLook("worldLookDetail", "Look of the world: how fine its marks are (0 - 1)", "0.5");
    s_cvColor = RegisterLook("worldLookColor", "Look of the world: how much of the world's colour stays (0 - 1)", "0.5");
    s_cvGhost = RegisterLook("worldLookGhost", "Look of the world: the spirit look while dead", "0");
    s_cvRetro = RegisterLook("retroTextures", "Textures of the world as small pictures with few colours (Vulkan only)", "0");
    s_cvRetroSize = RegisterLook("retroTextureSize", "Retro textures: size as a power of two (4 - 8, 16 to 256 texels)", "6");
    s_cvRetroColors = RegisterLook("retroColors", "Retro textures: colours in each texture (2 - 256)", "16");
    s_cvRetroDither = RegisterLook("retroDither", "Retro textures: how much two colours are mixed in a pattern (0 - 1)", "0.5");
    s_cvText = RegisterLook("shaderText", "Text follows the look of the world (Vulkan only)", "0");
    s_cvTextSize = RegisterLook("shaderTextSize", "Text that follows the look: how large its pixels are (1 - 3)", "2");
}

// The letters of each look, by its number.
static const GlyphStyle::Style s_letters[] = {
    GlyphStyle::None, GlyphStyle::Quill, GlyphStyle::Spirit, GlyphStyle::Comic, GlyphStyle::Pixels, GlyphStyle::Oil,
    GlyphStyle::Carved, GlyphStyle::Stitched, GlyphStyle::Paper, GlyphStyle::Glow, GlyphStyle::Frost, GlyphStyle::Pixels,
};

// The text of the whole client, once per frame: a change draws every font again.
static void UpdateText() {
    static const uint32_t s_pixels[] = { 12, 9, 7 };
    GlyphStyle::Style style = GlyphStyle::None;

    if (s_cvText->m_intValue) {
        if (PsxIsOn()) {
            style = GlyphStyle::Pixels;
        } else if (s_look && s_look < std::size(s_letters)) {
            style = s_letters[s_look];
        } else if (s_cvRetro->m_intValue) {
            style = GlyphStyle::Pixels;
        }
    }

    GxuFontSetStyle(style, style == GlyphStyle::Pixels ? s_pixels[std::clamp(s_cvTextSize->m_intValue, 1, 3) - 1] : 0);
}

void WorldLookBegin() {
    s_look = 0;

    if (s_cvRetro && s_cvRetro->m_intValue) {
        GxWorldRetro(1u << std::clamp(s_cvRetroSize->m_intValue, 4, 8), static_cast<uint32_t>(std::clamp(s_cvRetroColors->m_intValue, 2, 256)),
                     std::clamp(s_cvRetroDither->m_floatValue, 0.0f, 1.0f));
    }

    if (!s_cvLook || !GxPsxSupported()) {
        return;
    }

    CGPlayer_C* player = s_cvGhost->m_intValue ? ClntObjMgrGetActivePlayerObj() : nullptr;
    s_look = player && player->IsDeadOrGhost() ? LOOK_SPIRIT : static_cast<uint32_t>(std::max(s_cvLook->m_intValue, 0));

    if (s_cvStrength->m_floatValue <= 0.0f) {
        s_look = 0;
    }

    UpdateText();

    // The pixel look's texels are the textures' own too, so that they stay on what moves: 32 to 128 wide.
    if (s_look == LOOK_PIXEL) {
        GxWorldTexels(32.0f * std::exp2(2.0f * std::clamp(s_cvDetail->m_floatValue, 0.0f, 1.0f)));
    }
}

// The world's draws are over, with or without a look on them.
static void Close() {
    GxWorldRetro(0, 0, 0.0f);

    if (s_look == LOOK_PIXEL) {
        GxWorldTexels(0.0f);
    }

    s_look = 0;
}

void WorldLookMark() {
    if (s_look) {
        GxWorldLookMark();
    }
}

void WorldLookEnd(const C3Vector& camera) {
    if (!s_look) {
        Close();
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    GxWorldLook look;
    look.look = s_look;
    look.strength = std::clamp(s_cvStrength->m_floatValue, 0.0f, 1.0f);
    look.detail = std::clamp(s_cvDetail->m_floatValue, 0.0f, 1.0f);
    look.color = std::clamp(s_cvColor->m_floatValue, 0.0f, 1.0f);
    look.seconds = static_cast<float>(OsGetAsyncTimeMs() % (CLOCK_SECONDS * 1000)) * 0.001f;
    look.camera = camera;
    look.player = player ? player->GetPosition() : camera;
    GxWorldLookDraw(look);
    Close();
}

void WorldLookCancel() {
    Close();
}

void WorldLookLeave() {
    GxuFontSetStyle(GlyphStyle::None, 0);
}

bool WorldLookIsOpen() {
    return s_look != 0;
}
