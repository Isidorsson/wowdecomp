#include "WorldEdit.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include <cmath>
#include "Engine/Source/Base/Coordinate.h"
#include "Engine/Source/Event/CMouseEvent.h"
#include "Engine/Source/Event/EvtInput.h"
#include "Engine/Source/Frame/CSimpleTop.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Os/Time.h"
#include "Engine/Source/Services/Camera.h"
#include "WoW/Source/UIUtil/Camera.h"
#include "WoW/Source/Ui/WorldFrame.h"

namespace WorldEdit {
    bool s_enabled;
    bool s_placing;
    bool s_objectSpace;
    TOOL s_tool = TOOL_MOVE;
    Selection s_selection;

    // A press that ends within this time without the camera turning is a click.
    static const uint32_t CLICK_TIME_MS = 350;
    static const float CLICK_TURN = 0.01f;

    static bool s_pressed;
    static uint32_t s_pressTime;
    static C3Vector s_pressDirection; // of the view, so a camera turn is told from a click

    // Sets up the camera's projection as CGWorldFrame::HitTestPoint does and puts back what was there.
    class ViewScope {
        public:
        C44Matrix m_projection;
        C44Matrix m_view;

        explicit ViewScope(CGWorldFrame* frame) {
            CGxMatrixStack& stack = g_theGxDevicePtr->m_xforms[GxXform_View];
            this->m_projection = g_theGxDevicePtr->m_projection;
            this->m_view = stack.m_mtx[stack.m_level];
            frame->m_camera->SetupWorldProjection(frame->m_viewportDDC);
        }

        ~ViewScope() {
            g_theGxDevicePtr->XformSetProjection(this->m_projection);
            g_theGxDevicePtr->XformSetView(this->m_view);
        }
    };

    static bool RayAt(CGWorldFrame* frame, float x, float y, Ray& ray) {
        C3Vector end;

        if (!frame->GetLineSegment(x, y, &ray.m_start, &end)) {
            return false;
        }

        C3Vector along = end - ray.m_start;
        ray.m_length = sqrtf(along.SquaredMag());

        if (ray.m_length <= 0.0f) {
            return false;
        }

        ray.m_direction = along * (1.0f / ray.m_length);
        return true;
    }

    static void MousePosition(CGWorldFrame* frame, float& x, float& y) {
        NDCToDDC(frame->m_simpleTop->m_mousePosition.m_x, frame->m_simpleTop->m_mousePosition.m_y, &x, &y);
    }

    static bool MouseRay(CGWorldFrame* frame, Ray& ray) {
        float x;
        float y;
        MousePosition(frame, x, y);
        return RayAt(frame, x, y, ray);
    }

    // What is under the mouse, or else right beside it: a fence rail or a pole is only a few pixels wide.
    static Selection PickNearMouse(CGWorldFrame* frame) {
        static const float REACH[] = { 0.0f, 0.005f, 0.01f }; // parts of the view's height
        static const int32_t DIRECTIONS = 8;
        const CRect& rect = frame->m_viewportDDC;
        C3Vector camera = frame->m_camera->m_position;
        float x;
        float y;
        MousePosition(frame, x, y);

        for (float reach : REACH) {
            for (int32_t i = 0; i < (reach > 0.0f ? DIRECTIONS : 1); i++) {
                float angle = 6.2831853f * i / DIRECTIONS;
                float distance = reach * (rect.maxY - rect.minY);
                Ray ray;

                if (!RayAt(frame, x + cosf(angle) * distance, y + sinf(angle) * distance, ray)) {
                    continue;
                }

                Selection selection = Pick(ray, camera);

                if (selection.m_target != TARGET_NONE) {
                    return selection;
                }
            }
        }

        return Selection();
    }

    static C3Vector ViewDirection(CGWorldFrame* frame) {
        const CRect& rect = frame->m_viewportDDC;
        Ray ray;

        if (RayAt(frame, (rect.minX + rect.maxX) * 0.5f, (rect.minY + rect.maxY) * 0.5f, ray)) {
            return ray.m_direction;
        }

        return C3Vector(0.0f, 0.0f, 0.0f);
    }

    // What is placed faces the camera.
    static float PlacingYaw(CGWorldFrame* frame) {
        C3Vector direction = ViewDirection(frame);
        return atan2f(-direction.y, -direction.x);
    }

