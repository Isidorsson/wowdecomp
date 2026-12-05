// SPDX-License-Identifier: GPL-3.0-or-later
// The physics reader (format/phys/Rig.hpp): the documented chunks, each read to its records by its tag and the
// file's version, older records filled with the documented defaults.

#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"

#include <cstring>

namespace ModernM2::format::phys
{
    namespace
    {
        /// A tag as written in the documentation ("BDY4"), from the four bytes the file stores reversed ("4YDB").
        constexpr uint32_t Tag(const char (&t)[5])
        {
            return uint32_t(uint8_t(t[0])) << 24 | uint32_t(uint8_t(t[1])) << 16 | uint32_t(uint8_t(t[2])) << 8 | uint8_t(t[3]);
        }

        uint32_t StoredTag(const uint8_t* p)
        {
            return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0];
        }

        template <class T>
        T At(const uint8_t* p, size_t offset)
        {
            T v;
            std::memcpy(&v, p + offset, sizeof v);
            return v;
        }

        Vec3 V3(const uint8_t* p, size_t offset)
        {
            return {At<float>(p, offset), At<float>(p, offset + 4), At<float>(p, offset + 8)};
        }

        Frame F(const uint8_t* p, size_t offset)
        {
            return {V3(p, offset), V3(p, offset + 12), V3(p, offset + 24), V3(p, offset + 36)};
        }

        /// The chunk's records of `size` bytes each, or false when it is not a whole number of them.
        template <class T, class Fn>
        bool Records(std::span<const uint8_t> data, size_t size, std::vector<T>& out, Fn read)
        {
            if (!size || data.size() % size)
                return false;
            const size_t n = data.size() / size;
            out.clear();
            out.reserve(n);
            for (size_t i = 0; i < n; ++i)
            {
                T t{};
                read(data.data() + i * size, t);
                out.push_back(t);
            }
            return true;
        }

        void ReadBody(const uint8_t* p, Body& b, bool v3)
        {
            b.type = At<uint16_t>(p, 0);
            b.position = V3(p, 4);
            if (v3)
            {
                b.bone = At<uint16_t>(p, 2);
                b.shapeIndex = At<uint16_t>(p, 0x10);
                b.shapeCount = At<uint32_t>(p, 0x14);
                b.unk0 = At<float>(p, 0x18);
            }
            else
            {
                // BODY, BDY2: the bone after the position, shapes as two ints.
                b.bone = At<uint16_t>(p, 0x10);
                b.shapeIndex = static_cast<uint16_t>(At<int32_t>(p, 0x14));
                b.shapeCount = static_cast<uint32_t>(At<int32_t>(p, 0x18));
            }
        }

