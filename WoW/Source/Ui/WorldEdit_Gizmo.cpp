#include "WorldEdit.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include <algorithm>
#include <cmath>
#include "Engine/Source/Gxu/GxuDebugDraw.h"
#include "Engine/Source/Tempest/C4Quaternion.h"
#include "Engine/Source/Tempest/CImVector.h"

namespace WorldEdit {
    enum HANDLE : int32_t {
        HANDLE_NONE = 0,
        HANDLE_AXIS_X,
        HANDLE_AXIS_Y,
        HANDLE_AXIS_Z,
        HANDLE_PLANE_YZ,
        HANDLE_PLANE_XZ,
        HANDLE_PLANE_XY,
        HANDLE_GROUND,
        HANDLE_RING_X,
        HANDLE_RING_Y,
        HANDLE_RING_Z,
        HANDLE_SCALE,
    };

    struct Drag {
        HANDLE m_handle;
        Selection m_selection;
        MapEdits::Placement m_before;
        MapEdits::Placement m_now;
        C3Vector m_axes[3];
        C3Vector m_grab;    // where the mouse took hold
        C3Vector m_tangent; // the way a ring moves at the grab
        float m_grabParameter;
        float m_size;
        bool m_alongTangent; // turn by the way along the tangent, for a ring seen from its edge
    };

    static Drag s_drag;

    static const float PI = 3.1415927f;
    // Size of the handles as a part of the distance to the camera, so they look the same size everywhere.
    static const float SIZE_PER_DISTANCE = 0.15f;
    static const float MIN_SIZE = 0.4f;
    // Lengths below are parts of the handle size.
    static const float GRAB_RADIUS = 0.09f;
    static const float CENTER_RADIUS = 0.11f;
    static const float PLANE_NEAR = 0.3f;
    static const float PLANE_FAR = 0.55f;
    static const float SCALE_LENGTH = 1.0f;
    static const int32_t RING_SEGMENTS = 48;
    static const float SNAP_DISTANCE = 1.0f;
    static const float SNAP_ANGLE = PI / 12.0f;
    static const float SNAP_SCALE = 0.1f;
    // Below this the mouse ray runs too flat along a ring's plane to read an angle from it.
    static const float MIN_RING_SLOPE = 0.2f;
    static const float MAX_DRAG_DISTANCE = 2000.0f;
    // How far one drag can move an object, in distances to the camera: near the horizon a pixel is hundreds of yards.
    static const float MAX_DRAG_LENGTHS = 5.0f;
    // Sine of the angle to a line below which the mouse ray runs too flat along it to read a place from it.
    static const float MIN_LINE_SLOPE = 0.1f;

