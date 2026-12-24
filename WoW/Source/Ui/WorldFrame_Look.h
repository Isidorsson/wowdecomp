#ifndef WOW_SOURCE_UI_WORLDFRAME_LOOK_H
#define WOW_SOURCE_UI_WORLDFRAME_LOOK_H

class C3Vector;

// Not in the original: a look drawn over the whole 3D world (an inked map, a tapestry, ...), by the Vulkan renderer
// (wxl_gx_vk_backend::world_look; WarcraftXL's render/Looks.cpp has the list). The interface, names and chat bubbles are
// drawn after it. The PlayStation look (WorldFrame_Psx.h) goes on top where both are on.
//
//   worldLook          0 none, or the look's number: 1 map, 2 spirit, 3 moebius, 4 onebit, 5 oil, 6 runes, 7 tapestry,
//                      8 paper, 9 leylines, 10 winter, 11 pixel
//   worldLookStrength  0 to 1   how much of it shows
//   worldLookDetail    0 to 1   how fine or dense its marks are
//   worldLookColor     0 to 1   how much of the world's own colour stays
//   worldLookGhost     0 or 1   the spirit look while the player is dead, whatever worldLook says
//
// Beside the looks, and with any of them: retro textures (wxl_gx_vk_backend::world_retro). Each texture of the world is
// made again small, on a palette of its own; models and light stay as they are.
//
//   retroTextures      0 or 1
//   retroTextureSize   4 to 8   texels along a texture's longer side, as a power of two: 16 to 256
//   retroColors        2 to 256 colours in each texture's palette
//   retroDither        0 to 1   how much neighbouring texels mix two colours

// Letters in the manner of the look, for all text: the interface's and the names of units (Engine/Source/Gxu/GlyphStyle.h).
// Hard square pixels with the PlayStation look, retro textures and the looks onebit and pixel; the others have their own.
//
//   shaderText         0 or 1
//   shaderTextSize     1 to 3   how large the pixels of pixel letters are

// Registers the CVars (from ClientRegisterConsoleCommands). They are read each frame: a change shows at once.
void WorldLookRegisterCVars();

// Around the 3D world in CGWorldFrame::OnWorldRender: WorldLookBegin before its first draw picks this frame's look,
// WorldLookEnd after its last draws it, with the world's view, projection and viewport still set. WorldLookCancel
// instead of the end where the world is left early.
void WorldLookBegin();
// Before the models' see-through parts, particles and ground marks: spells and fires, which a look keeps in sight.
void WorldLookMark();
void WorldLookEnd(const C3Vector& camera);
void WorldLookCancel();
// The world frame goes: text is smooth outside the world.
void WorldLookLeave();
// Whether the world being drawn now gets a look: between WorldLookBegin and its end.
bool WorldLookIsOpen();

#endif
