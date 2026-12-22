#include "Engine/Source/Retail/CascSource.h"
#include <set>
#include "Engine/Source/Retail/BakeBlp.h"
#include "Engine/Source/Retail/ConvertedCache.h"
#include "Engine/Source/Retail/RetailModel.h"
#include "Engine/Source/Retail/RetailComposite.h"
#include "Engine/Source/Retail/RetailPlayerBody.h"

// Players on retail bodies (RetailPlayerBody.h): the body and look of an appearance, and its skin composed by
// retail's texture layers and served under PlayerSkinName.

namespace Retail {

bool CascSource::LoadPlayerTables(std::string& error) {
    Db2Table options, requirements, sections, materials;
    if (!this->ReadTables({ { CHR_CUSTOMIZATION_OPTION_FDID, &options }, { CHR_CUSTOMIZATION_REQ_FDID, &requirements },
            { CHAR_COMPONENT_TEXTURE_SECTIONS_FDID, &sections }, { CHR_MODEL_MATERIAL_FDID, &materials } }, error)) {
        return false;
    }
    this->m_hasPlayerTables = this->m_playerOptions.Load(options, error) && this->m_playerRequirements.Load(requirements, error)
        && this->m_skinLayouts.Load(sections, materials, error);
    return this->m_hasPlayerTables;
}

bool CascSource::HasPlayerTables() {
    if (!this->m_configured) {
        return false;
    }
    std::call_once(this->m_playerTablesRead, [this] {
        std::string error;
        if (!this->LoadPlayerTables(error)) {
            this->Warn("player tables: " + error);
        }
    });
    return this->m_hasPlayerTables;
}

const RetailGuildTabards* CascSource::GuildTabards() {
    if (!this->m_configured) {
        return nullptr;
    }
    std::call_once(this->m_guildTabardsRead, [this] {
        Db2Table backgrounds, borders, emblems;
        std::string error;
        this->m_hasGuildTabards = this->ReadTables({ { GUILD_TABARD_BACKGROUND_FDID, &backgrounds }, { GUILD_TABARD_BORDER_FDID, &borders },
                                      { GUILD_TABARD_EMBLEM_FDID, &emblems } }, error)
            && this->m_guildTabards.Load(backgrounds, borders, emblems, error);
        if (!this->m_hasGuildTabards) {
            this->Warn("guild tabard tables: " + error);
        }
    });
    return this->m_hasGuildTabards ? &this->m_guildTabards : nullptr;
}

// The race and sex's retail race, refused with error when a table did not load or it has no retail body.
const RetailRace* CascSource::PlayerRace(uint32_t raceId, uint32_t sex, std::string& error) {
    const RetailRaces* races = this->Races();
    if (!races || !this->Displays() || !this->NpcTables() || !this->HasPlayerTables()) {
        error = "the race, display, NPC or player tables did not load";
        return nullptr;
    }
    const RetailRace* race = races->Race(raceId);
    if (!race || sex > 1 || !race->displays[sex]) {
        error = "race " + std::to_string(raceId) + " sex " + std::to_string(sex) + " has no retail body";
        return nullptr;
    }
    return race;
}

bool CascSource::PlayerBody(const PlayerAppearance& appearance, PlayerBodyPlan& plan, std::string& error) {
    const RetailRace* race = this->PlayerRace(appearance.race, appearance.sex, error);
    if (!race) {
        return false;
    }
    const RetailRaces* races = this->Races();
    const RetailDisplays* displays = this->Displays();
    const RetailNpcTables* npc = this->NpcTables();
    const RetailDisplay* display = displays->Display(race->displays[appearance.sex]);
    const RetailCreatureModel* model = display ? displays->Model(display->modelId) : nullptr;
    if (!model) {
        error = "the body display " + std::to_string(race->displays[appearance.sex]) + " has no retail model";
        return false;
    }

    plan.retailModelId = display->modelId;
    plan.fileDataId = model->fileDataId;
    plan.layout = race->layouts[appearance.sex];
    plan.layers = races->TextureLayers(plan.layout);
    const CustomizationIndex& index = npc->Customization();
    uint32_t chrModel = race->chrModels[appearance.sex];
    LookOptions look = {};
    LookOptionsOf(chrModel, look);
    plan.look = index.LookOf(PlayerChoices(index, this->m_playerRequirements, look, this->m_playerOptions.Options(chrModel), appearance));
    return true;
}

bool CascSource::PlayerBodyDraws(uint32_t raceId, uint32_t sex, std::string& error) {
    PlayerBodyCheck* body;
    {
        std::lock_guard<std::mutex> lock(this->m_playerMutex);
        body = &this->m_playerBodies[raceId * 2 + sex];
    }
    std::call_once(body->checked, [&] { body->draws = this->CheckPlayerBody(raceId, sex, body->error); });
    error = body->error;
    return body->draws;
}

bool CascSource::CheckPlayerBody(uint32_t raceId, uint32_t sex, std::string& error) {
    PlayerAppearance appearance;
    appearance.race = raceId;
    appearance.sex = sex;
    PlayerBodyPlan plan;
    if (!this->PlayerBody(appearance, plan, error)) {
        return false;
    }
    if (this->ModelGeosets(plan.fileDataId).empty()) {
        error = "its body " + std::to_string(plan.fileDataId) + " cannot be read";
        return false;
    }

    uint32_t chrModel = this->Races()->Race(raceId)->chrModels[sex];
    LookOptions look = {};
    LookOptionsOf(chrModel, look);
    std::vector<uint32_t> files = PlayerTextureFiles(this->NpcTables()->Customization(), this->m_playerRequirements, look, this->m_playerOptions.Options(chrModel));
    FileAccess access;
    access.held = [this](uint32_t file) { return this->Holds(file); };
    access.read = [this](uint32_t file, std::string& readError) {
        std::vector<uint8_t> bytes;
        return this->ReadOriginal(file, bytes, readError);
    };
    if (!FilesCanBeHad(files, access, error)) {
        error = "its textures cannot be read: " + error;
        return false;
    }
    return true;
}

// The retail displays of the worn items; an item retail lacks (a custom display) is left out with a warning.
WornDisplays CascSource::WornDisplaysOf(const std::string& name, const WornItems& items) {
    WornDisplays worn = {};
    const RetailItemDisplays* displays = items == WornItems {} ? nullptr : this->ItemDisplays();
    for (size_t slot = 0; displays && slot < PLAYER_WORN_SLOTS; slot++) {
        worn[slot] = items[slot] ? displays->Display(items[slot]) : nullptr;
        if (items[slot] && !worn[slot]) {
            this->Warn("player skin " + name + ": item display " + std::to_string(items[slot]) + " is not retail's, left out");
        }
    }
    return worn;
}

bool CascSource::ReadPlayerSkin(const PlayerAppearance& appearance, std::vector<uint8_t>& bytes, std::string& error) {
    std::string name = PlayerSkinName(appearance);
    PlayerSkin* skin;
    {
        std::lock_guard<std::mutex> lock(this->m_playerMutex);
        skin = &this->m_playerSkins[name];
    }
    std::lock_guard<std::mutex> lock(skin->composing);
    if (!skin->composed) {
        if (!this->ComposePlayerSkin(name, appearance, skin->bytes, error)) {
            return false;
        }
        skin->composed = true;
    }
    bytes = skin->bytes;
    return true;
}

bool CascSource::ComposePlayerSkin(const std::string& name, const PlayerAppearance& appearance, std::vector<uint8_t>& bytes, std::string& error) {
    PlayerBodyPlan plan;
    if (!this->PlayerBody(appearance, plan, error)) {
        return false;
    }
    const SkinLayout* layout = this->m_skinLayouts.Layout(plan.layout);
    if (!layout) {
        error = "layout " + std::to_string(plan.layout) + " has no skin size";
        return false;
    }
    uint32_t width = layout->width >> PLAYER_SKIN_SHIFT;
    uint32_t height = layout->height >> PLAYER_SKIN_SHIFT;
    WornOutfit outfit(this->WornDisplaysOf(name, appearance.worn));
    const RetailGuildTabards* tabards = appearance.guild.worn ? this->GuildTabards() : nullptr;
    GuildFiles guild = tabards ? tabards->Files(appearance.guild) : GuildFiles {};
    outfit.guild = tabards ? &guild : nullptr;
    std::vector<PlannedLayer> planned = PlanSkinLayers(plan.layers, *layout, UncoveredMaterials(plan.look.materials, outfit, appearance.sex), width, height);
    if (planned.empty()) {
        error = "no skin layer of layout " + std::to_string(plan.layout) + " has a chosen material";
        return false;
    }
    std::vector<PlannedLayer> worn = PlanWornLayers(outfit, appearance.sex, *layout, width, height);
    planned.insert(planned.end(), worn.begin(), worn.end());

    // A layer whose file does not read or decode is left out, with a warning; the rest still draw.
    std::map<uint32_t, Image> images;
    std::vector<CompositeLayer> layers;
    for (const PlannedLayer& layer : planned) {
        auto [image, added] = images.try_emplace(layer.file);
        std::vector<uint8_t> original;
        std::string fileError;
        if (added && (!this->ReadOriginal(layer.file, original, fileError) || !DecodeBakeBlp(original, image->second, fileError))) {
            this->Warn("player skin " + name + ": layer file " + std::to_string(layer.file) + " left out: " + fileError);
        }
        if (image->second.width) {
            layers.push_back({ &image->second, layer.rect, layer.blend });
        }
    }

    Image skin = Compose(width, height, layers);
    MakeOpaque(skin);
    bytes = EncodeRawBlp(skin);
    return true;
}

void CascSource::PrefetchPlayers(const std::vector<PlayerAppearance>& players) {
    this->QueuePlayers(players, false);
}

void CascSource::PrefetchPlayerBodies(const std::vector<PlayerAppearance>& players) {
    this->QueuePlayers(players, true);
}

void CascSource::QueuePlayers(const std::vector<PlayerAppearance>& players, bool bodyOnly) {
    if (!this->m_configured) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(this->m_playerPrefetchMutex);
        this->m_playerQueue.clear();
        for (const PlayerAppearance& player : players) {
            this->m_playerQueue.push_back({ player, bodyOnly });
        }
        this->m_playersListed = !players.empty();
        this->m_playersDrop |= players.empty();
        this->m_holdsPlayerModels = !players.empty();
        if (!players.empty() && !this->m_playerPrefetchWorker.joinable()) {
            this->m_playerPrefetchWorker = std::thread([this] { this->PlayerPrefetchLoop(); });
        }
    }
    this->m_playerPrefetchWake.notify_one();
}

