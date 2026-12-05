// SPDX-License-Identifier: GPL-3.0-or-later
// Particles of several textures, drawn with their textures combined as retail combines them, ported from
// wxl-modern-m2 render/MultiTexture.cpp (dev d63e6d52). The converter carries each retail emitter's second and third
// textures after the model's emitter records (Engine/Source/Services/ParticleLayers.h); CM2SceneRender::DrawParticle
// draws an emitter that has them with this effect, and CM2SceneRender::DrawRibbon a ribbon of three textures in one pass. The programs (Programs/ParticleLayers*.hlsl) are compiled into the
// client and found by the shader loader as Shaders\Vertex\vs_3_0\M2ParticleLayers.bls and
// Shaders\Pixel\ps_3_0\M2ParticleLayers.bls (Engine/Source/Gx/GxBuiltInShaders.h). The CVar modelParticleLayers
// turns it off: each emitter then draws its first texture, as before.

#ifndef ENGINE_SOURCE_MODEL2_M2PARTICLELAYERS_H
#define ENGINE_SOURCE_MODEL2_M2PARTICLELAYERS_H

#include <cstdint>
#include "Engine/Source/Services/ParticleLayers.h"

class CGxTex;
class CM2Model;
class CParticleEmitter2;
class CShaderEffect;
class CTexture;

namespace M2ParticleLayers {

// The pixel constant of the combine row (x the colour's factor, y the alpha's, z 1 when the third texture colours too)
// and the vertex constant of the particles' normal.
constexpr uint32_t COMBINE_REGISTER = 16;
constexpr uint32_t PARTICLE_NORMAL_REGISTER = 241;

// What the model's emitter draws as its second and third textures; false when it is off, the emitter is not one of the
// model's own, draws models, or carries no layers, or a layer's texture is not the model's.
bool Find(const CM2Model* model, const CParticleEmitter2* emitter, ParticleLayers::Layers& layers,
    CTexture* (&textures)[ParticleLayers::LAYERS]);

// The model's ribbon's second and third textures; false when it is off or the ribbon carries none (fewer than three,
// or a texture not the model's).
bool FindRibbon(const CM2Model* model, uint32_t index, CTexture* (&textures)[ParticleLayers::LAYERS]);

// The particles' and the ribbons' effects, made at their first need; null when the client carries no programs (no fxc
// at build), shaders are off, or the device does not load vs_3_0 and ps_3_0 programs (each logged once).
CShaderEffect* Effect();
CShaderEffect* RibbonEffect();

void SetOn(bool on);

}

#endif
