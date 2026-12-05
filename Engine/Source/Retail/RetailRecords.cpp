#include "Engine/Source/Retail/RetailRecords.h"
#include <algorithm>
#include <cmath>
#include <set>
#include "Engine/Source/Retail/RetailModelData.h"
#include "Engine/Source/Services/ParticleLayers.h"

namespace Retail {

// From version 271 the constant FoV is gone and the record ends in an FoV track. The track's unit is
// unverified, so the stock 3.3.5 values are used, as wow-toolbox-editor's downporter does.
constexpr size_t RETAIL_CAMERA_SIZE = 116;
constexpr size_t CAMERA_SIZE = 100;
constexpr size_t RETAIL_SHARED_FIELDS = 0x04;       // farClip through roll: the same bytes 4 later in 3.3.5.
constexpr size_t RETAIL_FOV_TRACK = 0x60;
constexpr uint32_t PORTRAIT_CAMERA = 0;
constexpr float PORTRAIT_FOV = 0.7f;
constexpr float DEFAULT_FOV = 0.97f;

// Retail emitters are the 3.3.5 record plus 16 bytes of texture scroll at the end.
constexpr size_t RETAIL_PARTICLE_SIZE = 492;
constexpr size_t PARTICLE_SIZE = 476;
constexpr size_t RETAIL_PARTICLE_SCROLL = PARTICLE_SIZE;

namespace ParticleAt {
    constexpr size_t FLAGS = 0x04;
    constexpr size_t TEXTURE = 0x16;
    constexpr size_t BLEND = 0x28;
    constexpr size_t MULTI_TEXTURE_SCALE = 0x2C;      // unused_002C in 3.3.5.
    constexpr size_t GRAVITY = 0x84;
}

// The bits the stock 3.3.5 emitters carry (wow-toolbox-editor downport/limits.rs).
constexpr uint32_t PARTICLE_FLAGS_MASK = 0xFFFFF;
constexpr uint32_t PARTICLE_REFRACTION = 0x100000;
constexpr uint32_t PARTICLE_COMPRESSED_GRAVITY = 0x800000;
constexpr uint16_t PARTICLE_FIRST_TEXTURE = 0x1F;  // Multi-texture packs three 5-bit indices.
constexpr uint8_t PARTICLE_BLEND_BLEND_ADD = 7;
constexpr uint8_t PARTICLE_BLEND_ADD = 4;
constexpr uint16_t INTERPOLATION_HERMITE = 2;      // Hermite and bezier keys carry two tangents.
// One step of a packed gravity magnitude (wowdev M2 "compressed particle gravity").
constexpr float GRAVITY_UNIT = 0.04238648f;

bool ConvertCameras(std::vector<uint8_t>& m2, std::string& error) {
    Span cameras;
    if (!ReadSpan(m2, M2At::CAMERAS, RETAIL_CAMERA_SIZE, "cameras", cameras, error)) {
        return false;
    }

    if (!cameras.count) {
        return true;
    }

    std::vector<uint8_t> converted(cameras.count * CAMERA_SIZE, 0);

    for (uint32_t i = 0; i < cameras.count; i++) {
        size_t from = cameras.At(i, RETAIL_CAMERA_SIZE);
        size_t to = i * CAMERA_SIZE;
        uint32_t type = Get<uint32_t>(m2, from);

        Put<uint32_t>(converted, to, type);
        Put<float>(converted, to + 4, type == PORTRAIT_CAMERA ? PORTRAIT_FOV : DEFAULT_FOV);
        std::memcpy(converted.data() + to + 8, m2.data() + from + RETAIL_SHARED_FIELDS, RETAIL_FOV_TRACK - RETAIL_SHARED_FIELDS);
    }

    Put<uint32_t>(m2, M2At::CAMERAS + 4, AppendAligned(m2, converted));
    return true;
}

static std::string EmitterName(uint32_t index) {
    return "particle emitter " + std::to_string(index);
}

// One 476-byte record in place: features 3.3.5 lacks are dropped, the lossy ones with a warning.
static void ConvertParticle(std::vector<uint8_t>& records, size_t at, uint32_t index, std::vector<std::string>& warnings) {
    uint32_t flags = Get<uint32_t>(records, at + ParticleAt::FLAGS);

    // The other two textures ride in the carried layer records (AppendLayerRecord).
    if (flags & ParticleLayers::MULTI_TEXTURE) {
        Put<uint16_t>(records, at + ParticleAt::TEXTURE, Get<uint16_t>(records, at + ParticleAt::TEXTURE) & PARTICLE_FIRST_TEXTURE);
    }

    if (flags & PARTICLE_REFRACTION) {
        warnings.push_back(EmitterName(index) + ": refraction is drawn as a plain particle");
    }

    Put<uint32_t>(records, at + ParticleAt::FLAGS, flags & PARTICLE_FLAGS_MASK);
    Put<uint16_t>(records, at + ParticleAt::MULTI_TEXTURE_SCALE, 0);

    if (records[at + ParticleAt::BLEND] == PARTICLE_BLEND_BLEND_ADD) {
        records[at + ParticleAt::BLEND] = PARTICLE_BLEND_ADD;
    }
}

// The fields of a retail record 3.3.5's has no room for, as ParticleLayers.h lays them out.
static void AppendLayerRecord(std::vector<uint8_t>& block, const std::vector<uint8_t>& m2, size_t from) {
    size_t at = block.size();
    block.resize(at + ParticleLayers::RECORD_SIZE, 0);
    std::memcpy(block.data() + at + ParticleLayers::RecordAt::FLAGS, m2.data() + from + ParticleAt::FLAGS, 4);
    std::memcpy(block.data() + at + ParticleLayers::RecordAt::TEXTURE, m2.data() + from + ParticleAt::TEXTURE, 2);
    std::memcpy(block.data() + at + ParticleLayers::RecordAt::SCALE, m2.data() + from + ParticleAt::MULTI_TEXTURE_SCALE, 2);
    std::memcpy(block.data() + at + ParticleLayers::RecordAt::SCROLL, m2.data() + from + RETAIL_PARTICLE_SCROLL,
        ParticleLayers::RecordAt::SCROLL_SIZE);
}

bool ConvertParticles(std::vector<uint8_t>& m2, std::vector<uint32_t>& compressed, std::vector<std::string>& warnings, std::string& error) {
    Span particles;
    if (!ReadSpan(m2, M2At::PARTICLES, RETAIL_PARTICLE_SIZE, "particle emitters", particles, error)) {
        return false;
    }

    if (!particles.count) {
        return true;
    }

    std::vector<uint8_t> converted(particles.count * PARTICLE_SIZE, 0);
    std::vector<uint8_t> layers(ParticleLayers::MAGIC, ParticleLayers::MAGIC + sizeof(ParticleLayers::MAGIC));
    layers.resize(ParticleLayers::HEADER_SIZE, 0);
    Put<uint32_t>(layers, sizeof(ParticleLayers::MAGIC), particles.count);
    bool anyLayers = false;

    for (uint32_t i = 0; i < particles.count; i++) {
        size_t from = particles.At(i, RETAIL_PARTICLE_SIZE);
        size_t to = i * PARTICLE_SIZE;
        std::memcpy(converted.data() + to, m2.data() + from, PARTICLE_SIZE);
        AppendLayerRecord(layers, m2, from);
        anyLayers = anyLayers || (Get<uint32_t>(m2, from + ParticleAt::FLAGS) & ParticleLayers::MULTI_TEXTURE);

        if (Get<uint32_t>(converted, to + ParticleAt::FLAGS) & PARTICLE_COMPRESSED_GRAVITY) {
            compressed.push_back(i);
        }

        ConvertParticle(converted, to, i, warnings);
    }

    // Straight after the records, where the client looks for them (ParticleLayers::FindRecords).
    if (anyLayers) {
        converted.insert(converted.end(), layers.begin(), layers.end());
    }
    Put<uint32_t>(m2, M2At::PARTICLES + 4, AppendAligned(m2, converted));
    return true;
}

constexpr size_t RIBBON_SIZE = 0xB0;
constexpr size_t RIBBON_TEXTURES = 0x14;
constexpr size_t RIBBON_MATERIALS = 0x1C;

static std::string TextureList(const std::vector<uint8_t>& m2, const Span& textures, uint32_t from, uint32_t to) {
    std::string list;
    for (uint32_t t = from; t < to; t++) {
        list += (list.empty() ? "" : ", ") + std::to_string(Get<uint16_t>(m2, textures.At(t, 2)));
    }
    return list;
}

static std::string RibbonCut(uint32_t index, const std::vector<uint8_t>& m2, const Span& textures, uint32_t kept) {
    std::string drawn = kept ? "draws texture " + TextureList(m2, textures, 0, kept) + " only" : "draws nothing";
    return "ribbon emitter " + std::to_string(index) + ": " + drawn + "; textures " + TextureList(m2, textures, kept, textures.count) + " have no material";
}

// A ribbon's carried record (ParticleLayers.h): retail's texture count, then its first three textures.
static void AppendRibbonRecord(std::vector<uint8_t>& block, const std::vector<uint8_t>& m2, const Span& textures) {
    size_t at = block.size();
    block.resize(at + ParticleLayers::RIBBON_RECORD_SIZE, 0);
    Put<uint16_t>(block, at, static_cast<uint16_t>(std::min<uint32_t>(textures.count, UINT16_MAX)));

    for (uint32_t k = 0; k < ParticleLayers::RIBBON_TEXTURES; k++) {
        uint16_t texture = k < textures.count ? Get<uint16_t>(m2, textures.At(k, 2)) : ParticleLayers::NO_TEXTURE;
        Put<uint16_t>(block, at + 2 * (k + 1), texture);
    }
}

bool ConvertRibbons(std::vector<uint8_t>& m2, std::vector<std::string>& warnings, std::string& error) {
    Span ribbons;
    if (!ReadSpan(m2, M2At::RIBBONS, RIBBON_SIZE, "ribbon emitters", ribbons, error)) {
        return false;
    }

    std::vector<uint8_t> carried(ParticleLayers::RIBBON_MAGIC, ParticleLayers::RIBBON_MAGIC + sizeof(ParticleLayers::RIBBON_MAGIC));
    carried.resize(ParticleLayers::HEADER_SIZE, 0);
    Put<uint32_t>(carried, sizeof(ParticleLayers::RIBBON_MAGIC), ribbons.count);
    bool anyCarried = false;

    for (uint32_t i = 0; i < ribbons.count; i++) {
        size_t at = ribbons.At(i, RIBBON_SIZE);
        Span textures;
        Span materials;
        if (!ReadSpan(m2, at + RIBBON_TEXTURES, 2, "ribbon textures", textures, error) || !ReadSpan(m2, at + RIBBON_MATERIALS, 2, "ribbon materials", materials, error)) {
            return false;
        }

        AppendRibbonRecord(carried, m2, textures);

        if (textures.count > materials.count) {
            // Three or more are drawn in one pass from the carried record; fewer draw what has a material.
            bool drawnCombined = textures.count >= ParticleLayers::RIBBON_TEXTURES && materials.count;
            anyCarried = anyCarried || drawnCombined;
            if (!drawnCombined) {
                warnings.push_back(RibbonCut(i, m2, textures, materials.count));
            }
            Put<uint32_t>(m2, at + RIBBON_TEXTURES, materials.count);
        }
    }

    // The records move to the end, the carried ones straight after them (ParticleLayers::FindRibbonRecords).
    if (anyCarried) {
        std::vector<uint8_t> records(m2.begin() + ribbons.offset, m2.begin() + ribbons.offset + ribbons.count * RIBBON_SIZE);
        records.insert(records.end(), carried.begin(), carried.end());
        Put<uint32_t>(m2, M2At::RIBBONS + 4, AppendAligned(m2, records));
    }

    return true;
}

// A packed key (int8 x, int8 y, int16 magnitude; z completes the unit vector, flipped by a negative
// magnitude) as the 3.3.5 gravity float, which pulls along -z.
static float UnpackGravity(const std::vector<uint8_t>& m2, size_t at) {
    float x = static_cast<int8_t>(m2[at]) / 128.0f;
    float y = static_cast<int8_t>(m2[at + 1]) / 128.0f;
    float z = std::sqrt(std::max(0.0f, 1.0f - x * x - y * y));
    float magnitude = Get<int16_t>(m2, at + 2) * GRAVITY_UNIT;

    if (magnitude < 0) {
        z = -z;
        magnitude = -magnitude;
    }

    // 0 - pull, not -pull: no gravity stays +0.0, as the downporter writes it.
    return 0.0f - z * magnitude;
}

static bool UnpackGravityKeys(std::vector<uint8_t>& m2, const Span& keys, size_t valuesPerKey, std::string& error) {
    size_t values = size_t(keys.count) * valuesPerKey;
    if (uint64_t(keys.offset) + values * 4 > m2.size()) {
        return Fail(error, "particle gravity keys run past the end of the file");
    }

    for (size_t v = 0; v < values; v++) {
        Put<float>(m2, keys.At(v, 4), UnpackGravity(m2, keys.At(v, 4)));
    }

    return true;
}

bool DecodeParticleGravity(std::vector<uint8_t>& m2, const std::vector<uint32_t>& compressed, std::string& error) {
    Span particles;
    if (!ReadSpan(m2, M2At::PARTICLES, PARTICLE_SIZE, "particle emitters", particles, error)) {
        return false;
    }

    // Sequences and emitters may share one key array; unpacking it twice would read floats as packed keys.
    std::set<uint32_t> unpacked;

    for (uint32_t index : compressed) {
        size_t track = particles.At(index, PARTICLE_SIZE) + ParticleAt::GRAVITY;
        size_t valuesPerKey = Get<uint16_t>(m2, track + TrackAt::INTERPOLATION) >= INTERPOLATION_HERMITE ? 3 : 1;
        Span entries;
        if (!ReadSpan(m2, track + TrackAt::KEYS, 8, "particle gravity keys", entries, error)) {
            return false;
        }

        for (uint32_t s = 0; s < entries.count; s++) {
            Span keys { Get<uint32_t>(m2, entries.At(s, 8)), Get<uint32_t>(m2, entries.At(s, 8) + 4) };
            if (keys.count && unpacked.insert(keys.offset).second && !UnpackGravityKeys(m2, keys, valuesPerKey, error)) {
                return false;
            }
        }
    }

    return true;
}

}
