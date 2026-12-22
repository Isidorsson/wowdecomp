#include "WoW/Source/DB/RetailPlayerRecords.h"
#include "WoW/Source/Glue/Types.h"

#if defined(WOWDECOMP_RETAIL_ASSETS)

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "Engine/Source/Retail/CascSource.h"
#include "Engine/Source/Retail/RetailBodyLook.h"
#include "Engine/Source/Retail/RetailDisplays.h"
#include "Engine/Source/Retail/RetailPlayerBody.h"
#include "Engine/Source/Retail/RetailPlayerLook.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/ChrRacesRec.h"

static const char* const BAKED_TEXTURE_FOLDER = "Textures\\BakedNpcTextures\\";

// Built once per skin name and kept for the session: the component holds the views. Map nodes never move.
struct ServedPlayerLook {
    bool served = false;
    std::vector<uint32_t> geosets;
    std::vector<uint32_t> chosenGeosets;
    std::vector<std::string> texturePaths;
    std::vector<RetailBodyTextureView> textures;   // Naming texturePaths.
};

static std::mutex s_mutex;
static std::map<uint32_t, int32_t> s_bodyModels;   // race * 2 + sex to the body's served model id, 0 for none.
static std::map<std::string, ServedPlayerLook> s_looks;

static_assert(RETAIL_LOOK_PARTS == Retail::LOOK_PARTS && RETAIL_LOOK_FACIAL_HAIR == Retail::LOOK_FACIAL_HAIR, "look parts in one order");

// The race and sex whose ChrRaces player display is displayId.
static bool PlayerDisplayRace(int32_t displayId, uint32_t& race, uint32_t& sex) {
    for (int32_t i = 0; i < g_chrRacesDB.m_numRecords; i++) {
        const ChrRacesRec& rec = g_chrRacesDB.m_records[i];
        if (rec.m_maleDisplayID == displayId || rec.m_femaleDisplayID == displayId) {
            race = static_cast<uint32_t>(rec.m_id);
            sex = rec.m_maleDisplayID == displayId ? 0 : 1;
            return true;
        }
    }
    return false;
}

// Once per race and sex; a body or texture that cannot be had keeps the installed body, with one warning.
static int32_t BodyModelOf(uint32_t race, uint32_t sex) {
    std::lock_guard<std::mutex> lock(s_mutex);
    auto [found, added] = s_bodyModels.try_emplace(race * 2 + sex, 0);
    if (added) {
        Retail::CascSource& source = Retail::CascSource::Instance();
        Retail::PlayerBodyPlan plan;
        std::string error;
        Retail::PlayerAppearance appearance;
        appearance.race = race;
        appearance.sex = sex;
        if (source.PlayerBody(appearance, plan, error) && source.PlayerBodyDraws(race, sex, error)) {
            found->second = static_cast<int32_t>(Retail::SyntheticNpcBodyModelId(plan.retailModelId));
        } else {
            source.Warn("race " + std::to_string(race) + " sex " + std::to_string(sex) + " keeps the installed body: " + error);
        }
    }
    return found->second;
}

static bool DrawsRetailBody(uint32_t race, uint32_t sex) {
    return Retail::PlayerBodyIsRetail(Retail::CascSource::Instance().PlayerBodyMode(), race, sex) && BodyModelOf(race, sex);
}

bool RetailPlayerBodyModel(int32_t displayId, int32_t& modelId) {
    uint32_t race = 0;
    uint32_t sex = 0;
    if (Retail::CascSource::Instance().PlayerBodyMode() == Retail::PlayerBodies::Stock || !PlayerDisplayRace(displayId, race, sex)
        || !DrawsRetailBody(race, sex)) {
        return false;
    }
    modelId = BodyModelOf(race, sex);
    return true;
}

static Retail::PlayerAppearance AppearanceOf(const CharacterPreferences& preferences, const RetailPlayerOutfit& outfit) {
    Retail::PlayerAppearance appearance;
    appearance.race = preferences.m_raceID;
    appearance.sex = preferences.m_sexID;
    appearance.classId = preferences.m_classId;
    appearance.skin = preferences.m_skinID;
    appearance.face = preferences.m_faceId;
    appearance.hairStyle = preferences.m_hairStyleId;
    appearance.hairColor = preferences.m_hairColorId;
    appearance.facialHair = preferences.m_facialHairId;
    if (outfit.worn) {
        std::copy(outfit.worn, outfit.worn + Retail::PLAYER_WORN_SLOTS, appearance.worn.begin());
    }
    if (const RetailGuildDesign* guild = outfit.guild) {
        auto value = [](int32_t v) { return static_cast<uint32_t>(v < 0 ? 0 : v); };
        appearance.guild = { 1, value(guild->background), value(guild->border), value(guild->borderColor), value(guild->emblem), value(guild->emblemColor) };
    }
    return appearance;
}

