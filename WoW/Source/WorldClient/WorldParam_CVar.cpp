#include "WorldParam.h"
#include <cstdio>
#include <new>
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Services/GfxSingletonManager.h"
#include "Engine/Source/Services/Texture.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/ShaderEffect/ShadowCache.h"
#include "WoW/Common/AaBsp.h"
#include "WoW/Source/UIUtil/PortraitButton.h"
#include "WoW/Source/WorldClient/Map.h"
#include "WoW/Source/WorldClient/Types.h"
#include "WoW/Source/WorldClient/World.h"
#include "Engine/Source/Model2/M2Physics.h"
#include "Engine/Source/Model2/M2ParticleLayers.h"
#include "Engine/Source/Model2/M2DepthFade.h"
#include "Engine/Source/Model2/M2EdgeFadeDraw.h"
#include "Engine/Source/Model2/M2GroundConform.h"
#include "Engine/Source/Model2/M2RibbonCurve.h"
#include "Engine/Source/Model2/M2Wind.h"
#include "Engine/Source/ConsoleBase/ConsoleCommand.h"
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "Engine/Source/ConsoleBase/IConsole.h"
#include "Engine/Source/Storm/H/storm.h"
#include "WoW/Source/ConsoleDevice/ConsoleDevice.h"

// STATIC: 0x00D1C414
static uint32_t s_mapObjLightLOD;

// STATIC: 0x00CD856C
CVar* CWorldParam::cvar_maxLights;

// STATIC: 0x00CD8570
CVar* CWorldParam::cvar_lod;

// STATIC: 0x00CD8574
CVar* CWorldParam::cvar_mapShadows;

// STATIC: 0x00CD8578
CVar* CWorldParam::cvar_shadowLevel;

// STATIC: 0x00CD857C
CVar* CWorldParam::cvar_texLodBias;

// STATIC: 0x00CD8580
CVar* CWorldParam::cvar_farClip;

// STATIC: 0x00CD8584
CVar* CWorldParam::cvar_nearClip;

// STATIC: 0x00CD858C
CVar* CWorldParam::cvar_specular;

// STATIC: 0x00CD8590
CVar* CWorldParam::cvar_mapObjLightLOD;

// STATIC: 0x00CD8594
CVar* CWorldParam::cvar_particleDensity;

// STATIC: 0x00CD8598
CVar* CWorldParam::cvar_waterLOD;

// STATIC: 0x00CD859C
CVar* CWorldParam::cvar_baseMip;

// STATIC: 0x00CD85A0
CVar* CWorldParam::cvar_horizonFarClip;

// STATIC: 0x00CD85A4
CVar* CWorldParam::cvar_horizonNearClip;

// STATIC: 0x00CD85A8
CVar* CWorldParam::cvar_showFootprints;

// STATIC: 0x00CD85AC
CVar* CWorldParam::cvar_bspCache;

// STATIC: 0x00CD85B0
CVar* CWorldParam::cvar_footstepBias;

// STATIC: 0x00CD85B4
CVar* CWorldParam::cvar_occlusion;

// STATIC: 0x00CD85B8
CVar* CWorldParam::cvar_worldPoolUsage;

// STATIC: 0x00CD85BC
CVar* CWorldParam::cvar_groundEffectDensity;

// STATIC: 0x00CD85C0
CVar* CWorldParam::cvar_groundEffectDist;

// STATIC: 0x00CD85C4
CVar* CWorldParam::cvar_terrainAlphaBitDepth;

// STATIC: 0x00CD85C8
CVar* CWorldParam::cvar_farClipOverride;

// STATIC: 0x00CD85CC
CVar* CWorldParam::cvar_objectFade;

// STATIC: 0x00CD85D0
CVar* CWorldParam::cvar_objectFadeZFill;

// STATIC: 0x00CD85D4
CVar* CWorldParam::cvar_environmentDetail;

// STATIC: 0x00CD85D8
CVar* CWorldParam::cvar_hwPCF;

// STATIC: 0x00CD85DC
CVar* CWorldParam::cvar_extShadowQuality;

