// SPDX-License-Identifier: GPL-3.0-or-later
// The physics solver shared by every model with a rig (items, cloaks, creatures): a file's bodies and joints
// (format/phys/Rig.hpp) made rigid bodies, stepped by extended position-based dynamics (XPBD: positional and angular
// corrections between two bodies weighted by their generalised inverse masses, velocities taken from the positions).
// Device-free and client-free: poses in, poses out.
//
// Retail's solver is not read: what it decides is not confirmed, so the choices made here are named as such (the
// step, the gravity, the damping, which body moves, the joints' axes and springs). What the files give is used as
// read: the bodies' bones and places, their shapes (mass and centre), the joints' anchors and frames, their twist,
// cone and hinge limits (degrees), their springs' frequencies and damping ratios.
//
// Collisions: the bodies' shapes as the files give them, a kinematic body's too. 886 of the 2 310 rigs of the 12.1.7
// item references put shapes on bodies that follow their bones, where they can only be met, never moved: the
// wearer's back and horse body (cape_special_centaurmartial_b_01: a capsule 1.7 long up the back, one along the
// horse; its chain of balls hangs 0.013 yd off the first at rest), a ball of radius 0.27 above a kobold onesie's tail
// (cape_armor_koboldonesie_c_01), a belt's belly. Retail's contact rules are not confirmed: the choices made here are no
// friction nor bounce, joined bodies never colliding (the usual rule for joints), and every shape colliding with every
// other (SHP2 0x14 and 0x1C, where a filter could be, are 0 in 9 788 and 9 795 of the 9 795 shapes).

#pragma once

#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"

#include <cstdint>
#include <vector>