    static bool Snapping() {
        return (Input::s_metaKeyState & META_KEY_CONTROL) != 0;
    }

    void Select(const Selection& selection) {
        CancelDrag();
        s_selection = selection;
        SendSelected();
    }

    void SetEnabled(bool enabled) {
        ClearGhost();

        if (s_enabled == enabled) {
            return;
        }

        s_enabled = enabled;
        s_placing = false;
        s_pressed = false;
        CancelDrag();
        s_selection = Selection();
    }

    static void FinishDrag() {
        MapEdits::Placement before;
        MapEdits::Placement after;

        if (EndDrag(before, after)) {
            SendChanged(s_selection, before, after);
        }
    }

    bool GroundUnderMouse(C3Vector& point) {
        CGWorldFrame* frame = CGWorldFrame::s_currentWorldFrame;

        if (!frame || !frame->m_camera) {
            return false;
        }

        ViewScope scope(frame);
        Ray ray;
        return MouseRay(frame, ray) && IntersectGround(ray, nullptr, point);
    }

    void Render(CGWorldFrame* frame) {
        MapEdits::Tick();

        if (!s_enabled || !frame->m_camera) {
            return;
        }

        ViewScope scope(frame);
        Ray mouse;

        if (!MouseRay(frame, mouse)) {
            HideGhost();
            return;
        }

        C3Vector camera = frame->m_camera->m_position;

        if (IsDragging()) {
            // The button can come up over a window, which then gets the event instead of the world.
            if (Input::s_buttonState & MOUSE_BUTTON_LEFT) {
                UpdateDrag(mouse, Snapping());
            } else {
                FinishDrag();
            }
        }

        if (s_selection.m_target != TARGET_NONE) {
            DrawSelectionBox();
            DrawGizmo(mouse, camera);
        }

        C3Vector point;

        if (s_placing && IntersectGround(mouse, nullptr, point)) {
            if (!ShowGhost(point, PlacingYaw(frame))) {
                DrawPlacingMark(point);
            }
        } else {
            HideGhost();
        }
    }

    bool MouseDown(CGWorldFrame* frame, const CMouseEvent& evt) {
        if (!s_enabled || evt.m_data.m_button != MOUSE_BUTTON_LEFT || !frame->m_camera) {
            return false;
        }

        s_pressed = false;

        // The cursor is hidden while the camera turns, so this press is for running, not for what lies under it.
        if (evt.m_data.m_mode == MOUSE_MODE_RELATIVE || (Input::s_buttonState & MOUSE_BUTTON_RIGHT)) {
            return false;
        }

        ViewScope scope(frame);
        Ray mouse;

        if (!MouseRay(frame, mouse)) {
            return false;
        }

        if (!s_placing && s_selection.m_target != TARGET_NONE && s_tool != TOOL_SELECT && BeginDrag(mouse, frame->m_camera->m_position)) {
            return true;
        }

        // Anything else still turns the camera when held; MouseUp decides whether it was a click.
        s_pressed = true;
        s_pressTime = OsGetAsyncTimeMs();
        s_pressDirection = ViewDirection(frame);
        return false;
    }

    bool MouseUp(CGWorldFrame* frame, const CMouseEvent& evt) {
        if (!s_enabled || evt.m_data.m_button != MOUSE_BUTTON_LEFT || !frame->m_camera) {
            return false;
        }

        if (IsDragging()) {
            FinishDrag();
            return true;
        }

        if (!s_pressed) {
            return false;
        }

        s_pressed = false;

        if (OsGetAsyncTimeMs() - s_pressTime > CLICK_TIME_MS) {
            return false;
        }

        ViewScope scope(frame);
        C3Vector direction = ViewDirection(frame);
        C3Vector turned = direction - s_pressDirection;
        Ray mouse;

        if (turned.SquaredMag() > CLICK_TURN * CLICK_TURN || !MouseRay(frame, mouse)) {
            return false;
        }

        if (s_placing) {
            C3Vector point;

            if (IntersectGround(mouse, nullptr, point)) {
                SendPlace(point, PlacingYaw(frame));
            }
        } else {
            Select(PickNearMouse(frame));
        }

        // The press already reached the camera binding, so the release has to as well.
        return false;
    }
}

#endif