// STATIC: 0x00CD85E0
CVar* CWorldParam::cvar_projectedTextures;

// STATIC: 0x00CD85E4
CVar* CWorldParam::cvar_gxTextureCacheSize;

// Not in the original client: view distance controls (maxFarClip, fogFollowsFarClip, viewdist).
CVar* CWorldParam::cvar_maxFarClip;
CVar* CWorldParam::cvar_fogFollowsFarClip;

// Past this the 32-bit client streams more terrain than it can hold.
static const float MAX_FAR_CLIP_LIMIT = 10000.0f;

// VERIFY: 54f5415a manual
// OFFSET: 0x004023C0
bool CWorldParam::TextureFilteringCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t mode = SStrToInt(value);

    if (mode >= 0 && mode < 6) {
        return true;
    }

    char buffer[256];
    SStrPrintf(buffer, sizeof(buffer), "Texture filtering mode must be in range 0 to %d.", 6);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    return false;
}

// VERIFY: 14adfded auto
// OFFSET: 0x0078D610
bool CWorldParam::LodCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Terrain LOD enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_Lod;
    } else {
        ConsoleWrite("Terrain LOD disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Lod;
    }

    return true;
}

// VERIFY: fb93d195 auto
// OFFSET: 0x0078D660
bool CWorldParam::MapShadowsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Terrain shadows enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_Shadow;
    } else {
        ConsoleWrite("Terrain shadows disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Shadow;
    }

    return true;
}

// VERIFY: 4ef1e46f auto
// OFFSET: 0x0078D6B0
bool CWorldParam::MaxLightsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t lights = SStrToInt(value);

    if (lights < 1 || lights > 4) {
        ConsoleWriteA("MaxLights must be in range 1 - %i.", DEFAULT_COLOR, 4);

        return false;
    }

    CWorld::maxLights = lights;

    return true;
}

// VERIFY: bbb3c156 auto
// OFFSET: 0x0078D6F0
bool CWorldParam::ShadowLevelCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value) > 1) {
        ConsoleWrite("Shadow mip level must be in range 0 - 1.", DEFAULT_COLOR);

        return false;
    }

    ConsoleWrite("Shadow mip level changed upon restart.", DEFAULT_COLOR);

    return true;
}

// VERIFY: 964fa6bd auto
// OFFSET: 0x0078D730
bool CWorldParam::TexLodBiasCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float bias = SStrToFloat(value);

    if (bias < -1.0f || bias > 1.0f) {
        ConsoleWrite("TexLodBias must be in range -1.0 - 1.0.", DEFAULT_COLOR);

        return false;
    }

    World::SetTexLodBias(bias);

    return true;
}

// VERIFY: b4a11982 auto
// OFFSET: 0x0078D780
bool CWorldParam::FarClipCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    World::SetFarClip(SStrToFloat(value));

    return true;
}

// VERIFY: b99f7609 auto
// OFFSET: 0x0078D7A0
bool CWorldParam::NearClipCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    World::SetNearClip(SStrToFloat(value));

    return true;
}

// VERIFY: 452fa715 auto
// OFFSET: 0x0078D7C0
bool CWorldParam::HorizonFarClipScaleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float scale = SStrToFloat(value);

    if (scale < 3.0f) {
        scale = 3.0f;
    } else if (scale > 6.0f) {
        scale = 6.0f;
    }

    World::SetHorizonFarClipScale(scale);

    return true;
}

// VERIFY: bd34982b auto
// OFFSET: 0x0078D810
bool CWorldParam::HorizonNearClipScaleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float scale = SStrToFloat(value);

    if (scale < 0.01f) {
        scale = 0.01f;
    } else if (scale > 1.0f) {
        scale = 1.0f;
    }

    World::SetHorizonNearClipScale(scale);

    return true;
}

// VERIFY: 7db07d04 auto
// OFFSET: 0x0078D860
bool CWorldParam::ParticleDensityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float density = SStrToFloat(value);

    if (density < 0.1f || density > 1.0f) {
        ConsoleWrite("Value must be between 0.1 and 1.0.", DEFAULT_COLOR);

        return false;
    }

    ParticleSystemManager::SetScaler(density);

    return true;
}