void CascSource::PlayerPrefetchLoop() {
    std::unique_lock<std::mutex> lock(this->m_playerPrefetchMutex);
    while (true) {
        this->m_playerPrefetchWake.wait(lock, [this] { return this->m_playerPrefetchStop || this->m_playersDrop || !this->m_playerQueue.empty(); });
        if (this->m_playerPrefetchStop) {
            return;
        }
        if (this->m_playersDrop) {
            this->m_playersDrop = false;
            lock.unlock();
            this->DropPlayers();
            lock.lock();
            continue;
        }
        if (this->m_playersListed) {
            this->m_playersListed = false;
            std::deque<PlayerAhead> listed = this->m_playerQueue;
            lock.unlock();
            this->KeepPlayerModels(listed);
            lock.lock();
            continue;
        }
        PlayerAhead player = this->m_playerQueue.front();
        this->m_playerQueue.pop_front();
        lock.unlock();
        this->PrefetchPlayer(player);
        lock.lock();
    }
}

// What fails is dropped here: drawing the player fails the same way and logs why.
void CascSource::PrefetchPlayer(const PlayerAhead& player) {
    const PlayerAppearance& appearance = player.appearance;
    std::string error;
    PlayerBodyPlan plan;
    if (!this->PlayerBodyDraws(appearance.race, appearance.sex, error) || !this->PlayerBody(appearance, plan, error)) {
        return;
    }
    this->HoldPlayerModel({ plan.fileDataId, ConvertedNpcBodyPath(this->m_config, plan.fileDataId), true }, player.bodyOnly);
    if (player.bodyOnly) {
        return;
    }
    std::vector<uint8_t> bytes;
    this->ReadPlayerSkin(appearance, bytes, error);
}

