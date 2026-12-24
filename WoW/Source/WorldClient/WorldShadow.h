#ifndef WOW_SOURCE_WORLDCLIENT_WORLDSHADOW_H
#define WOW_SOURCE_WORLDCLIENT_WORLDSHADOW_H

#include <cstdint>

class CGxTex;

struct WorldShadowRings { uint32_t count; CGxTex* tex[4]; float rows[4][3][4]; };
bool WorldShadowGetRings(WorldShadowRings& rings); // rows and meaning exactly as wxl_gx_vk_fog::ring_rows; false: no maps this frame

#endif