// VERIFY: aafd8987 auto
// OFFSET: 0x0078D8B0
bool CWorldParam::WaterLodCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    World::s_waterLOD = 0;

    if (SStrToInt(value)) {
        ConsoleWrite("waterLOD fixed to 0", DEFAULT_COLOR);

        return false;
    }

    return true;
}

// VERIFY: 6626e5c9 auto
// OFFSET: 0x0078D8F0
bool CWorldParam::ShowFootprintsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Showing foot prints.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_Footprints;
    } else {
        ConsoleWrite("Hiding foot prints.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Footprints;
    }

    return true;
}

// VERIFY: 127cd82e manual
// OFFSET: 0x0078D940
bool CWorldParam::FootstepBiasCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float bias;
    sscanf(value, "%f", &bias);

    if (bias < 0.0f || bias > 1.0f) {
        ConsoleWrite("Footstep bias must be in the range (0, 1)", DEFAULT_COLOR);

        return false;
    }

    char buffer[256];
    sprintf(buffer, "Footstep bias set to %f", bias);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    return true;
}

// VERIFY: a8041b4a manual
// OFFSET: 0x0078D9D0
bool CWorldParam::HardwareOcclusionCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Using hardware occlusion test.", DEFAULT_COLOR);
    } else {
        ConsoleWrite("Disabled hardware occlusion test.", DEFAULT_COLOR);
    }

    return true;
}

// VERIFY: 8f56c0f0 auto
// OFFSET: 0x0078DA10
bool CWorldParam::WorldPoolUsageCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrCmpI(value, "Dynamic", STORM_MAX_STR)) {
        ConsoleWrite("WorldPoolUsage must be Stream, Dynamic or Static.", DEFAULT_COLOR);

        return false;
    }

    ConsoleWrite("WorldPoolUsage set on restart.", DEFAULT_COLOR);

    return true;
}

// VERIFY: b80c920b auto
// OFFSET: 0x0078DA50
bool CWorldParam::TerrainAlphaBitDepthCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t depth = SStrToInt(value);

    if (depth == 4 || depth == 8) {
        char buffer[256];
        sprintf(buffer, "Alpha map bit depth set to %dbit on restart.", depth);
        ConsoleWrite(buffer, DEFAULT_COLOR);

        return true;
    }

    ConsoleWrite("Alpha map bit depth must be 4 or 8.", DEFAULT_COLOR);

    return false;
}

// VERIFY: 38a0f503 auto
// OFFSET: 0x0078DAB0
bool CWorldParam::GroundEffectDensityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t density = SStrToInt(value);

    if (density < 16 || density > 256) {
        char buffer[256];
        sprintf(buffer, "Ground effect density must be in range %d to %d.", 16, 256);
        ConsoleWriteA(buffer, DEFAULT_COLOR);

        return false;
    }

    World::SetDetailDoodadDensity(density);

    return true;
}

// VERIFY: 7685b115 auto
// OFFSET: 0x0078DB10
bool CWorldParam::GroundEffectDistCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float dist = SStrToFloat(value);

    if (dist < 0.0f || dist > 140.0f) {
        char buffer[256];
        sprintf(buffer, "Ground effect distance must be in range %0f to %0f.", 0.0, 140.0);
        ConsoleWriteA(buffer, DEFAULT_COLOR);

        return false;
    }

    World::SetDetailDoodadDist(dist);

    return true;
}

// VERIFY: 4551a2de auto
// OFFSET: 0x0078DB90
bool CWorldParam::ObjectFadeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Object distance fade enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_ObjectFade;
    } else {
        ConsoleWrite("Object distance fade disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_ObjectFade;
    }

    return true;
}

// VERIFY: 2278f1b3 auto
// OFFSET: 0x0078DBE0
bool CWorldParam::ObjectFadeZFillCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Object distance fade ZFill pass enabled.", DEFAULT_COLOR);
        CWorld::enables |= Enables::Enable_ObjectFadeZFill;
    } else {
        ConsoleWrite("Object distance fade ZFill pass disabled.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_ObjectFadeZFill;
    }

    return true;
}

