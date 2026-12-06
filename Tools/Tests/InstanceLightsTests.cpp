#include "Engine/Source/Model2/M2InstanceLights.h"
#include "Tools/Tests/Check.h"
#include <initializer_list>

// Which models one run of instanced doodads may light: those whose point lights, sun direction, interior and shadow
// flags and fog are the run's first model's.

using namespace M2InstanceLights;

namespace {

// Stand-ins for lights: only their addresses are compared.
CM2Light* const LIGHT_A = reinterpret_cast<CM2Light*>(uintptr_t { 0x1000 });
CM2Light* const LIGHT_B = reinterpret_cast<CM2Light*>(uintptr_t { 0x2000 });
CM2Light* const LIGHT_C = reinterpret_cast<CM2Light*>(uintptr_t { 0x7FFF00003000 });

Key Lit(std::initializer_list<CM2Light*> lights) {
    Key key = {};
    for (CM2Light* light : lights) {
        key.lights[key.lightCount++] = light;
    }
    key.sunDir = { 0.3f, -0.4f, 0.866f };
    key.flags = 0;
    key.fogged = true;
    return key;
}

// The run's table takes Compare == 0 as one key: the two sides must agree.
bool Apart(const Key& a, const Key& b) {
    const int32_t ab = Compare(a, b);
    const int32_t ba = Compare(b, a);
    return ab != 0 && ab == -ba;
}

bool Together(const Key& a, const Key& b) {
    return Compare(a, b) == 0 && Compare(b, a) == 0 && Hash(a) == Hash(b);
}

}

TEST(instance_lights_same_lighting_shares_a_run) {
    CHECK(Together(Lit({}), Lit({})));
    CHECK(Together(Lit({ LIGHT_A, LIGHT_C }), Lit({ LIGHT_A, LIGHT_C })));
}

TEST(instance_lights_other_point_lights_split_the_run) {
    CHECK(Apart(Lit({ LIGHT_A }), Lit({ LIGHT_B })));
    CHECK(Apart(Lit({ LIGHT_A, LIGHT_B }), Lit({ LIGHT_B, LIGHT_A })));
    CHECK(Apart(Lit({}), Lit({ LIGHT_A })));
    CHECK(Apart(Lit({ LIGHT_A }), Lit({ LIGHT_A, LIGHT_B })));
}

TEST(instance_lights_hash_tells_lights_apart) {
    CHECK(Hash(Lit({ LIGHT_A })) != Hash(Lit({ LIGHT_B })));
    CHECK(Hash(Lit({ LIGHT_A, LIGHT_B })) != Hash(Lit({ LIGHT_B, LIGHT_A })));
    CHECK(Hash(Lit({})) == 0);
}

TEST(instance_lights_other_sun_direction_splits_the_run) {
    Key other = Lit({});
    other.sunDir.z = -other.sunDir.z;
    CHECK(Apart(Lit({}), other));
}

TEST(instance_lights_interior_and_shadow_flags_split_the_run) {
    Key interior = Lit({});
    interior.flags = CM2Lighting::INTERIOR;
    Key shadowed = Lit({});
    shadowed.flags = CM2Lighting::SHADOW_MAP_ALLOWED;
    CHECK(Apart(Lit({}), interior));
    CHECK(Apart(Lit({}), shadowed));
    CHECK(Apart(interior, shadowed));
}

TEST(instance_lights_fog_on_and_off_split_the_run) {
    Key unfogged = Lit({});
    unfogged.fogged = false;
    CHECK(Apart(Lit({}), unfogged));
}

TEST(instance_lights_zone_flags_leave_the_rest_out) {
    CHECK((ZONE_FLAGS & CM2Lighting::INTERIOR) && (ZONE_FLAGS & CM2Lighting::SHADOW_MAP_ALLOWED));
    CHECK(!(ZONE_FLAGS & (CM2Lighting::ABOVE_LIQUID | CM2Lighting::BELOW_LIQUID | CM2Lighting::CAMERA_SPACE_READY)));
}

TEST(instance_lights_order_is_transitive_over_lights) {
    const Key a = Lit({ LIGHT_A });
    const Key b = Lit({ LIGHT_B });
    const Key c = Lit({ LIGHT_C });
    CHECK(Compare(a, b) < 0 && Compare(b, c) < 0 && Compare(a, c) < 0);
}