void CascSource::HoldPlayerModel(const Conversion& conversion, bool again) {
    PlayerModel* body;
    {
        std::lock_guard<std::mutex> lock(this->m_playerMutex);
        body = &this->m_playerModels[conversion.fileDataId];
    }
    std::lock_guard<std::mutex> lock(body->reading);
    if ((body->read && !again) || body->held) {
        return;
    }
    this->PrefetchModel(conversion);
    auto model = std::make_shared<ConvertedModel>();
    if (ReadConvertedCache(conversion.cachePath, ConverterKey(), *model)) {
        body->held = std::move(model);
    }
}

bool CascSource::TakePlayerModel(const Conversion& conversion, ConvertedModel& model) {
    if (!conversion.playerBody || !this->m_holdsPlayerModels) {
        return false;
    }
    PlayerModel* body;
    {
        std::lock_guard<std::mutex> lock(this->m_playerMutex);
        body = &this->m_playerModels[conversion.fileDataId];
    }
    std::lock_guard<std::mutex> lock(body->reading);
    body->read = true;
    if (!body->held) {
        return false;
    }
    model = std::move(*body->held);
    body->held.reset();
    return true;
}

// Drops the held models of bodies none of the players has: a list of every race's bodies would otherwise add to the last.
void CascSource::KeepPlayerModels(const std::deque<PlayerAhead>& players) {
    std::set<uint32_t> listed;
    for (const PlayerAhead& player : players) {
        PlayerBodyPlan plan;
        std::string error;
        if (this->PlayerBody(player.appearance, plan, error)) {
            listed.insert(plan.fileDataId);
        }
    }
    std::lock_guard<std::mutex> lock(this->m_playerMutex);
    for (auto& [fileDataId, body] : this->m_playerModels) {
        std::lock_guard<std::mutex> reading(body.reading);
        if (!listed.count(fileDataId)) {
            body.held.reset();
        }
    }
}

// The skins go too: the creation screen composes one for every look it is shown, 2.8 MB each.
void CascSource::DropPlayers() {
    std::lock_guard<std::mutex> lock(this->m_playerMutex);
    for (auto& [name, skin] : this->m_playerSkins) {
        std::lock_guard<std::mutex> composing(skin.composing);
        skin.composed = false;
        skin.bytes = {};
    }
    for (auto& [fileDataId, body] : this->m_playerModels) {
        std::lock_guard<std::mutex> reading(body.reading);
        body.read = false;
        body.held.reset();
    }
}

void CascSource::StopPlayerPrefetch() {
    {
        std::lock_guard<std::mutex> lock(this->m_playerPrefetchMutex);
        this->m_playerPrefetchStop = true;
    }
    this->m_playerPrefetchWake.notify_one();
    if (this->m_playerPrefetchWorker.joinable()) {
        this->m_playerPrefetchWorker.join();
    }
}

}