// VERIFY: 1c43c03c manual
// OFFSET: 0x0078DC30
bool CWorldParam::FarClipOverrideCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value) > 1) {
        ConsoleWrite("farClipOverride must be 0 or 1.", DEFAULT_COLOR);

        return false;
    }

    return true;
}

// Not in the original client: 0 keeps the per-map cap from ValidateFarClip.
bool CWorldParam::MaxFarClipCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float cap = SStrToFloat(value);

    if (cap < 0.0f || cap > MAX_FAR_CLIP_LIMIT) {
        ConsoleWrite("maxFarClip must be 0 (stock cap) to 10000.", DEFAULT_COLOR);

        return false;
    }

    World::s_maxFarClipOverride = cap;

    // farclip keeps the requested value even when it was clamped, so re-apply it under the new cap.
    if (CWorldParam::cvar_farClip) {
        World::SetFarClip(CWorldParam::cvar_farClip->m_floatValue);
    }

    return true;
}

// Not in the original client: retail models' rigs simulated (Engine/Source/Model2/M2Physics.h) and the wind that blows them.
static bool ModelPhysicsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2Physics::SetOn(SStrToInt(value) != 0);
    return true;
}

static bool ModelWindCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2Wind::SetOn(SStrToInt(value) != 0);
    return true;
}

// Not in the original client: model ribbons drawn as a curve between their edges (Engine/Source/Model2/M2RibbonCurve.h).
static bool ModelRibbonCurveCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2RibbonCurve::SetMode(SStrToInt(value));
    return true;
}

// Not in the original client: the depth fade spike (Engine/Source/Model2/M2DepthFade.h).
static bool ModelDepthFadeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2DepthFade::SetMode(SStrToInt(value));
    return true;
}

static bool ModelDepthFadeScaleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2DepthFade::SetScale(SStrToFloat(value));
    return true;
}

static bool ModelDepthFadeExponentCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2DepthFade::SetExponent(SStrToFloat(value));
    return true;
}

static bool ModelDepthFadeModelsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2DepthFade::SetModels(SStrToInt(value));
    return true;
}

// Not in the original client: retail's edge fade (Engine/Source/Model2/M2EdgeFadeDraw.h).
static bool ModelEdgeFadeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2EdgeFadeDraw::SetMode(SStrToInt(value));
    return true;
}

// Not in the original client: flat spell effects laid on the ground's relief (Engine/Source/Model2/M2GroundConform.h).
static bool ModelGroundConformCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2GroundConform::SetOn(SStrToInt(value) != 0);
    return true;
}

static bool ModelGroundConformFlatnessCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2GroundConform::SetFlatness(SStrToFloat(value));
    return true;
}

static bool ModelGroundConformReachCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2GroundConform::SetReach(SStrToFloat(value));
    return true;
}

static bool ModelGroundConformResolutionCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2GroundConform::SetResolution(SStrToInt(value));
    return true;
}

// Not in the original client: retail particles of several textures drawn combined (Engine/Source/Model2/M2ParticleLayers.h).
static bool ModelParticleLayersCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    M2ParticleLayers::SetOn(SStrToInt(value) != 0);
    return true;
}

// Not in the original client: "viewdist <yards>" lifts the cap, sets farclip and lets the
// fog follow it. "viewdist 0" restores the stock cap and Light.dbc fog.
static int32_t ConsoleCommand_ViewDist(const char* command, const char* arguments) {
    if (!arguments || !*arguments) {
        ConsoleWrite("Usage: viewdist <yards>, or viewdist 0 for stock.", DEFAULT_COLOR);

        return 1;
    }

    float distance = SStrToFloat(arguments);

    if (distance <= 0.0f) {
        CWorldParam::cvar_maxFarClip->Set("0", true, false, false, true);
        CWorldParam::cvar_fogFollowsFarClip->Set("0", true, false, false, true);

        return 1;
    }

    char value[32];
    SStrPrintf(value, sizeof(value), "%f", distance);
    CWorldParam::cvar_maxFarClip->Set(value, true, false, false, true);
    CWorldParam::cvar_farClip->Set(value, true, false, false, true);
    CWorldParam::cvar_fogFollowsFarClip->Set("1", true, false, false, true);

    return 1;
}

