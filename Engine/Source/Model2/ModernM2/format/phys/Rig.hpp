// SPDX-License-Identifier: GPL-3.0-or-later
// A model's physics as its file gives it: the bodies, their shapes and the joints between them, read
// from a .phys file or from a newer model's PFDC chunk (the same bytes, inline). Device-free and client-free: no
// client type, no allocation past the rig's own vectors.
//
// The layouts and names are the documented ones. A field the documentation leaves unnamed is read and kept under its
// offset; what it does is not confirmed wherever this extension uses it. Angles are kept as stored: the shoulder joints
// of the deployed files hold 25 and 45 in their twist and cone fields, read as degrees (taken from the values).

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace ModernM2::format::phys
{
    struct Vec3
    {
        float x = 0.0f, y = 0.0f, z = 0.0f;
    };

    /// A joint's or a box's frame, a 3x4 matrix: three axis rows then the origin, in the space of the body it hangs
    /// on, as the client's C44Matrix rows a, b, c, d without their fourth column (v' = v * M). Seen in the files: the
    /// origin of a shoulder joint's frame A is the child body's place in the parent body, its z row the child's limb
    /// (the capsule's axis), its frame B the same rows at the child body's origin.
    struct Frame
    {
        Vec3 x, y, z, origin;
    };

    /// BODY, BDY2, BDY3, BDY4 (0x1C, 0x20, 0x2C, 0x30 bytes).
    struct Body
    {
        uint16_t type = 0;        ///< 0 the rig's root (kinematic), 1 dynamic, others as read
        uint16_t bone = 0;        ///< the model bone it moves (BDY3+; BODY/BDY2: the model bone index)
        Vec3 position;            ///< in the model's space (the bone's pivot in every deployed file)
        uint16_t shapeIndex = 0;  ///< its first shape
        uint32_t shapeCount = 0;  ///< its shapes (0: a root without shape)
        // BDY3/BDY4's tail, under the documented names (meanings not confirmed). Deployed values on dynamic bodies: 1, 1, 1, 5 or 10,
        // 0.01 or 0.5, 0; on roots: 1, 1, 0, 0, 0.01 or 0.5, 0.
        float unk0 = 1.0f;        ///< 0x18 (BODY/BDY2: default 1)
        float x1c = 1.0f;         ///< 0x1C (BDY3+), default 1
        float drag = 0.0f;        ///< 0x20, named "drag" in the documented layout (default 0, maybe incorrect)
        float unk1 = 0.0f;        ///< 0x24, documented as some sort of weight; 0: the body follows its bone (not kinematic)
        float x28 = 0.9f;         ///< 0x28, default 0.9
        uint32_t x2c = 0;         ///< 0x2C (BDY4), default 0
    };

    enum class ShapeType : int16_t
    {
        Box = 0,
        Capsule = 1,
        Sphere = 2,
        Polytope = 3,
    };

    /// SHAP, SHP2 (0x14, 0x20 bytes).
    struct Shape
    {
        int16_t type = 0;          ///< ShapeType
        int16_t index = 0;         ///< into its kind's array
        uint32_t unk4 = 0;         ///< 0x04
        float friction = 0.0f;
        float restitution = 0.0f;
        float density = 0.0f;      ///< deployed: 1 100 to 1 700 (units not confirmed)
        uint32_t x14 = 0;          ///< SHP2 0x14, default 0
        float x18 = 1.0f;          ///< SHP2 0x18, default 1
        uint16_t x1c = 0, x1e = 0; ///< SHP2 0x1C, 0x1E
    };

    /// BOXS (0x3C bytes): a 3x4 matrix, then a vector read as the half extents (not confirmed).
    struct Box
    {
        Frame frame;
        Vec3 c;
    };

    /// CAPS (0x1C bytes): the segment's ends in the body's space, then the radius.
    struct Capsule
    {
        Vec3 a, b;
        float radius = 0.0f;
    };

    /// SPHS (0x10 bytes).
    struct Sphere
    {
        Vec3 centre;
        float radius = 0.0f;
    };

    /// PLYT, one convex hull: its vertices (in Rig::hullVertices from `first`), its header's six last floats kept.
    struct Polytope
    {
        uint32_t first = 0, count = 0; ///< vertices
        uint32_t planes = 0;           ///< the plane count (6 on the deployed boxes)
        uint32_t nodes = 0;            ///< the node count
        float unk38[6] = {};
    };

    enum class JointType : uint16_t
    {
        Spherical = 0,
        Shoulder = 1,
        Weld = 2,
        Revolute = 3,
        Prismatic = 4,
        Distance = 5,
    };

    /// JOIN (0x10 bytes).
    struct Joint
    {
        uint32_t bodyA = 0, bodyB = 0; ///< bodies; A the parent in every deployed file
        uint32_t unk8 = 0;
        uint16_t type = 0;             ///< JointType
        uint16_t index = 0;            ///< into its kind's array
    };

    /// WELJ, WLJ2, WLJ3 (0x68, 0x70, 0x74 bytes).
    struct Weld
    {
        Frame a, b;
        float angularFrequencyHz = 0.0f, angularDampingRatio = 0.0f;
        float linearFrequencyHz = 0.0f, linearDampingRatio = 0.0f; ///< WLJ2+, default 0
        float unk70 = 0.0f;                                         ///< WLJ3
    };

    /// SPHJ (0x1C bytes).
    struct Spherical
    {
        Vec3 anchorA, anchorB;
        float frictionTorque = 0.0f;
    };

    /// SHOJ (0x74), SHJ2 (0x7C).
    struct Shoulder
    {
        Frame a, b;
        float lowerTwistAngle = 0.0f, upperTwistAngle = 0.0f, coneAngle = 0.0f; ///< degrees (not confirmed)
        float maxMotorTorque = 0.0f;
        uint32_t motorMode = 0;
        float motorFrequencyHz = 0.0f, motorDampingRatio = 0.0f; ///< SHJ2
    };

    /// REVJ (0x70), REV2 (0x78).
    struct Revolute
    {
        Frame a, b;
        float lowerAngle = 0.0f, upperAngle = 0.0f;
        float maxMotorTorque = 0.0f;
        uint32_t motorMode = 0; ///< 1 position (frequency > 0), 2 velocity
        float motorFrequencyHz = 0.0f, motorDampingRatio = 0.0f; ///< REV2
    };

    /// PRSJ (0x78), PRS2 (0x80).
    struct Prismatic
    {
        Frame a, b;
        float lowerLimit = 0.0f, upperLimit = 0.0f;
        float x68 = 0.0f;
        float maxMotorForce = 0.0f;
        float x70 = 0.0f;
        uint32_t motorMode = 0;
        float motorFrequencyHz = 0.0f, motorDampingRatio = 0.0f; ///< PRS2
    };

    /// DSTJ (0x1C).
    struct Distance
    {
        Vec3 anchorA, anchorB;
        float distanceFactor = 0.0f; ///< a distance factor (its use is not confirmed)
    };

    /// One file's physics.
    struct Rig
    {
        uint16_t version = 0; ///< PHYS (6 in every deployed file)
        uint32_t type = 0;    ///< PHYT
        std::vector<Body> bodies;
        std::vector<Shape> shapes;
        std::vector<Box> boxes;
        std::vector<Capsule> capsules;
        std::vector<Sphere> spheres;
        std::vector<Polytope> polytopes;
        std::vector<Vec3> hullVertices;
        std::vector<Joint> joints;
        std::vector<Weld> welds;
        std::vector<Spherical> sphericals;
        std::vector<Shoulder> shoulders;
        std::vector<Revolute> revolutes;
        std::vector<Prismatic> prismatics;
        std::vector<Distance> distances;
        std::vector<float> phyv; ///< PHYV's six floats per entry (tuning values, not confirmed)
        uint32_t unknownChunks = 0; ///< chunks of a tag this reader does not know, skipped
    };

    /// Reads a .phys file or a PFDC chunk's data into `rig`. Null when read, else why not (a chunk past the end, a
    /// size not a whole number of its records, no PHYS first, a polytope past its chunk). The padding a PFDC chunk
    /// ends with (fewer than 8 bytes, or a chunk header of zeros) ends the read.
    const char* Read(std::span<const uint8_t> bytes, Rig& rig);

    /// Why the rig's indices do not hold (a body's shapes past the shapes, a shape's index past its kind, a joint's
    /// bodies or record past theirs, a body's bone at or past `boneCount`), else null.
    const char* Check(const Rig& rig, uint32_t boneCount);

    /// The record a joint points to, or null when its type or index is out of range.
    const Shoulder* ShoulderOf(const Rig& rig, const Joint& joint);
    const Weld* WeldOf(const Rig& rig, const Joint& joint);
    const Revolute* RevoluteOf(const Rig& rig, const Joint& joint);
}
