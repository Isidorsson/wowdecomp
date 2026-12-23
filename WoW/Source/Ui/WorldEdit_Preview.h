#ifndef WOW_SOURCE_UI_WORLDEDIT_PREVIEW_H
#define WOW_SOURCE_UI_WORLDEDIT_PREVIEW_H

// Not in the original; built with WOWDECOMP_WORLD_EDIT. The frame type "WorldEditPreview": a picture of a map model, a
// building, a game object or an NPC that fits the model to the frame and turns it by itself.
// Lua API: WorldEdit_Preview.cpp.

#if defined(WOWDECOMP_WORLD_EDIT)

namespace WorldEdit {
    // The Lua functions.
    void RegisterPreview();
    // The frame type for CreateFrame.
    void RegisterPreviewFrame();
}

#endif

#endif