// VERIFY: 82f0dd4a auto
// OFFSET: 0x0078DC60
bool CWorldParam::EnvironmentDetailCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float detail = SStrToFloat(value);

    if (detail < 0.5f) {
        detail = 0.5f;
    } else if (detail > 1.5f) {
        detail = 1.5f;
    }

    CWorldScene::ScaleFadeDist(detail);

    return true;
}

// VERIFY: 782f4c26 manual
// OFFSET: 0x0078DCB0
bool CWorldParam::ExtShadowQualityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t mode = SStrToInt(value);
    ConsoleWrite(CShadowCache::GetShadowModeDesc(mode), DEFAULT_COLOR);

    if (!CShadowCache::ValidateShadowMode(static_cast<EShadowMode>(mode))) {
        return false;
    }

    CShadowCache::SetShadowMode(static_cast<EShadowMode>(mode));

    return true;
}

// VERIFY: 8b8fa7e3 auto
// OFFSET: 0x0078DCF0
bool CWorldParam::ProjectedTexturesCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        ConsoleWrite("Projected textures enabled.", DEFAULT_COLOR);
        CWorld::enables2 |= Enable_ProjectedTextures;
    } else {
        ConsoleWrite("Projected textures disabled.", DEFAULT_COLOR);
        CWorld::enables2 &= ~Enable_ProjectedTextures;
    }

    return true;
}

// VERIFY: c1590fd6 manual
// OFFSET: 0x0078DE60
bool CWorldParam::SpecularCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (!SStrToInt(value)) {
        ConsoleWrite("Specular disabled on restart.", DEFAULT_COLOR);
        CWorld::enables &= ~Enables::Enable_Specular;

        return true;
    }

    if (g_theGxDevicePtr->Caps().m_shaderTargets[GxSh_Pixel] <= GxShPS_none) {
        ConsoleWrite("Specular not enabled.  Requires pixel shaders.", DEFAULT_COLOR);

        return false;
    }

    ConsoleWrite("Specular enabled on restart.", DEFAULT_COLOR);
    CWorld::enables |= Enables::Enable_Specular;

    return true;
}

// VERIFY: 677c9e7a manual
// OFFSET: 0x0078DED0
bool CWorldParam::MapObjLightLODCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t lod = SStrToInt(value);

    if (lod > 2) {
        ConsoleWrite("MapObjLightLOD must be 0-2", DEFAULT_COLOR);

        return false;
    }

    s_mapObjLightLOD = lod;

    return true;
}

// VERIFY: b09da230 auto
// OFFSET: 0x0078DF00
bool CWorldParam::BaseMipCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t level = SStrToInt(value);

    if (level == g_theGxDevicePtr->DeviceBaseMipLevel()) {
        return true;
    }

    if (level <= 1) {
        g_theGxDevicePtr->DeviceSetBaseMipLevel(level);
        TextureNotifyGxRestart();
        UpdateAllPortraits();
        World::s_texCacheDirty = 1;

        char buffer[256];
        SStrPrintf(buffer, sizeof(buffer), "BaseMip level changed to %d", level);
        ConsoleWrite(buffer, DEFAULT_COLOR);

        return true;
    }

    ConsoleWrite("BaseMip must be 0 or 1", DEFAULT_COLOR);

    return false;
}

// VERIFY: b0d9b0b5 manual
// OFFSET: 0x0078DF90
bool CWorldParam::BspCacheCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (SStrToInt(value)) {
        if (g_BspDigestCache) {
            ConsoleWrite("Enabling BSP node cache (already enabled, so clearing content.)", DEFAULT_COLOR);
            g_BspDigestCache->Reset();
        } else {
            ConsoleWrite("Enabling BSP node cache (first time - starting up)", DEFAULT_COLOR);
            void* mem = SMemAlloc(sizeof(CAaBspDigestCache), __FILE__, __LINE__, 0);
            g_BspDigestCache = mem ? new (mem) CAaBspDigestCache() : nullptr;
        }
    } else if (g_BspDigestCache) {
        ConsoleWrite("Disabling BSP node cache.", DEFAULT_COLOR);
        CAaBspDigestCache* cache = g_BspDigestCache;

        if (cache) {
            cache->Reset();
            delete cache;
        }

        g_BspDigestCache = nullptr;
    } else {
        ConsoleWrite("BSP node cache already disabled.", DEFAULT_COLOR);
    }

    return true;
}

