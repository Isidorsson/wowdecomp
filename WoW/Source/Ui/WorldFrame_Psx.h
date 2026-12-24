#ifndef WOW_SOURCE_UI_WORLDFRAME_PSX_H
#define WOW_SOURCE_UI_WORLDFRAME_PSX_H

// Not in the original: the PlayStation look of the world (low resolution, few colours with an ordered dither,
// wobbling vertices, warping textures). The Vulkan renderer draws it (wxl_gx_vk_backend::psx_begin and psx_end); the
// D3D9 devices have none. The interface, names and chat bubbles are drawn after it and stay sharp.
//
//   psxShader      0 or 1       the look
//   psxResolution  120 to 1080  lines, shown as the nearest whole pixel blocks
//   psxColorBits   3 to 8       bits a colour channel keeps
//   psxDither      0 or 1
//   psxWobble      0 to 1       how far vertices snap
//   psxWarp        0 to 1       how far textures lose their perspective

// Registers the CVars (from ClientRegisterConsoleCommands). They are read each frame: a change shows at once.
void PsxRegisterCVars();

// Around the 3D world in CGWorldFrame::OnWorldRender: PsxWorldBegin before its first draw, PsxWorldEnd after its last,
// with the world's viewport still set. PsxWorldCancel instead of the end where the world is left early.
void PsxWorldBegin();
void PsxWorldEnd();
void PsxWorldCancel();
// Whether the player has the look on.
bool PsxIsOn();
// Whether the world is being drawn in the look now: between PsxWorldBegin and its end.
bool PsxWorldIsOpen();

#endif
