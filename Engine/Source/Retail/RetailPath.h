#ifndef ENGINE_SOURCE_RETAIL_RETAILPATH_H
#define ENGINE_SOURCE_RETAIL_RETAILPATH_H

#include <array>
#include <cstdint>
#include <map>
#include <string>

namespace Retail {

constexpr const char* RETAIL_PREFIX = "retail/";
constexpr const char* RETAIL_FILE_PREFIX = "retail-";

// Lowercase with forward slashes, the form every lookup below expects.
std::string NormalizePath(const char* name);

bool IsRetailPath(const std::string& normalized);

// "retail/916541.m2" -> 916541, and a retail file name in any folder: "item/objectcomponents/weapon/
// retail-8266369.m2" -> 8266369. False for other paths and for ids that are not plain decimal or overflow.
bool ParseRetailPath(const std::string& normalized, uint32_t& fileDataId);

// The name a served display row gives a retail file where the client puts a stock folder before it: "retail-<fdid>",
// to which the client adds its own extension (or the row does, for a model).
std::string RetailFileName(uint32_t fileDataId);

// The name a served display row gives a body section's texture, to which the client adds "_U", else "_M" or "_F" by
// the character's gender: "retail-<fdid>" when one file is for both, else "retail-<male>-<female>" (0 for none).
// ParseRetailPath reads back "_u" of the first and "_m" / "_f" of the second.
std::string RetailBodyTextureName(uint32_t male, uint32_t female);

// A helm as the client asks for it (ComposeHelmModelFilePath): the served model's name, then the race's ChrRaces
// ClientPrefix and M or F, "item/objectcomponents/head/retail-<fdid>_hum.m2". It means the file of fdid's model
// resource for that race and gender (RetailItemDisplays::RaceFile).
struct RaceFileRequest {
    uint32_t fileDataId = 0;
    uint32_t race = 0;     // ChrRaces id of a stock race (1 to 11); 0 for another prefix, which the race tables resolve.
    uint32_t gender = 0;   // 0 male, 1 female.
    std::string prefix;    // The two letters, lowercase.
};

// "retail-<fdid>_<prefix><m|f>.<ext>" in any folder, for any two-letter prefix: the stock races' by the table here,
// a served race's (a retail ClientPrefix, "kt") by RetailRaces.
bool ParseRaceFileName(const std::string& normalized, RaceFileRequest& request);

// Where a player on a retail body asks for its helms: the race file in a folder of its own, so it hangs as retail made
// it for the retail head, where one asked for from the head folder is refit to the 3.3.5 head (HelmFit.h).
constexpr const char* RETAIL_HEAD_HELM_FOLDER = "Item\\ObjectComponents\\Head\\RetailHead\\";

// A retail HD bake warped onto an installed body, as a served Extra row names it: "retail-<fdid>_bake<race><m|f>.blp"
// in any folder (the client puts Textures\BakedNpcTextures\ before it).
struct WarpedBakeRequest {
    uint32_t fileDataId = 0;
    uint32_t race = 0;
    uint32_t gender = 0;   // 0 male, 1 female.
};

std::string WarpedBakeName(uint32_t fileDataId, uint32_t race, uint32_t gender);
bool ParseWarpedBakeName(const std::string& normalized, WarpedBakeRequest& request);

// A retail NPC body's bake as a served Extra row names it: "retail-<fdid>_npc<extra>.blp", the file as is. The Extra
// id lets the character component find the row's look (RetailBodyLook) by the skin it draws.
std::string NpcBakeName(uint32_t fileDataId, uint32_t extraId);
bool ParseNpcBakeName(const std::string& normalized, uint32_t& fileDataId, uint32_t& extraId);

// A retail player-race body asked for as an NPC body, as a served CreatureModelData row names it:
// "Character\retail-<fdid>_npcbody.m2". It converts with its character textures (ModelSources::playerBody), which a
// plain read of the same file refuses.
std::string NpcBodyModelName(uint32_t fileDataId);
bool ParseNpcBodyPath(const std::string& normalized, uint32_t& fileDataId);

// The slots whose items paint a player's skin, in the character component's ITEM_SLOT order from the shirt: shirt,
// chest, belt, pants, boots, bracers, gloves and tabard.
constexpr size_t PLAYER_WORN_SLOTS = 8;
using WornItems = std::array<uint32_t, PLAYER_WORN_SLOTS>;   // Item display ids, 0 for none.

// The guild tabard design a player wears (ApplyGuildColor's values); worn 0 for none, the rest 0 then.
struct GuildDesign {
    uint32_t worn = 0;
    uint32_t background = 0;
    uint32_t border = 0;
    uint32_t borderColor = 0;
    uint32_t emblem = 0;
    uint32_t emblemColor = 0;

    bool operator==(const GuildDesign& other) const {
        return worn == other.worn && background == other.background && border == other.border && borderColor == other.borderColor && emblem == other.emblem
            && emblemColor == other.emblemColor;
    }
};

// A player's 3.3.5 appearance, which a player on a retail body (RetailPlayerBody.h) draws its composed skin from.
struct PlayerAppearance {
    uint32_t race = 0;
    uint32_t sex = 0;
    uint32_t classId = 0;   // Which customization choices the look may pick (ChrCustomizationReq).
    uint32_t skin = 0;
    uint32_t face = 0;
    uint32_t hairStyle = 0;
    uint32_t hairColor = 0;
    uint32_t facialHair = 0;
    WornItems worn = {};
    GuildDesign guild;

    bool operator==(const PlayerAppearance& other) const {
        return race == other.race && sex == other.sex && classId == other.classId && skin == other.skin && face == other.face && hairStyle == other.hairStyle
            && hairColor == other.hairColor && facialHair == other.facialHair && worn == other.worn
            && guild == other.guild;
    }
};

// The composed skin of a player on a retail body: "retail-player-<race>-<sex>-<class>-<skin>-<face>-<hair style>-<hair
// colour>-<facial hair>-<the worn items>-<the guild design>.blp" in any folder (the character component puts Textures\BakedNpcTextures\ before it and draws
// it as an NPC's bake). The name is the whole request, so the same look shares one texture.
std::string PlayerSkinName(const PlayerAppearance& appearance);
bool ParsePlayerSkinName(const std::string& normalized, PlayerAppearance& appearance);

// The stock race's ClientPrefix, lowercase as a normalized path has it: "hu" for 1 to "dr" for 11; empty otherwise.
std::string RacePrefix(uint32_t race);

// Rows of "FDID;client\path" that serve a retail file in place of a stock path.
class AliasTable {
    public:
    bool Parse(const std::string& text, std::string& error);
    bool Find(const std::string& normalized, uint32_t& fileDataId) const;
    size_t Size() const { return this->m_ids.size(); }

    private:
    std::map<std::string, uint32_t> m_ids;
};

// What CASC serves: retail/<FileDataID>.<ext> directly under retail/, retail file names (helms, warped bakes and
// player skins included) in any folder, and aliased stock paths. Named paths
// under retail/ stay with the MPQs, where downported content already lives.
bool ClaimsPath(const std::string& normalized, const AliasTable& aliases);

// The skin the client asks for for view of model, as MakeSkinFileName builds it: the path without its
// extension, then the two-digit view and ".skin".
std::string SkinPathFor(const std::string& model, uint32_t view);

}

#endif