// VERIFY: 6a5bcdbc manual
// OFFSET: 0x0078E070
bool CWorldParam::HWPCFCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t enable = SStrToInt(value);
    uint32_t previous = CWorld::enables2;

    if (enable) {
        if (!g_theGxDevicePtr->Caps().m_rttFormat[12]) {
            ConsoleWrite("Hardware PCF not supported by this graphics card.", DEFAULT_COLOR);

            return false;
        }

        ConsoleWrite("Hardware PCF enabled.", DEFAULT_COLOR);
        CWorld::enables2 |= Enable_HwPcf;
    } else {
        ConsoleWrite("Hardware PCF disabled.", DEFAULT_COLOR);
        CWorld::enables2 &= ~Enable_HwPcf;
    }

    if (previous != CWorld::enables2) {
        CShaderEffect::SetUsePcfFiltering((CWorld::enables2 & Enable_HwPcf) != 0);
        CShadowCache::NotifyTexturesRecreate();
        CMap::InitializePCFShaders();
    }

    return true;
}

// VERIFY: 685d5b59 auto
// OFFSET: 0x0078E110
bool CWorldParam::GxTextureCacheSizeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t size = SStrToInt(value);

    if (size) {
        World::s_texCacheOverride = size << 20;
        g_theGxDevicePtr->TexSetCacheSize(size << 20);

        char buffer[256];
        sprintf(buffer, "Texture cache size set to %dMB.", size);
        ConsoleWrite(buffer, DEFAULT_COLOR);
    } else {
        World::s_texCacheOverride = 0;
        World::s_texCacheDirty = 1;
        ConsoleWrite("Texture cache size set to default.", DEFAULT_COLOR);
    }

    return true;
}