    static float Dot(const C3Vector& a, const C3Vector& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    static float Length(const C3Vector& v) {
        return sqrtf(Dot(v, v));
    }

    static C3Vector Unit(const C3Vector& v) {
        float length = Length(v);
        return length > 0.0f ? v * (1.0f / length) : C3Vector(0.0f, 0.0f, 1.0f);
    }

    static float SizeAt(const C3Vector& origin, const C3Vector& camera) {
        return std::max(Length(origin - camera) * SIZE_PER_DISTANCE, MIN_SIZE);
    }

    // Along the line from point, the place nearest the ray. False when they run parallel.
    static bool NearestOnLine(const Ray& ray, const C3Vector& point, const C3Vector& direction, float& parameter) {
        C3Vector between = point - ray.m_start;
        float slope = Dot(direction, ray.m_direction);
        float divisor = 1.0f - slope * slope;

        if (divisor < 0.001f) {
            return false;
        }

        parameter = (slope * Dot(ray.m_direction, between) - Dot(direction, between)) / divisor;
        return true;
    }

    // NearestOnLine for a drag, which also needs the place to be in front of the camera.
    static bool FollowLine(const Ray& ray, const C3Vector& point, const C3Vector& direction, float& parameter) {
        if (Length(C3Vector::Cross(direction, ray.m_direction)) < MIN_LINE_SLOPE || !NearestOnLine(ray, point, direction, parameter)) {
            return false;
        }

        return Dot(point + direction * parameter - ray.m_start, ray.m_direction) > 0.0f;
    }

    static float DistanceToRay(const Ray& ray, const C3Vector& point) {
        C3Vector between = point - ray.m_start;
        float along = std::max(Dot(between, ray.m_direction), 0.0f);
        return Length(between - ray.m_direction * along);
    }

    static float SegmentToRay(const Ray& ray, const C3Vector& start, const C3Vector& end) {
        C3Vector direction = end - start;
        float length = Length(direction);
        float parameter = 0.0f;

        if (length > 0.0f) {
            direction = direction * (1.0f / length);
            NearestOnLine(ray, start, direction, parameter);
            parameter = std::min(std::max(parameter, 0.0f), length);
        }

        return DistanceToRay(ray, start + direction * parameter);
    }

    static bool HitPlane(const Ray& ray, const C3Vector& origin, const C3Vector& normal, C3Vector& point) {
        float slope = Dot(ray.m_direction, normal);

        if (fabsf(slope) < 0.001f) {
            return false;
        }

        float distance = Dot(origin - ray.m_start, normal) / slope;

        if (distance < 0.0f || distance > MAX_DRAG_DISTANCE) {
            return false;
        }

        point = ray.m_start + ray.m_direction * distance;
        return true;
    }

    static void GetAxes(const MapEdits::Placement& placement, C3Vector (&axes)[3]) {
        axes[0] = C3Vector(1.0f, 0.0f, 0.0f);
        axes[1] = C3Vector(0.0f, 1.0f, 0.0f);
        axes[2] = C3Vector(0.0f, 0.0f, 1.0f);

        if (s_objectSpace) {
            MapEdits::Placement unscaled = placement;
            unscaled.m_scale = 1.0f;
            C44Matrix matrix = MapEdits::BuildMatrix(unscaled);
            axes[0] = C3Vector(matrix.a0, matrix.a1, matrix.a2);
            axes[1] = C3Vector(matrix.b0, matrix.b1, matrix.b2);
            axes[2] = C3Vector(matrix.c0, matrix.c1, matrix.c2);
        }
    }

    // Only map props have a scale of their own to keep; the server stores none for a spawn.
    static bool CanScale() {
        return s_selection.m_target == TARGET_DOODAD;
    }

    static C3Vector RingPoint(const C3Vector& origin, const C3Vector& u, const C3Vector& v, float radius, int32_t segment) {
        float angle = 2.0f * PI * segment / RING_SEGMENTS;
        return origin + u * (cosf(angle) * radius) + v * (sinf(angle) * radius);
    }

    static HANDLE FindHandle(const Ray& mouse, const MapEdits::Placement& placement, const C3Vector (&axes)[3], float size) {
        const C3Vector& origin = placement.m_position;
        HANDLE best = HANDLE_NONE;
        float bestDistance = GRAB_RADIUS * size;

        if (s_tool == TOOL_MOVE) {
            if (DistanceToRay(mouse, origin) < CENTER_RADIUS * size) {
                return HANDLE_GROUND;
            }

            for (int32_t i = 0; i < 3; i++) {
                float distance = SegmentToRay(mouse, origin + axes[i] * (CENTER_RADIUS * size), origin + axes[i] * size);

                if (distance < bestDistance) {
                    bestDistance = distance;
                    best = static_cast<HANDLE>(HANDLE_AXIS_X + i);
                }
            }

            for (int32_t i = 0; best == HANDLE_NONE && i < 3; i++) {
                C3Vector point;

                if (HitPlane(mouse, origin, axes[i], point)) {
                    float u = Dot(point - origin, axes[(i + 1) % 3]) / size;
                    float v = Dot(point - origin, axes[(i + 2) % 3]) / size;

                    if (u > PLANE_NEAR && u < PLANE_FAR && v > PLANE_NEAR && v < PLANE_FAR) {
                        best = static_cast<HANDLE>(HANDLE_PLANE_YZ + i);
                    }
                }
            }
        } else if (s_tool == TOOL_ROTATE) {
            for (int32_t i = TurnsFreely(s_selection) ? 0 : 2; i < 3; i++) {
                for (int32_t segment = 0; segment < RING_SEGMENTS; segment++) {
                    C3Vector start = RingPoint(origin, axes[(i + 1) % 3], axes[(i + 2) % 3], size, segment);
                    C3Vector end = RingPoint(origin, axes[(i + 1) % 3], axes[(i + 2) % 3], size, segment + 1);
                    float distance = SegmentToRay(mouse, start, end);

                    if (distance < bestDistance) {
                        bestDistance = distance;
                        best = static_cast<HANDLE>(HANDLE_RING_X + i);
                    }
                }
            }
        } else if (s_tool == TOOL_SCALE && CanScale()) {
            C3Vector top(origin.x, origin.y, origin.z + SCALE_LENGTH * size);

            if (SegmentToRay(mouse, origin, top) < bestDistance) {
                best = HANDLE_SCALE;
            }
        }

        return best;
    }

    static CImVector HandleColor(HANDLE handle, HANDLE active, int32_t axis, uint8_t alpha) {
        if (handle == active) {
            return CImVector(0x40, 0xFF, 0xFF, 0xFF);
        }

        switch (axis) {
            case 0:
                return CImVector(0x30, 0x30, 0xF0, alpha);
            case 1:
                return CImVector(0x30, 0xD0, 0x30, alpha);
            case 2:
                return CImVector(0xFF, 0x80, 0x30, alpha);
            default:
                return CImVector(0xFF, 0xFF, 0xFF, alpha);
        }
    }

    static C44Matrix ShapeAlong(const C3Vector& position, const C3Vector& up, const C3Vector& scale) {
        C3Vector side = fabsf(up.z) < 0.9f ? C3Vector(0.0f, 0.0f, 1.0f) : C3Vector(1.0f, 0.0f, 0.0f);
        C3Vector x = Unit(C3Vector::Cross(side, up));
        C3Vector y = C3Vector::Cross(up, x);
        return C44Matrix(x * scale.x, y * scale.y, up * scale.z, position);
    }

    // A flat strip turned to the camera, both sides, since the device draws lines one pixel wide.
    static void ThickLine(const C3Vector& start, const C3Vector& end, const C3Vector& camera, float width, const CImVector& color) {
        C3Vector side = Unit(C3Vector::Cross(end - start, start - camera)) * width;
        GxuDebugDrawTriangle(start - side, start + side, end + side, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
        GxuDebugDrawTriangle(start - side, end + side, end - side, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
        GxuDebugDrawTriangle(start - side, end + side, start + side, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
        GxuDebugDrawTriangle(start - side, end - side, end + side, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
    }

    void DrawGizmo(const Ray& mouse, const C3Vector& camera) {
        MapEdits::Placement placement;

        if (s_tool == TOOL_SELECT || !GetPlacement(s_selection, placement)) {
            return;
        }

        C3Vector axes[3];
        GetAxes(IsDragging() ? s_drag.m_before : placement, axes);
        const C3Vector& origin = placement.m_position;
        float size = SizeAt(origin, camera);
        HANDLE active = IsDragging() ? s_drag.m_handle : FindHandle(mouse, placement, axes, size);
        float width = 0.012f * size;

        if (s_tool == TOOL_MOVE) {
            for (int32_t i = 0; i < 3; i++) {
                C3Vector u = axes[(i + 1) % 3];
                C3Vector v = axes[(i + 2) % 3];
                CImVector color = HandleColor(static_cast<HANDLE>(HANDLE_PLANE_YZ + i), active, i, 0x70);
                C3Vector a = origin + u * (PLANE_NEAR * size) + v * (PLANE_NEAR * size);
                C3Vector b = origin + u * (PLANE_FAR * size) + v * (PLANE_NEAR * size);
                C3Vector c = origin + u * (PLANE_FAR * size) + v * (PLANE_FAR * size);
                C3Vector d = origin + u * (PLANE_NEAR * size) + v * (PLANE_FAR * size);
                GxuDebugDrawTriangle(a, b, c, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
                GxuDebugDrawTriangle(a, c, d, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
                GxuDebugDrawTriangle(a, c, b, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
                GxuDebugDrawTriangle(a, d, c, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
            }

            for (int32_t i = 0; i < 3; i++) {
                CImVector color = HandleColor(static_cast<HANDLE>(HANDLE_AXIS_X + i), active, i, 0xFF);
                ThickLine(origin, origin + axes[i] * (0.88f * size), camera, width, color);
                GxuDebugDrawShape(GXUDEBUGSHAPE_CONE, ShapeAlong(origin + axes[i] * (0.92f * size), axes[i], C3Vector(0.05f, 0.05f, 0.18f) * size), color, GXUDEBUGSTYLE_SOLID_NODEPTH);
            }

            C44Matrix center;
            center.Translate(origin);
            center.Scale(0.075f * size);
            GxuDebugDrawShape(GXUDEBUGSHAPE_SPHERE, center, HandleColor(HANDLE_GROUND, active, 3, 0xE0), GXUDEBUGSTYLE_SOLID_NODEPTH);
        } else if (s_tool == TOOL_ROTATE) {
            for (int32_t i = TurnsFreely(s_selection) ? 0 : 2; i < 3; i++) {
                CImVector color = HandleColor(static_cast<HANDLE>(HANDLE_RING_X + i), active, i, 0xFF);

                for (int32_t segment = 0; segment < RING_SEGMENTS; segment++) {
                    C3Vector start = RingPoint(origin, axes[(i + 1) % 3], axes[(i + 2) % 3], size, segment);
                    C3Vector end = RingPoint(origin, axes[(i + 1) % 3], axes[(i + 2) % 3], size, segment + 1);
                    ThickLine(start, end, camera, width, color);
                }
            }
        } else if (s_tool == TOOL_SCALE && CanScale()) {
            C3Vector top(origin.x, origin.y, origin.z + SCALE_LENGTH * size);
            CImVector color = HandleColor(HANDLE_SCALE, active, 3, 0xFF);
            ThickLine(origin, top, camera, width, color);
            C44Matrix box;
            box.Translate(top);
            box.Scale(0.12f * size);
            GxuDebugDrawShape(GXUDEBUGSHAPE_BOX, box, color, GXUDEBUGSTYLE_SOLID_NODEPTH);
        }
    }

    void DrawSelectionBox() {
        CAaBox box;
        C44Matrix matrix;

        if (GetBox(s_selection, box, matrix)) {
            GxuDebugDrawBoxLines(box.b, box.t, matrix, CImVector(0x20, 0xD0, 0xFF, 0xFF), GXUDEBUGSTYLE_SOLID);
        }
    }

    void DrawPlacingMark(const C3Vector& point) {
        static const float RADIUS = 1.5f;
        CImVector color(0x40, 0xFF, 0x40, 0xFF);
        C3Vector origin(point.x, point.y, point.z + 0.1f);
        C3Vector x(1.0f, 0.0f, 0.0f);
        C3Vector y(0.0f, 1.0f, 0.0f);

        for (int32_t segment = 0; segment < RING_SEGMENTS; segment++) {
            GxuDebugDrawLine(RingPoint(origin, x, y, RADIUS, segment), RingPoint(origin, x, y, RADIUS, segment + 1), color, GXUDEBUGSTYLE_SOLID_NODEPTH);
        }

        GxuDebugDrawLine(point, C3Vector(point.x, point.y, point.z + 3.0f), color, GXUDEBUGSTYLE_SOLID_NODEPTH);
    }

    bool IsDragging() {
        return s_drag.m_handle != HANDLE_NONE;
    }

    bool BeginDrag(const Ray& mouse, const C3Vector& camera) {
        MapEdits::Placement placement;

        if (IsDragging() || !GetPlacement(s_selection, placement)) {
            return false;
        }

        Drag drag = {};
        GetAxes(placement, drag.m_axes);
        drag.m_size = SizeAt(placement.m_position, camera);
        drag.m_handle = FindHandle(mouse, placement, drag.m_axes, drag.m_size);
        drag.m_selection = s_selection;
        drag.m_before = placement;
        drag.m_now = placement;
        const C3Vector& origin = placement.m_position;
        bool held = false;

        switch (drag.m_handle) {
            case HANDLE_NONE:
                return false;
            case HANDLE_AXIS_X:
            case HANDLE_AXIS_Y:
            case HANDLE_AXIS_Z:
                held = NearestOnLine(mouse, origin, drag.m_axes[drag.m_handle - HANDLE_AXIS_X], drag.m_grabParameter);
                break;
            case HANDLE_PLANE_YZ:
            case HANDLE_PLANE_XZ:
            case HANDLE_PLANE_XY:
                held = HitPlane(mouse, origin, drag.m_axes[drag.m_handle - HANDLE_PLANE_YZ], drag.m_grab);
                break;
            case HANDLE_GROUND:
                held = true;
                break;
            case HANDLE_RING_X:
            case HANDLE_RING_Y:
            case HANDLE_RING_Z: {
                int32_t axis = drag.m_handle - HANDLE_RING_X;
                float best = drag.m_size;

                for (int32_t segment = 0; segment < RING_SEGMENTS; segment++) {
                    C3Vector point = RingPoint(origin, drag.m_axes[(axis + 1) % 3], drag.m_axes[(axis + 2) % 3], drag.m_size, segment);
                    float distance = DistanceToRay(mouse, point);

                    if (distance < best) {
                        best = distance;
                        drag.m_grab = point;
                    }
                }

                drag.m_tangent = C3Vector::Cross(drag.m_axes[axis], Unit(drag.m_grab - origin));

                drag.m_alongTangent = fabsf(Dot(mouse.m_direction, drag.m_axes[axis])) < MIN_RING_SLOPE;

                if (drag.m_alongTangent) {
                    held = NearestOnLine(mouse, drag.m_grab, drag.m_tangent, drag.m_grabParameter);
                } else {
                    held = HitPlane(mouse, origin, drag.m_axes[axis], drag.m_grab);
                }

                break;
            }
            case HANDLE_SCALE:
                held = NearestOnLine(mouse, origin, C3Vector(0.0f, 0.0f, 1.0f), drag.m_grabParameter);
                break;
        }

        if (held) {
            s_drag = drag;
        }

        return held;
    }

    static float Snapped(float value, float step, bool snap) {
        return snap ? roundf(value / step) * step : value;
    }

    static void Turn(const Ray& mouse, bool snap) {
        const C3Vector& axis = s_drag.m_axes[s_drag.m_handle - HANDLE_RING_X];
        const C3Vector& origin = s_drag.m_before.m_position;
        float angle;

        if (!s_drag.m_alongTangent) {
            C3Vector point;

            if (!HitPlane(mouse, origin, axis, point)) {
                return;
            }

            C3Vector from = Unit(s_drag.m_grab - origin);
            C3Vector to = Unit(point - origin);
            angle = atan2f(Dot(C3Vector::Cross(from, to), axis), Dot(from, to));
        } else {
            float parameter;

            if (!NearestOnLine(mouse, s_drag.m_grab, s_drag.m_tangent, parameter)) {
                return;
            }

            angle = (parameter - s_drag.m_grabParameter) / s_drag.m_size;
        }

        C4Quaternion turn;
        turn.FromAngleAxis(Snapped(angle, SNAP_ANGLE, snap), axis);
        MapEdits::Placement unscaled = s_drag.m_before;
        unscaled.m_scale = 1.0f;
        unscaled.m_position = C3Vector(0.0f, 0.0f, 0.0f);
        MapEdits::SetAngles(s_drag.m_now, MapEdits::BuildMatrix(unscaled) * C44Matrix(turn));
    }

    void UpdateDrag(const Ray& mouse, bool snap) {
        if (!IsDragging()) {
            return;
        }

        const MapEdits::Placement& before = s_drag.m_before;
        MapEdits::Placement& now = s_drag.m_now;
        const MapEdits::Placement last = now;
        const float limit = MAX_DRAG_LENGTHS * s_drag.m_size / SIZE_PER_DISTANCE;
        float parameter;
        C3Vector point;

        switch (s_drag.m_handle) {
            case HANDLE_AXIS_X:
            case HANDLE_AXIS_Y:
            case HANDLE_AXIS_Z: {
                const C3Vector& axis = s_drag.m_axes[s_drag.m_handle - HANDLE_AXIS_X];

                if (FollowLine(mouse, before.m_position, axis, parameter)) {
                    float distance = std::min(std::max(parameter - s_drag.m_grabParameter, -limit), limit);
                    now.m_position = before.m_position + axis * Snapped(distance, SNAP_DISTANCE, snap);
                }

                break;
            }
            case HANDLE_PLANE_YZ:
            case HANDLE_PLANE_XZ:
            case HANDLE_PLANE_XY: {
                int32_t normal = s_drag.m_handle - HANDLE_PLANE_YZ;

                if (HitPlane(mouse, before.m_position, s_drag.m_axes[normal], point) && Length(point - s_drag.m_grab) <= limit) {
                    const C3Vector& u = s_drag.m_axes[(normal + 1) % 3];
                    const C3Vector& v = s_drag.m_axes[(normal + 2) % 3];
                    C3Vector moved = point - s_drag.m_grab;
                    now.m_position = before.m_position + u * Snapped(Dot(moved, u), SNAP_DISTANCE, snap) + v * Snapped(Dot(moved, v), SNAP_DISTANCE, snap);
                }

                break;
            }
            case HANDLE_GROUND:
                if (IntersectGround(mouse, &s_drag.m_selection, point)) {
                    now.m_position = point;
                }

                break;
            case HANDLE_RING_X:
            case HANDLE_RING_Y:
            case HANDLE_RING_Z:
                Turn(mouse, snap);
                break;
            case HANDLE_SCALE:
                if (FollowLine(mouse, before.m_position, C3Vector(0.0f, 0.0f, 1.0f), parameter)) {
                    float scale = before.m_scale * powf(2.0f, (parameter - s_drag.m_grabParameter) / s_drag.m_size);
                    now.m_scale = std::min(std::max(Snapped(scale, SNAP_SCALE, snap), 0.05f), 50.0f);
                }

                break;
            default:
                break;
        }

        if (!SetPlacement(s_drag.m_selection, now)) {
            MapEdits::Placement shown;

            // It cannot be there and stayed where it was, or it is gone.
            if (GetPlacement(s_drag.m_selection, shown)) {
                now = last;
            } else {
                s_drag.m_handle = HANDLE_NONE;
            }
        }
    }

    bool EndDrag(MapEdits::Placement& before, MapEdits::Placement& after) {
        if (!IsDragging()) {
            return false;
        }

        s_drag.m_handle = HANDLE_NONE;
        before = s_drag.m_before;
        after = s_drag.m_now;
        return Length(after.m_position - before.m_position) > 0.001f || fabsf(after.m_yaw - before.m_yaw) > 0.001f || fabsf(after.m_pitch - before.m_pitch) > 0.001f || fabsf(after.m_roll - before.m_roll) > 0.001f || fabsf(after.m_scale - before.m_scale) > 0.001f;
    }

    void CancelDrag() {
        if (IsDragging()) {
            s_drag.m_handle = HANDLE_NONE;
            SetPlacement(s_drag.m_selection, s_drag.m_before);
        }
    }
}

#endif
