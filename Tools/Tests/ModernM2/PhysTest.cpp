// SPDX-License-Identifier: GPL-3.0-or-later
// The physics reader (format/phys/Rig.hpp) on made-up chunks, then on every PFDC chunk and .phys file under the folders
// given ('|' between them; none: made-up only): each read whole and its indices held to the model's bones. The two
// test capes are checked field by field: 180940 (cape_special_revendreth_d_01.m2) and 250104
// (cape_special_soulbinder_d_01.m2).

#include "Engine/Source/Model2/ModernM2/format/phys/Rig.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace ModernM2::format::phys;
namespace fp = ModernM2::format::phys;

namespace
{
    int g_checks = 0, g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        ++g_checks;
        if (!ok)
            ++g_failures;
        if (!ok || g_checks < 400)
            std::printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
    }

    bool Near(float a, float b, float e = 0.002f) { return std::fabs(a - b) <= e; }

    /// A chunk as a .phys file stores it: the tag reversed, its size, its data.
    void Put(std::vector<uint8_t>& out, const char (&tag)[5], const std::vector<uint8_t>& data)
    {
        for (int i = 3; i >= 0; --i)
            out.push_back(static_cast<uint8_t>(tag[i]));
        const uint32_t size = static_cast<uint32_t>(data.size());
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(&size), reinterpret_cast<const uint8_t*>(&size) + 4);
        out.insert(out.end(), data.begin(), data.end());
    }

    template <class T>
    void Add(std::vector<uint8_t>& out, T v)
    {
        out.insert(out.end(), reinterpret_cast<const uint8_t*>(&v), reinterpret_cast<const uint8_t*>(&v) + sizeof v);
    }

    void MadeUp()
    {
        std::vector<uint8_t> file;
        Put(file, "PHYS", {6, 0});
        Put(file, "PHYT", {0, 0, 0, 0});
        std::vector<uint8_t> bodies;
        for (int i = 0; i < 2; ++i)
        {
            Add<uint16_t>(bodies, uint16_t(i)); // type
            Add<uint16_t>(bodies, uint16_t(i)); // bone
            Add<float>(bodies, 0.1f * i), Add<float>(bodies, 0.2f), Add<float>(bodies, -0.3f);
            Add<uint16_t>(bodies, 0), Add<uint16_t>(bodies, 0);
            Add<int32_t>(bodies, i);            // shapes
            for (float f : {1.0f, 1.0f, 1.0f, 10.0f, 0.5f})
                Add<float>(bodies, f);
            Add<uint32_t>(bodies, 0);
        }
        Put(file, "BDY4", bodies);
        std::vector<uint8_t> shapes;
        Add<int16_t>(shapes, 1), Add<int16_t>(shapes, 0), Add<uint32_t>(shapes, 0);
        Add<float>(shapes, 0.2f), Add<float>(shapes, 0.5f), Add<float>(shapes, 1468.0f);
        Add<uint32_t>(shapes, 0), Add<float>(shapes, 1.0f), Add<uint16_t>(shapes, 0), Add<uint16_t>(shapes, 0);
        Put(file, "SHP2", shapes);
        std::vector<uint8_t> caps;
        for (float f : {0.0f, 0.0f, -0.05f, 0.0f, 0.0f, -0.6f, 0.056f})
            Add<float>(caps, f);
        Put(file, "CAPS", caps);
        std::vector<uint8_t> join;
        Add<uint32_t>(join, 0), Add<uint32_t>(join, 1), Add<uint32_t>(join, 0), Add<uint16_t>(join, 1), Add<uint16_t>(join, 0);
        Put(file, "JOIN", join);
        std::vector<uint8_t> shoulder;
        for (int f = 0; f < 2; ++f)
            for (float v : {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, f ? 0.0f : 0.1f, f ? 0.0f : 0.2f, f ? 0.0f : -0.3f})
                Add<float>(shoulder, v);
        for (float v : {-25.0f, 25.0f, 45.0f, 0.0f})
            Add<float>(shoulder, v);
        Add<uint32_t>(shoulder, 0), Add<float>(shoulder, 1.0f), Add<float>(shoulder, 0.7f);
        Put(file, "SHJ2", shoulder);
        Put(file, "XXXX", {1, 2, 3, 4}); // a tag the reader does not know
        file.insert(file.end(), 6, 0);  // a PFDC chunk's padding

        Rig rig;
        const char* why = Read(file, rig);
        Check(!why, std::string("a made-up rig reads: ") + (why ? why : "yes"));
        Check(rig.version == 6 && rig.bodies.size() == 2 && rig.shapes.size() == 1 && rig.capsules.size() == 1 &&
                  rig.joints.size() == 1 && rig.shoulders.size() == 1 && rig.unknownChunks == 1,
              "its version, bodies, shape, capsule, joint and shoulder; an unknown chunk skipped");
        Check(rig.bodies[1].type == 1 && rig.bodies[1].bone == 1 && Near(rig.bodies[1].position.x, 0.1f) &&
                  rig.bodies[1].shapeCount == 1 && rig.bodies[1].unk1 == 10.0f && rig.bodies[1].x28 == 0.5f,
              "a BDY4 body: type, bone, place, shapes, its tail");
        const Shoulder* s = ShoulderOf(rig, rig.joints[0]);
        Check(s && s->coneAngle == 45.0f && s->upperTwistAngle == 25.0f && s->motorDampingRatio == 0.7f &&
                  Near(s->a.origin.y, 0.2f) && s->b.origin.x == 0.0f && s->a.z.z == 1.0f,
              "the shoulder joint: angles, motor, frames (rows then origin)");
        Check(!fp::Check(rig, 2), "its indices hold for two bones");
        Check(fp::Check(rig, 1) != nullptr, "a body's bone past the model's is told");

        std::vector<uint8_t> broken = file;
        broken.resize(30);
        Check(Read(broken, rig) != nullptr, "a chunk past the end is refused");
        std::vector<uint8_t> odd;
        Put(odd, "PHYS", {6, 0});
        Put(odd, "CAPS", std::vector<uint8_t>(27));
        Check(Read(odd, rig) != nullptr, "a chunk not a whole number of its records is refused");
        std::vector<uint8_t> headless;
        Put(headless, "CAPS", std::vector<uint8_t>(28));
        Check(Read(headless, rig) != nullptr, "no PHYS first is refused");

        // A polytope: a header of 0x50 bytes, then 8 vertices, 6 planes (16 bytes and a byte each), 24 nodes.
        std::vector<uint8_t> plyt;
        Add<uint32_t>(plyt, 1);
        std::vector<uint8_t> header(0x50);
        const uint32_t vc = 8, pc = 6, nc = 24;
        std::memcpy(header.data(), &vc, 4), std::memcpy(header.data() + 0x10, &pc, 4), std::memcpy(header.data() + 0x28, &nc, 4);
        plyt.insert(plyt.end(), header.begin(), header.end());
        for (uint32_t v = 0; v < vc; ++v)
            Add<float>(plyt, float(v)), Add<float>(plyt, 0.0f), Add<float>(plyt, 0.0f);
        plyt.insert(plyt.end(), pc * 17 + nc * 4, 0);
        std::vector<uint8_t> hull;
        Put(hull, "PHYS", {6, 0});
        Put(hull, "PLYT", plyt);
        Check(!Read(hull, rig) && rig.polytopes.size() == 1 && rig.polytopes[0].count == 8 && rig.hullVertices.size() == 8 &&
                  rig.hullVertices[7].x == 7.0f && plyt.size() == 378,
              "a polytope of 8 vertices reads (378 bytes, as the deployed boxes)");
        plyt.pop_back();
        std::vector<uint8_t> shortHull;
        Put(shortHull, "PHYS", {6, 0});
        Put(shortHull, "PLYT", plyt);
        Check(Read(shortHull, rig) != nullptr, "a polytope short of its data is refused");
    }

    std::vector<uint8_t> Bytes(const std::filesystem::path& p)
    {
        std::ifstream in(p, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }

    struct Model
    {
        std::vector<uint8_t> pfdc;
        uint32_t pfid = 0, bones = 0;
        bool newer = false, skeleton = false; ///< its bones in a skeleton file (SKID): MD20 counts none

    };

    /// A newer model's PFDC, PFID and bone count, its chunk headers read one by one.
    Model ReadModel(const std::filesystem::path& p)
    {
        Model m;
        std::ifstream in(p, std::ios::binary);
        char head[8];
        uint64_t at = 0;
        while (in.seekg(static_cast<std::streamoff>(at)) && in.read(head, 8))
        {
            uint32_t size;
            std::memcpy(&size, head + 4, 4);
            if (!std::memcmp(head, "MD21", 4))
            {
                m.newer = true;
                uint32_t bones = 0;
                in.seekg(static_cast<std::streamoff>(at + 8 + 0x2C));
                in.read(reinterpret_cast<char*>(&bones), 4);
                m.bones = bones;
            }
            else if (!std::memcmp(head, "PFDC", 4))
            {
                m.pfdc.resize(size);
                in.seekg(static_cast<std::streamoff>(at + 8));
                in.read(reinterpret_cast<char*>(m.pfdc.data()), size);
            }
            else if (!std::memcmp(head, "SKID", 4))
                m.skeleton = true;
            else if (!std::memcmp(head, "PFID", 4) && size >= 4)
            {
                in.seekg(static_cast<std::streamoff>(at + 8));
                in.read(reinterpret_cast<char*>(&m.pfid), 4);
            }
            else if (!m.newer)
                break; // not a chunked model
            at += 8 + uint64_t(size);
        }
        return m;
    }

    void TestCape(const std::string& name, const Rig& rig, size_t bytes, uint32_t bones)
    {
        if (name == "cape_special_revendreth_d_01.m2")
        {
            Check(bones == 5 && rig.bodies.size() == 3 && rig.joints.size() == 2 && rig.shoulders.size() == 2 && rig.capsules.size() == 2,
                  "180940 cape_special_revendreth_d_01: 5 bones, 3 bodies, 2 capsules, 2 shoulder joints");
            Check(rig.bodies[0].type == 0 && rig.bodies[1].type == 1 && rig.bodies[1].bone == 1 && rig.bodies[2].bone == 2,
                  "180940: a root on bone 0, dynamic bodies on bones 1 and 2");
            Check(Near(rig.capsules[0].radius, 0.056f) && Near(rig.shapes[0].density, 1468.6f, 0.1f),
                  "180940: capsule radius 0.056, density 1468.6");
            const Shoulder& s = rig.shoulders[0];
            Check(s.lowerTwistAngle == -25.0f && s.upperTwistAngle == 25.0f && s.coneAngle == 45.0f && s.motorFrequencyHz == 1.0f &&
                      Near(s.motorDampingRatio, 0.7f) && Near(s.a.origin.x, -0.1f) && Near(s.a.origin.y, 0.4f),
                  "180940: shoulder twist -25..25, cone 45, motor 1 Hz 0.7, frame A at the bone's pivot");
            // The frame's z row along the capsule (the limb): its capsule runs (-0.36, 0, -0.51), normalised (-0.57, 0, -0.82).
            Check(Near(s.a.z.x, -0.574f, 0.01f) && Near(s.a.z.z, -0.819f, 0.01f), "180940: the frame's z row along the pendant");
            Check(bytes == 608, "180940: its PFDC of 608 bytes");
        }
        if (name == "cape_special_soulbinder_d_01.m2")
        {
            Check(bytes == 1920, "250104 cape_special_soulbinder_d_01: its PFDC of 1 920 bytes");
            Check(bones == 8 && rig.bodies.size() == 6 && rig.joints.size() == 4 && rig.shoulders.size() == 4 && rig.polytopes.size() == 2 &&
                      rig.capsules.size() == 3,
                  "250104: 8 bones, 6 bodies, 3 capsules, 2 polytopes, 4 shoulder joints");
            Check(rig.joints[1].bodyA == 1 && rig.joints[1].bodyB == 2 && rig.shoulders[1].coneAngle == 45.0f &&
                      rig.shoulders[0].coneAngle == 30.0f,
                  "250104: a chain of two (bodies 0, 1, 2), cones 30 and 45");
        }
    }

    void Corpus(const std::string& dirs)
    {
        size_t start = 0;
        uint32_t models = 0, files = 0, failed = 0, pfids = 0;
        std::map<std::string, uint32_t> joints, shapes;
        std::map<std::string, uint32_t> refusals;
        uint32_t bodies = 0, maxBodies = 0;
        while (start <= dirs.size())
        {
            const size_t bar = dirs.find('|', start);
            const std::string dir = dirs.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
            start = bar == std::string::npos ? dirs.size() + 1 : bar + 1;
            if (dir.empty() || !std::filesystem::is_directory(dir))
                continue;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, std::filesystem::directory_options::skip_permission_denied))
            {
                if (!entry.is_regular_file())
                    continue;
                std::string ext = entry.path().extension().string();
                for (char& c : ext)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                std::string name = entry.path().filename().string();
                for (char& c : name)
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                std::vector<uint8_t> bytes;
                uint32_t bones = 0xFFFF;
                if (ext == ".phys")
                {
                    bytes = Bytes(entry.path());
                    ++files;
                }
                else if (ext == ".m2")
                {
                    Model m = ReadModel(entry.path());
                    pfids += m.pfid != 0;
                    if (m.pfdc.empty())
                        continue;
                    bytes = std::move(m.pfdc);
                    // A model of a skeleton file has its bones there (flyingsprite: none in MD20, bodies on bones 47 to
                    // 95): its bodies are held to no count here.
                    bones = m.skeleton ? 0xFFFFu : m.bones;
                    ++models;
                }
                else
                    continue;
                Rig rig;
                const char* why = Read(bytes, rig);
                if (!why)
                    why = fp::Check(rig, bones);
                if (why)
                {
                    ++failed;
                    ++refusals[why];
                    Check(false, entry.path().string() + ": " + why);
                    continue;
                }
                TestCape(name, rig, bytes.size(), bones);
                bodies += static_cast<uint32_t>(rig.bodies.size());
                maxBodies = std::max<uint32_t>(maxBodies, static_cast<uint32_t>(rig.bodies.size()));
                for (const Joint& j : rig.joints)
                    ++joints[j.type == 0 ? "spherical" : j.type == 1 ? "shoulder" : j.type == 2 ? "weld" : j.type == 3 ? "revolute"
                                                         : j.type == 4 ? "prismatic" : j.type == 5 ? "distance" : "other"];
                for (const Shape& s : rig.shapes)
                    ++shapes[s.type == 0 ? "box" : s.type == 1 ? "capsule" : s.type == 2 ? "sphere" : s.type == 3 ? "polytope" : "other"];
            }
        }
        std::printf("corpus: %u PFDC chunks and %u .phys files read, %u refused; %u models name a .phys (PFID)\n", models, files, failed, pfids);
        std::printf("corpus: %u bodies (at most %u in a file); joints:", bodies, maxBodies);
        for (const auto& [k, n] : joints)
            std::printf(" %s %u", k.c_str(), n);
        std::printf("; shapes:");
        for (const auto& [k, n] : shapes)
            std::printf(" %s %u", k.c_str(), n);
        std::printf("\n");
        Check(models + files > 0, "the corpus has physics to read");
        Check(!failed, "every PFDC chunk and .phys file of the corpus reads and holds to its bones");
    }
}

int main(int argc, char** argv)
{
    MadeUp();
    if (argc > 1 && argv[1][0])
        Corpus(argv[1]);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