// VERIFY: 9acf82a1 auto
// OFFSET: 0x0078E400
void CWorldParam::Initialize() {
    CWorldParam::cvar_farClipOverride = CVar::Register("farClipOverride", "Override old world graphic settings", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::FarClipOverrideCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_lod = CVar::Register("lod", "Video option: Toggle Lod", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::LodCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_mapShadows = CVar::Register("mapShadows", "Video option: Toggle map shadows", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::MapShadowsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_maxLights = CVar::Register("MaxLights", "Max number of hardware lights", CVAR_FLAGS::CVAR_ARCHIVE, "4", CWorldParam::MaxLightsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_shadowLevel = CVar::Register("shadowLevel", "Terrain shadow map mip level", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::ShadowLevelCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_texLodBias = CVar::Register("texLodBias", "Texture LOD Bias", CVAR_FLAGS::CVAR_ARCHIVE, "0.0", CWorldParam::TexLodBiasCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_farClip = CVar::Register("farclip", "Far clip plane distance", CVAR_FLAGS::CVAR_ARCHIVE, "350", CWorldParam::FarClipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_nearClip = CVar::Register("nearclip", "Near clip plane distance", CVAR_FLAGS::CVAR_ARCHIVE, "0.2", CWorldParam::NearClipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_specular = CVar::Register("specular", "Specularity", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::SpecularCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_mapObjLightLOD = CVar::Register("mapObjLightLOD", "Map object light LOD", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::MapObjLightLODCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_particleDensity = CVar::Register("particleDensity", "Video option: Particle density", CVAR_FLAGS::CVAR_ARCHIVE, "1.0", CWorldParam::ParticleDensityCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_waterLOD = CVar::Register("waterLOD", "Water geometry LOD", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::WaterLodCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_baseMip = CVar::Register("baseMip", "base mipmap level", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::BaseMipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_horizonFarClip = CVar::Register("horizonFarclipScale", "Far clip plane scale for horizon", CVAR_FLAGS::CVAR_ARCHIVE, "4.0", CWorldParam::HorizonFarClipScaleCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_horizonNearClip = CVar::Register("horizonNearclipScale", "Near clip plane scale for horizon", CVAR_FLAGS::CVAR_ARCHIVE, "0.7", CWorldParam::HorizonNearClipScaleCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_showFootprints = CVar::Register("showfootprints", "toggles rendering of footprints", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::ShowFootprintsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_bspCache = CVar::Register("bspcache", "BSP node caching", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::BspCacheCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_footstepBias = CVar::Register("footstepBias", "Unit footstep depth bias", CVAR_FLAGS::CVAR_ARCHIVE, "0.125", CWorldParam::FootstepBiasCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_occlusion = CVar::Register("occlusion", "Use hardware occlusion test", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::HardwareOcclusionCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_worldPoolUsage = CVar::Register("worldPoolUsage", "CGxPool usage static/dynamic", CVAR_FLAGS::CVAR_ARCHIVE, "Dynamic", CWorldParam::WorldPoolUsageCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_terrainAlphaBitDepth = CVar::Register("terrainAlphaBitDepth", "Terrain alpha map bit depth", CVAR_FLAGS::CVAR_ARCHIVE, "8", CWorldParam::TerrainAlphaBitDepthCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_groundEffectDensity = CVar::Register("groundEffectDensity", "Ground effect density", CVAR_FLAGS::CVAR_ARCHIVE, "16", CWorldParam::GroundEffectDensityCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_groundEffectDist = CVar::Register("groundEffectDist", "Ground effect dist", CVAR_FLAGS::CVAR_ARCHIVE, "70.0", CWorldParam::GroundEffectDistCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_objectFade = CVar::Register("objectFade", "Fade objects into view", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::ObjectFadeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_objectFadeZFill = CVar::Register("objectFadeZFill", "Fade objects using ZFill pass ", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::ObjectFadeZFillCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_environmentDetail = CVar::Register("environmentDetail", "Environment detail", CVAR_FLAGS::CVAR_ARCHIVE, "1.0", CWorldParam::EnvironmentDetailCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_hwPCF = CVar::Register("hwPCF", "Hardware PCF Filtering", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::HWPCFCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_extShadowQuality = CVar::Register("extShadowQuality", "Quality of exterior shadows (0-5)", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::ExtShadowQualityCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_projectedTextures = CVar::Register("projectedTextures", "Projected Textures", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::ProjectedTexturesCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_gxTextureCacheSize = CVar::Register("gxTextureCacheSize", "GX Texture Cache Size", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::GxTextureCacheSizeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CVar::Register("spellEffectLevel", "Video Option: Spell Effects", CVAR_FLAGS::CVAR_ARCHIVE, "9", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    // Registered after farclip: the callback re-applies it under the restored cap.
    CWorldParam::cvar_maxFarClip = CVar::Register("maxFarClip", "Far clip cap in yards, 0 = stock per-map cap", CVAR_FLAGS::CVAR_ARCHIVE, "0", CWorldParam::MaxFarClipCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CWorldParam::cvar_fogFollowsFarClip = CVar::Register("fogFollowsFarClip", "End the fog at the far clip instead of the zone fog distance", CVAR_FLAGS::CVAR_ARCHIVE, "0", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    ConsoleCommandRegister("viewdist", ConsoleCommand_ViewDist, CATEGORY_GRAPHICS, "<yards>, 0 = stock");
    CVar* modelPhysics = CVar::Register("modelPhysics", "Simulate retail models' physics rigs (capes, plumes, chains)", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelPhysicsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CVar* modelWind = CVar::Register("modelWind", "Blow retail models' physics rigs with the wind", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelWindCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2Physics::Configure(M2Physics::Current());
    M2Physics::SetOn(modelPhysics->m_intValue != 0);
    M2Wind::Configure(M2Wind::Current());
    M2Wind::SetOn(modelWind->m_intValue != 0);
    CVar* modelParticleLayers = CVar::Register("modelParticleLayers", "Draw retail particles and ribbons of several textures with all of them", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelParticleLayersCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2ParticleLayers::SetOn(modelParticleLayers->m_intValue != 0);
    CVar* modelRibbonCurve = CVar::Register("modelRibbonCurve", "Draw model ribbons as a curve between their edges: 0 off, 1 retail models, 2 every model", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelRibbonCurveCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2RibbonCurve::SetMode(modelRibbonCurve->m_intValue);
    CVar* modelDepthFade = CVar::Register("modelDepthFade", "Fade blended model batches where they near the world behind them (Vulkan): 0 off, 1 on, 2 draw the depth they read", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelDepthFadeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2DepthFade::SetMode(modelDepthFade->m_intValue);
    CVar* modelDepthFadeScale = CVar::Register("modelDepthFadeScale", "The depth fade: one over the yards a model batch fades over (0.1 to 10)", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelDepthFadeScaleCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2DepthFade::SetScale(modelDepthFadeScale->m_floatValue);
    CVar* modelDepthFadeExponent = CVar::Register("modelDepthFadeExponent", "The depth fade: the curve of the fade (0.25 to 4)", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelDepthFadeExponentCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2DepthFade::SetExponent(modelDepthFadeExponent->m_floatValue);
    CVar* modelDepthFadeModels = CVar::Register("modelDepthFadeModels", "The depth fade's models: 0 all, 1 spells, particles and world, 2 spells and particles", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelDepthFadeModelsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2DepthFade::SetModels(modelDepthFadeModels->m_intValue);
    CVar* modelEdgeFade = CVar::Register("modelEdgeFade", "Fade converted retail models' edge-fade batches toward their silhouette (vs_3_0 and ps_3_0 devices): 0 off, 1 on, 2 only batches with an EDGF record. Turning it on takes models loaded afterwards", CVAR_FLAGS::CVAR_ARCHIVE, "1", ModelEdgeFadeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2EdgeFadeDraw::SetMode(modelEdgeFade->m_intValue);
    CVar* modelGroundConform = CVar::Register("modelGroundConform", "Lay flat spell effects on the ground's relief (Vulkan, experimental): 0 off, 1 on", CVAR_FLAGS::CVAR_ARCHIVE, "0", ModelGroundConformCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2GroundConform::SetOn(modelGroundConform->m_intValue != 0);
    CVar* modelGroundConformFlatness = CVar::Register("modelGroundConformFlatness", "The ground conform: a spell model's height over its width to count as flat (0.005 to 0.5)", CVAR_FLAGS::CVAR_ARCHIVE, "0.05", ModelGroundConformFlatnessCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2GroundConform::SetFlatness(modelGroundConformFlatness->m_floatValue);
    CVar* modelGroundConformReach = CVar::Register("modelGroundConformReach", "The ground conform: yards under a flat effect the ground is looked for (0.5 to 20)", CVAR_FLAGS::CVAR_ARCHIVE, "2.5", ModelGroundConformReachCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2GroundConform::SetReach(modelGroundConformReach->m_floatValue);
    CVar* modelGroundConformResolution = CVar::Register("modelGroundConformResolution", "The ground conform: the side of its offscreen target in pixels (128 to 2048)", CVAR_FLAGS::CVAR_ARCHIVE, "512", ModelGroundConformResolutionCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    M2GroundConform::SetResolution(modelGroundConformResolution->m_intValue);

    AddConsoleDeviceDefaultCallback(CWorldParam::SetDefaults);

    if (ConsoleDeviceHardwareChanged()) {
        for (uint32_t page = OPTION_PAGE_0; page < NUM_OPTION_PAGES; page++) {
            CWorldParam::SetDefaults(static_cast<OPTION_PAGE>(page));
        }
    }

    CVar* videoOptionsVersion = CVar::Lookup("videoOptionsVersion");

    if (!videoOptionsVersion || videoOptionsVersion->m_intValue < 2) {
        CWorldParam::SetDefaultParticleDensity();
        CWorldParam::SetDefaultProjectedTextures();
    }
}