bool RetailPlayerSkinPath(const CharacterPreferences& preferences, const RetailPlayerOutfit& outfit, char* path, size_t size) {
    if (!DrawsRetailBody(preferences.m_raceID, preferences.m_sexID)) {
        return false;
    }
    std::snprintf(path, size, "%s%s", BAKED_TEXTURE_FOLDER, Retail::PlayerSkinName(AppearanceOf(preferences, outfit)).c_str());
    return true;
}

// Whether the bodies can be drawn is left to the worker: asking here would check a race's textures on this thread.
void PrepareRetailPlayers(const RetailPlayer* players, size_t count) {
    Retail::CascSource& source = Retail::CascSource::Instance();
    std::vector<Retail::PlayerAppearance> appearances;
    for (size_t i = 0; i < count; i++) {
        const CharacterPreferences& preferences = *players[i].preferences;
        if (Retail::PlayerBodyIsRetail(source.PlayerBodyMode(), preferences.m_raceID, preferences.m_sexID)) {
            appearances.push_back(AppearanceOf(preferences, players[i].outfit));
        }
    }
    source.PrefetchPlayers(appearances);
}

void PrepareRetailBodies(const RetailPlayerBody* bodies, size_t count) {
    Retail::CascSource& source = Retail::CascSource::Instance();
    std::vector<Retail::PlayerAppearance> appearances;
    for (size_t i = 0; i < count; i++) {
        if (Retail::PlayerBodyIsRetail(source.PlayerBodyMode(), bodies[i].race, bodies[i].sex)) {
            Retail::PlayerAppearance& appearance = appearances.emplace_back();
            appearance.race = bodies[i].race;
            appearance.sex = bodies[i].sex;
        }
    }
    source.PrefetchPlayerBodies(appearances);
}

// The paths are reserved first: each view names its path's characters.
static void FillTextureViews(const std::vector<Retail::LookTexture>& textures, std::vector<std::string>& paths, std::vector<RetailBodyTextureView>& views) {
    paths.reserve(textures.size());
    for (const Retail::LookTexture& texture : textures) {
        paths.push_back("Character\\" + Retail::RetailFileName(texture.file) + ".blp");
        views.push_back({ texture.type, paths.back().c_str() });
    }
}

static void BuildPlayerLook(const Retail::PlayerAppearance& appearance, ServedPlayerLook& served) {
    Retail::CascSource& source = Retail::CascSource::Instance();
    Retail::PlayerBodyPlan plan;
    std::string error;
    if (!source.PlayerBody(appearance, plan, error)) {
        source.Warn("player look " + Retail::PlayerSkinName(appearance) + ": " + error);
        return;
    }
    std::vector<uint32_t> modelGeosets = source.ModelGeosets(plan.fileDataId);
    served.geosets = Retail::RetailBodyGeosets(plan.look, modelGeosets);
    served.chosenGeosets = Retail::RetailBodyChosenGeosets(plan.look, modelGeosets);
    FillTextureViews(Retail::RetailBodyTextures(plan.look, plan.layers), served.texturePaths, served.textures);
    served.served = true;
}

// By the name without the worn items and guild design, which the look does not depend on.
bool FindRetailPlayerLook(const char* npcSkinTexture, RetailBodyLookView& look) {
    Retail::PlayerAppearance appearance;
    if (!npcSkinTexture || !Retail::ParsePlayerSkinName(Retail::NormalizePath(npcSkinTexture), appearance)) {
        return false;
    }
    appearance.worn = {};
    appearance.guild = {};
    std::lock_guard<std::mutex> lock(s_mutex);
    auto [found, added] = s_looks.try_emplace(Retail::PlayerSkinName(appearance));
    if (added) {
        BuildPlayerLook(appearance, found->second);
    }
    const ServedPlayerLook& served = found->second;
    if (!served.served) {
        return false;
    }
    look.geosets = served.geosets.data();
    look.count = served.geosets.size();
    look.chosen = served.chosenGeosets.data();
    look.chosenCount = served.chosenGeosets.size();
    look.textures = served.textures.data();
    look.textureCount = served.textures.size();
    return true;
}

bool IsRetailPlayerSkin(const char* npcSkinTexture) {
    Retail::PlayerAppearance appearance;
    return npcSkinTexture && Retail::ParsePlayerSkinName(Retail::NormalizePath(npcSkinTexture), appearance);
}

#else

bool IsRetailPlayerSkin(const char*) {
    return false;
}

bool RetailPlayerBodyModel(int32_t, int32_t&) {
    return false;
}

bool RetailPlayerSkinPath(const CharacterPreferences&, const RetailPlayerOutfit&, char*, size_t) {
    return false;
}

bool FindRetailPlayerLook(const char*, RetailBodyLookView&) {
    return false;
}

void PrepareRetailPlayers(const RetailPlayer*, size_t) {
}

void PrepareRetailBodies(const RetailPlayerBody*, size_t) {
}

#endif