        bool ReadPolytopes(std::span<const uint8_t> data, Rig& rig)
        {
            constexpr size_t kHeader = 0x50;
            if (data.size() < 4)
                return false;
            const uint32_t count = At<uint32_t>(data.data(), 0);
            if (count > (data.size() - 4) / kHeader)
                return false;
            size_t at = 4 + size_t(count) * kHeader;
            rig.polytopes.clear();
            rig.hullVertices.clear();
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint8_t* h = data.data() + 4 + size_t(i) * kHeader;
                Polytope poly{};
                poly.count = At<uint32_t>(h, 0x00);
                poly.planes = At<uint32_t>(h, 0x10);
                poly.nodes = At<uint32_t>(h, 0x28);
                for (int k = 0; k < 6; ++k)
                    poly.unk38[k] = At<float>(h, 0x38 + 4 * k);
                // Its data: the vertices, 16 bytes and a byte per plane, 4 bytes per node.
                const uint64_t size = uint64_t(poly.count) * 12 + uint64_t(poly.planes) * 17 + uint64_t(poly.nodes) * 4;
                if (size > data.size() - at)
                    return false;
                poly.first = static_cast<uint32_t>(rig.hullVertices.size());
                for (uint32_t v = 0; v < poly.count; ++v)
                    rig.hullVertices.push_back(V3(data.data(), at + size_t(v) * 12));
                rig.polytopes.push_back(poly);
                at += static_cast<size_t>(size);
            }
            return at == data.size();
        }
    }

    const char* Read(std::span<const uint8_t> bytes, Rig& rig)
    {
        rig = Rig{};
        bool versioned = false;
        size_t at = 0;
        while (bytes.size() - at >= 8)
        {
            const uint8_t* head = bytes.data() + at;
            const uint32_t tag = StoredTag(head);
            const uint32_t size = At<uint32_t>(head, 4);
            if (!tag && !size)
                break; // a PFDC chunk's padding
            if (size > bytes.size() - at - 8)
                return "a chunk runs past the end";
            const std::span<const uint8_t> data = bytes.subspan(at + 8, size);
            at += 8 + size_t(size);

            if (!versioned)
            {
                if (tag != Tag("PHYS") || size < 2)
                    return "no PHYS chunk first";
                rig.version = At<uint16_t>(data.data(), 0);
                versioned = true;
                continue;
            }

            const uint16_t v = rig.version;
            bool ok = true;
            switch (tag)
            {
                case Tag("PHYT"):
                    ok = size >= 4;
                    if (ok)
                        rig.type = At<uint32_t>(data.data(), 0);
                    break;
                case Tag("PHYV"):
                    ok = !(size % 4);
                    rig.phyv.clear();
                    for (size_t i = 0; ok && i < size / 4; ++i)
                        rig.phyv.push_back(At<float>(data.data(), i * 4));
                    break;

                case Tag("BODY"):
                case Tag("BDY2"):
                {
                    const bool tail = tag == Tag("BDY2") || v >= 2;
                    ok = Records(data, tail ? 0x20 : 0x1C, rig.bodies, [&](const uint8_t* p, Body& b) {
                        ReadBody(p, b, false);
                        if (tail)
                            b.unk0 = At<float>(p, 0x1C);
                    });
                    break;
                }
                case Tag("BDY3"):
                case Tag("BDY4"):
                {
                    const bool v4 = tag == Tag("BDY4");
                    ok = Records(data, v4 ? 0x30 : 0x2C, rig.bodies, [&](const uint8_t* p, Body& b) {
                        ReadBody(p, b, true);
                        b.x1c = At<float>(p, 0x1C);
                        b.drag = At<float>(p, 0x20);
                        b.unk1 = At<float>(p, 0x24);
                        b.x28 = At<float>(p, 0x28);
                        if (v4)
                            b.x2c = At<uint32_t>(p, 0x2C);
                    });
                    break;
                }

                case Tag("SHAP"):
                case Tag("SHP2"):
                {
                    const bool v2 = tag == Tag("SHP2");
                    ok = Records(data, v2 ? 0x20 : 0x14, rig.shapes, [&](const uint8_t* p, Shape& s) {
                        s.type = At<int16_t>(p, 0);
                        s.index = At<int16_t>(p, 2);
                        s.unk4 = At<uint32_t>(p, 4);
                        s.friction = At<float>(p, 8);
                        s.restitution = At<float>(p, 0xC);
                        s.density = At<float>(p, 0x10);
                        if (v2)
                        {
                            s.x14 = At<uint32_t>(p, 0x14);
                            s.x18 = At<float>(p, 0x18);
                            s.x1c = At<uint16_t>(p, 0x1C);
                            s.x1e = At<uint16_t>(p, 0x1E);
                        }
                    });
                    break;
                }
                case Tag("BOXS"):
                    ok = Records(data, 0x3C, rig.boxes, [](const uint8_t* p, Box& b) {
                        b.frame = F(p, 0);
                        b.c = V3(p, 0x30);
                    });
                    break;
                case Tag("CAPS"):
                    ok = Records(data, 0x1C, rig.capsules, [](const uint8_t* p, Capsule& c) {
                        c.a = V3(p, 0);
                        c.b = V3(p, 0xC);
                        c.radius = At<float>(p, 0x18);
                    });
                    break;
                case Tag("SPHS"):
                    ok = Records(data, 0x10, rig.spheres, [](const uint8_t* p, Sphere& s) {
                        s.centre = V3(p, 0);
                        s.radius = At<float>(p, 0xC);
                    });
                    break;
                case Tag("PLYT"):
                    if (!ReadPolytopes(data, rig))
                        return "a polytope does not fit its chunk";
                    break;

                case Tag("JOIN"):
                    ok = Records(data, 0x10, rig.joints, [](const uint8_t* p, Joint& j) {
                        j.bodyA = At<uint32_t>(p, 0);
                        j.bodyB = At<uint32_t>(p, 4);
                        j.unk8 = At<uint32_t>(p, 8);
                        j.type = At<uint16_t>(p, 0xC);
                        j.index = At<uint16_t>(p, 0xE);
                    });
                    break;
                case Tag("WELJ"):
                case Tag("WLJ2"):
                case Tag("WLJ3"):
                {
                    const size_t rec = tag == Tag("WLJ3") ? 0x74 : tag == Tag("WLJ2") ? 0x70 : 0x68;
                    ok = Records(data, rec, rig.welds, [&](const uint8_t* p, Weld& w) {
                        w.a = F(p, 0);
                        w.b = F(p, 0x30);
                        w.angularFrequencyHz = At<float>(p, 0x60);
                        w.angularDampingRatio = At<float>(p, 0x64);
                        if (rec >= 0x70)
                        {
                            w.linearFrequencyHz = At<float>(p, 0x68);
                            w.linearDampingRatio = At<float>(p, 0x6C);
                        }
                        if (rec >= 0x74)
                            w.unk70 = At<float>(p, 0x70);
                    });
                    break;
                }
                case Tag("SPHJ"):
                    ok = Records(data, 0x1C, rig.sphericals, [](const uint8_t* p, Spherical& s) {
                        s.anchorA = V3(p, 0);
                        s.anchorB = V3(p, 0xC);
                        s.frictionTorque = At<float>(p, 0x18);
                    });
                    break;
                case Tag("SHOJ"):
                case Tag("SHJ2"):
                {
                    // SHOJ: 0x74 whatever the version (the documented layout has no backwards compatibility, the client
                    // always assumes the new size; the 22 SHOJ chunks of the 12.1.7 items, files of version 0 to 6, are
                    // all whole 0x74 records).
                    const size_t rec = tag == Tag("SHJ2") ? 0x7C : 0x74;
                    ok = Records(data, rec, rig.shoulders, [&](const uint8_t* p, Shoulder& s) {
                        s.a = F(p, 0);
                        s.b = F(p, 0x30);
                        s.lowerTwistAngle = At<float>(p, 0x60);
                        s.upperTwistAngle = At<float>(p, 0x64);
                        s.coneAngle = At<float>(p, 0x68);
                        if (rec >= 0x74)
                        {
                            s.maxMotorTorque = At<float>(p, 0x6C);
                            s.motorMode = At<uint32_t>(p, 0x70);
                        }
                        if (rec >= 0x7C)
                        {
                            s.motorFrequencyHz = At<float>(p, 0x74);
                            s.motorDampingRatio = At<float>(p, 0x78);
                        }
                    });
                    break;
                }
                case Tag("REVJ"):
                case Tag("REV2"):
                {
                    const size_t rec = tag == Tag("REV2") ? 0x78 : 0x70;
                    ok = Records(data, rec, rig.revolutes, [&](const uint8_t* p, Revolute& r) {
                        r.a = F(p, 0);
                        r.b = F(p, 0x30);
                        r.lowerAngle = At<float>(p, 0x60);
                        r.upperAngle = At<float>(p, 0x64);
                        r.maxMotorTorque = At<float>(p, 0x68);
                        r.motorMode = At<uint32_t>(p, 0x6C);
                        if (rec >= 0x78)
                        {
                            r.motorFrequencyHz = At<float>(p, 0x70);
                            r.motorDampingRatio = At<float>(p, 0x74);
                        }
                    });
                    break;
                }
                case Tag("PRSJ"):
                case Tag("PRS2"):
                {
                    const size_t rec = tag == Tag("PRS2") ? 0x80 : 0x78;
                    ok = Records(data, rec, rig.prismatics, [&](const uint8_t* p, Prismatic& r) {
                        r.a = F(p, 0);
                        r.b = F(p, 0x30);
                        r.lowerLimit = At<float>(p, 0x60);
                        r.upperLimit = At<float>(p, 0x64);
                        r.x68 = At<float>(p, 0x68);
                        r.maxMotorForce = At<float>(p, 0x6C);
                        r.x70 = At<float>(p, 0x70);
                        r.motorMode = At<uint32_t>(p, 0x74);
                        if (rec >= 0x80)
                        {
                            r.motorFrequencyHz = At<float>(p, 0x78);
                            r.motorDampingRatio = At<float>(p, 0x7C);
                        }
                    });
                    break;
                }
                case Tag("DSTJ"):
                    ok = Records(data, 0x1C, rig.distances, [](const uint8_t* p, Distance& d) {
                        d.anchorA = V3(p, 0);
                        d.anchorB = V3(p, 0xC);
                        d.distanceFactor = At<float>(p, 0x18);
                    });
                    break;

                default:
                    ++rig.unknownChunks;
                    break;
            }
            if (!ok)
                return "a chunk is not a whole number of its records";
        }
        return versioned ? nullptr : "no PHYS chunk";
    }

    const char* Check(const Rig& rig, uint32_t boneCount)
    {
        for (const Body& b : rig.bodies)
        {
            if (b.bone >= boneCount)
                return "a body's bone is past the model's bones";
            if (uint64_t(b.shapeIndex) + b.shapeCount > rig.shapes.size())
                return "a body's shapes are past the shapes";
        }
        for (const Shape& s : rig.shapes)
        {
            const size_t n = s.type == int16_t(ShapeType::Box)       ? rig.boxes.size()
                             : s.type == int16_t(ShapeType::Capsule)  ? rig.capsules.size()
                             : s.type == int16_t(ShapeType::Sphere)   ? rig.spheres.size()
                             : s.type == int16_t(ShapeType::Polytope) ? rig.polytopes.size()
                                                                      : 0;
            if (s.index < 0 || size_t(s.index) >= n)
                return "a shape's record is past its kind's";
        }
        for (const Joint& j : rig.joints)
        {
            if (j.bodyA >= rig.bodies.size() || j.bodyB >= rig.bodies.size() || j.bodyA == j.bodyB)
                return "a joint's bodies are past the bodies";
            const size_t n = j.type == uint16_t(JointType::Spherical)   ? rig.sphericals.size()
                             : j.type == uint16_t(JointType::Shoulder)  ? rig.shoulders.size()
                             : j.type == uint16_t(JointType::Weld)      ? rig.welds.size()
                             : j.type == uint16_t(JointType::Revolute)  ? rig.revolutes.size()
                             : j.type == uint16_t(JointType::Prismatic) ? rig.prismatics.size()
                             : j.type == uint16_t(JointType::Distance)  ? rig.distances.size()
                                                                        : 0;
            if (j.index >= n)
                return "a joint's record is past its kind's";
        }
        return nullptr;
    }

    const Shoulder* ShoulderOf(const Rig& rig, const Joint& j)
    {
        return j.type == uint16_t(JointType::Shoulder) && j.index < rig.shoulders.size() ? &rig.shoulders[j.index] : nullptr;
    }

    const Weld* WeldOf(const Rig& rig, const Joint& j)
    {
        return j.type == uint16_t(JointType::Weld) && j.index < rig.welds.size() ? &rig.welds[j.index] : nullptr;
    }

    const Revolute* RevoluteOf(const Rig& rig, const Joint& j)
    {
        return j.type == uint16_t(JointType::Revolute) && j.index < rig.revolutes.size() ? &rig.revolutes[j.index] : nullptr;
    }
}