namespace ModernM2::physics
{
    struct V3
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };

    /// A rotation (unit quaternion), acting on column vectors: v' = q v q*.
    struct Q
    {
        float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    };

    /// A body's place in the simulation's space: the rig's body origin (its `position` in the file, the bone's pivot)
    /// carried to `origin`, the model's axes turned by `rotation`, its sizes times `scale` (the model's).
    struct Pose
    {
        V3 origin;
        Q rotation;
        float scale = 1.0f;
    };

    /// What the solver is told. Retail's values are not read: every value is a choice, and all are settings.
    struct Params
    {
        float stepHz = 240.0f;     ///< a frame is cut into steps no longer than 1 / stepHz seconds
        uint32_t iterations = 2;   ///< passes over the joints a step
        uint32_t maxSteps = 0;     ///< steps a frame at most (0: kMaxSteps)
        float gravity = 10.7f;     ///< yards per second squared, down the world's z (9.81 m/s^2 in yards)
        float damping = 0.0f;      ///< per second, added on a moving body's velocity against its joint's other body
        float bodyDamping = 1.25f; ///< scale on each body's own damping of its file (BDY4 0x20 linear, 0x24 angular); 1.25 chosen by eye
        bool twistLimits = true;   ///< shoulders' twist limits held (a test switch)
        float restSpring = 1.0f;   ///< scale on the joints' springs toward their modelled pose (shoulders: their motor's Hz)
        float maxFrame = 0.1f;     ///< a frame's time cut to this, in seconds
        bool collisions = true;    ///< the rig's shapes kept apart (Prepared::pairs) and off the obstacles (PhysicsCollisions)
        /// The air's density for the wind's push on a moving body's shapes (quadratic drag on the projected area: 0.5 x
        /// density x area x |air - shape|^2 along the relative air velocity; 1.225 kg/m^3 is the air's at sea level;
        /// retail's units are not confirmed, the value is chosen by eye: WindAirDensity).
        float airDensity = 0.0f;
        /// The share of the body's own motion through the world the air resists (`drag`: relative air = wind - drag x
        /// the shape's velocity). 0: the air moves with the body it hangs from, the look validated without wind kept (WindRunDrag).
        float runDrag = 0.0f;
    };

    /// A collision shape of a body (its file's capsule, sphere, box or convex hull), as a core and a radius: a segment
    /// (a capsule; a sphere is a segment of no length) or a box (a box, or a hull's box: its vertices' principal axes,
    /// an approximation), and the radius around it. A box is rounded by its smallest half extent (its core flattened), so
    /// that two cores seldom cross and a contact always has a direction (a box's edges are rounded, a choice).
    struct CollisionShape
    {
        uint16_t body = 0;
        bool box = false;
        V3 a, b;              ///< a segment's ends, or a box's centre (a), from the body's origin, model axes and units
        V3 axis[3];           ///< a box's axes (model axes)
        V3 half;              ///< a box core's half extents along them
        float radius = 0.0f;
        float bound = 0.0f;   ///< from the core's middle, the farthest point of the shape (a sphere around it, for a first test)
        float windFactor = 1.0f; ///< SHP2 0x18 (default 1; 1.0 in 11 814 of the 11 815 shapes of 12.1.7; read as a scale on the wind's push on the shape)
    };

    /// A capsule the rig's moving bodies are kept off, given by the caller in the simulation's space (the wearer's legs).
    struct Obstacle
    {
        V3 a, b;
        float radius = 0.0f;
    };

    enum class Kind : uint8_t
    {
        Ball,     ///< anchors held together (spherical joints; prismatic and distance stand-ins)
        Shoulder, ///< anchors together, twist about the frames' z and a cone around it, a spring toward the pose
        Weld,     ///< anchors and frames together, springs where the file gives a frequency
        Hinge,    ///< anchors together, the frames' z held together, the angle about it limited (revolute)
        Distance, ///< the anchors kept at their modelled distance
    };

    struct Body
    {
        uint16_t bone = 0;
        bool dynamic = false;
        V3 rest;               ///< the body's origin in the model's space
        V3 com;                ///< its centre of mass from that origin, model axes and units
        float invMass = 0.0f;
        float invInertia[9] = {}; ///< about the centre, model axes (row-major), model units
        float linearDamping = 0.0f;  ///< per second: BDY4 0x20 (named "drag" in the documented layout; used as a linear damping)
        float angularDamping = 0.0f; ///< per second: BDY4 0x24 (not confirmed what it is; used as an angular damping)
    };

    struct Joint
    {
        uint16_t a = 0, b = 0;
        Kind kind = Kind::Ball;
        V3 anchorA, anchorB;  ///< from each body's origin, model axes
        Q frameA, frameB;     ///< the frame's axes in each body
        float twistLo = 0.0f, twistHi = 0.0f, cone = 0.0f; ///< radians
        float cosCone = -1.0f;
        float hingeLo = 0.0f, hingeHi = 0.0f;              ///< radians
        bool limited = false;                              ///< a hinge's limits apply
        float angularHz = 0.0f, angularDamping = 0.0f;     ///< spring toward the pose (0 Hz: none, or rigid for a weld)
        float linearHz = 0.0f, linearDamping = 0.0f;       ///< 0 Hz: anchors rigid
        float length = 0.0f;                               ///< Distance: the anchors' modelled distance
    };

    struct Prepared
    {
        std::vector<Body> bodies;
        std::vector<Joint> joints;
        uint32_t dynamicBodies = 0;
        uint32_t standIns = 0; ///< prismatic joints held as welds, distance and spherical ones kept (stand-ins: what retail does is not confirmed)
        /// Every body's collision shapes (the shapes of a kinematic body too: in retail's files they are the wearer's
        /// back, belly or horse body, there for the moving pieces to rest against).
        std::vector<CollisionShape> shapes;
        /// The pairs of shapes kept apart: two bodies, one at least moving, not joined to each other (joined bodies do not
        /// collide, the usual rule for joints; not confirmed for retail), not already crossing at the rig's rest (an
        /// overlap the file's author left: kept, so that the modelled look does not move).
        std::vector<std::pair<uint16_t, uint16_t>> pairs;
        uint32_t restOverlaps = 0; ///< pairs left out for crossing at rest
        std::vector<uint16_t> movingShapes; ///< the shapes of the moving bodies (kept off the obstacles)
        /// A moving body's joint partner (the first joint whose second body it is): the air around it moves with that
        /// body's rigid motion (wind). -1: none, the world's still air.
        std::vector<int16_t> hangsFrom;
    };

    /// A moving body is made no lighter than 1 / kMassRatio of a moving body it is joined to (a choice).
    inline constexpr float kMassRatio = 2.0f;
    /// A moving body turns no more easily than a rod about its farthest anchor, times this (a choice).
    inline constexpr float kInertiaFloor = 1.0f;

    /// The rig made bodies and joints. Null when there is something to move, else why not. `weightless`: a type 1 body
    /// whose BDY4 0x24 is 0 moves too (otherwise such a body takes its transform from its bone).
    /// A shoulder's or hinge's motor pulls to the pose (at its frequency and damping ratio) in position mode (motorMode
    /// 1); `idleMotors`: in every mode (180940's and 250104's, mode 0, then pull too).
    /// `massRatio`: a moving body joined to another is made no lighter than 1 / massRatio of it (0: the files' masses).
    /// `inertiaFloor`: a moving body's inertia at least inertiaFloor * mass * r^2 / 3, r its farthest anchor (0: its shapes').
    const char* Prepare(const format::phys::Rig& rig, uint32_t boneCount, bool weightless, Prepared& out, bool idleMotors = false,
                        float massRatio = kMassRatio, float inertiaFloor = kInertiaFloor);

    /// The steps of a frame at most (a slower frame takes longer steps).
    inline constexpr uint32_t kMaxSteps = 8;

    struct BodyState
    {
        V3 x, xPrev;   ///< centre of mass
        Q q, qPrev;
        V3 v, w;       ///< linear, angular velocity
    };

    struct State
    {
        std::vector<BodyState> bodies;
        std::vector<Pose> last; ///< every body's animated pose at the last step's end
        std::vector<Obstacle> obstacles; ///< the obstacles at the last step's end
        uint32_t contacts = 0;           ///< contacts pushed apart in the last Advance (shape pairs and obstacles, every pass)
    };

    /// Every body at its animated pose (`animated`, one per body), still.
    void Reset(const Prepared& p, State& s, const Pose* animated);

    /// Advances `dt` seconds (cut to params.maxFrame): the kinematic bodies go from their last poses to `animated`
    /// over the steps, the obstacles from their last places to `obstacles` (held where they are when their number
    /// changed). Returns the steps taken.
    /// `wind`: the air's velocity in the simulation's space (yards a second; null or 0: none, params.airDensity 0: none):
    /// each moving shape pushed by it (WindForce), at each step.
    uint32_t Advance(const Prepared& p, State& s, const Pose* animated, float dt, const Params& params,
                     const Obstacle* obstacles = nullptr, uint32_t obstacleCount = 0, const V3* wind = nullptr);

    /// The wind's push on one moving shape (quadratic drag on the projected area, in 3D; retail's own rule is not confirmed): the air
    /// relative to the shape, u = factor x wind - (v_shape - (1 - runDrag) x v_carried), its projected area A (a capsule:
    /// pi r^2 + 2 r L |axis x u^|; a sphere: pi r^2; a box: its faces' shadow, rounded by r), F = 0.5 x density x A x
    /// |u|^2 along u. Returns the force (simulation units: the files' masses times yards a second squared).
    V3 WindForce(const CollisionShape& c, const Body& b, const BodyState& st, float scale, V3 wind, V3 carriedAtShape,
                 float density, float runDrag, V3* at = nullptr, float* airSpeed = nullptr);

    /// The deepest a moving body's shape goes into another shape of its pairs or into an obstacle, at the state's
    /// place (yards; 0 when none crosses). For the tests.
    float Deepest(const Prepared& p, const State& s, const Pose* animated, const Obstacle* obstacles, uint32_t obstacleCount);

    /// The pose of body `i` to draw: a moving body's simulated, another's animated.
    Pose PoseOf(const Prepared& p, const State& s, uint32_t i, const Pose* animated);

    /// v turned by q.
    V3 Rotate(const Q& q, const V3& v);
    Q Normalize(Q q);
    /// The rotation whose columns are the given axes (orthonormalised, z first; identity when they are degenerate).
    Q FromAxes(V3 x, V3 y, V3 z);
}
