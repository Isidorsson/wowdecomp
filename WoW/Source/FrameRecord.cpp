// WraithEngine Stage 1.5: the frame record (Logs\FrameRecord.csv).
//
// One row a frame while WXL_FRAME_RECORD=1 is set at launch: what the frame took, where the camera
// was (map, position, direction), the label of the running gxStats segment (WraithBench's test),
// every main-thread section of the frame breakdown (FrameBreakdown.h), its counts (models, ground
// pieces, building rooms, helper jobs...), and the Vulkan renderer's numbers (draws, triangles,
// pipeline changes, blended draws, uploads, pipelines made, waits) with the GPU's passes and
// sections of the newest frame it finished (gpu_frame: join on vk_frame for the same frame).
//
// Off (the default) it costs nothing: the hook is never installed. Measurement only; nothing in the
// game's behaviour or picture changes.

#include "WarcraftXL/Profile.h"

#if defined(WOWDECOMP_ARCH_64) && WXL_FRAME_ENABLED

#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "WoW/Source/ObjectMgrClient/ObjectMgrClient.h"
#include "WoW/Source/UIUtil/Camera.h"
#include "WoW/Source/Ui/WorldFrame.h"
#include "wxl/core/profile.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
    // Main-thread sections written as columns (ms this frame). Hot sections (timed one frame in
    // eight, see FrameBreakdown.h) show 0 or 8x on single frames: average them over frames.
    const char* const kSections[] = {
        "Event.Poll", "Event.Idle", "Event.Paint", "Input.WindowMessages", "Net.Message",
        "Idle.MoveUnits", "Idle.MoveCreatures", "Idle.MoveTransports", "Move.Physics", "Idle.GameUI",
        "ObjectMgr.EnumVisibleObjects", "ObjectMgr.UpdateObject", "FrameScript.SignalEvent",
        "World.Update", "World.MapUpdate", "Map.PrepareUpdate", "Map.DayNight", "Prep.Areas", "Prep.Decorations",
        "Areas.UpdateArea", "Areas.UpdateLists", "Areas.GroundTests", "Areas.GroundToScene", "Areas.GroundInView", "Areas.GroundOutOfView",
        "World.Render", "World.Scene", "WorldScene.Render",
        "Scene.Cull", "Cull.Outdoors", "Cull.OutdoorsFromInside", "Cull.BuildingRooms", "Cull.SortModels",
        "SortTable.Tests", "SortTable.Ground", "SortTable.Buildings", "SortTable.Objects", "SortTable.Decorations", "SortTable.Water", "SortTable.Occlusion",
        "Scene.Animate", "M2.Animate", "Anim.Bones", "Anim.Sort", "Anim.DrawList", "Anim.MainThreadPart", "Anim.ParticleSim", "Anim.RibbonSim", "Anim.Lighting", "Anim.ParticleMoveThreads",
        "Scene.AnimateFinish", "M2.AdvanceTime", "M2.Callbacks",
        "Scene.Ground", "Ground.BuildVertices", "Ground.StreamingBufs", "Ground.BlendTextures",
        "Scene.Buildings", "Scene.PortalsSky", "Scene.Objects",
        "Objects.UnitRender", "Objects.MarkModels", "Objects.BlobShadow", "Shadow.FindGround", "Shadow.Draw",
        "M2.Draw", "M2.Models", "M2.Doodads", "M2.ModelsProjected", "M2.Particles", "M2.ParticlePrep", "M2.Ribbons",
        "Piece.Setup", "Piece.Bones", "Piece.Buffers", "Piece.Draw",
        "World.Liquid", "Water.Surfaces", "Water.Surface", "Water.Geometry", "Water.Lights",
        "DayNight.Clouds", "Mouse.WorldPick",
        "Loading.FinishFiles", "Loading.FinishFile", "Loading.WaitForFile", "Texture.Create", "Gx.TexUpdate", "M2.CreateShared",
        "UI.Update", "UI.FrameUpdates", "UI.Lua.OnUpdate", "UI.Layout", "UI.NamePlates", "UI.Render", "UI.BuildBatches", "UI.RenderBatches",
        "Paint.Layer", "Paint.Fonts", "Gx.Present",
    };
    constexpr uint32_t kSectionCount = sizeof(kSections) / sizeof(kSections[0]);

    // Counts written as columns (this frame's amount).
    const char* const kCounts[] = {
        "creatures and objects in view", "building rooms drawn", "ground pieces near the view", "ground pieces checked against the view",
        "visibility tests: ground pieces", "visibility tests: ground pieces in view", "visibility tests: wall ms",
        "doodad copies with no twin", "doodad draws, copies together", "doodad copies drawn together",
        "blob shadows under creatures", "shadow ground pieces drawn", "water surfaces drawn", "water surfaces drawn (see-through)",
        "occlusion: ground pieces checked", "occlusion: ground pieces left out (hidden)", "occlusion: creatures and objects checked", "occlusion: creatures and objects left out (hidden)", "occlusion: indoor creatures and objects checked", "occlusion: indoor creatures and objects left out (hidden)", "occlusion: small objects left out (hidden)", "occlusion: indoor small objects left out (hidden)", "occlusion: frames with skipping paused (camera moved over 3 yards)", "occlusion: creatures kept: near the camera", "occlusion: creatures kept: at the screen's edge", "occlusion: creatures kept: seen", "occlusion: creatures checked with their own smaller box",
        "helper pool: jobs", "helper pool: jobs done by helpers", "helper pool: helpers busy ms (all together)",
        "helper pool: main thread working in batches ms", "helper pool: main thread waiting for helpers ms",
        "particles: main thread waited for helpers ms", "units moved by physics", "UI: batches drawn", "UI: OnUpdate scripts run",
        "ground: pieces whose vertices were rebuilt", "ground: pieces drawn from streaming buffers (no buffer free)",
        "ground: blend textures made (new layers)", "ground: blend textures remade (near/far size)",
        "ground: buffers taken from the pool", "ground: buffer wanted, pool empty", "ground: buffers given back (2 s out of view)",
        "models: solid pieces", "models: solid pieces repeating another", "models: see-through pieces", "models: pieces drawn as copies",
    };
    constexpr uint32_t kCountCount = sizeof(kCounts) / sizeof(kCounts[0]);

    // The GPU's passes and the client's sections (Stage 8 names), ms of the newest finished frame.
    const char* const kGpu[] = {
        "upload pass", "scene", "resolve", "present pass", "texture targets",
        "gpu: world setup (before the ground)", "gpu: ground", "gpu: buildings", "gpu: distant horizon", "gpu: sky and doorways",
        "gpu: scene objects", "gpu: water (scene)", "gpu: models, solid (pass 0)", "gpu: draw list (solid)", "gpu: grass and ground clutter",
        "gpu: models, see-through (pass 2)", "gpu: water (surface)", "gpu: weather and barriers", "gpu: models, see-through (pass 1)",
        "gpu: spell effects", "gpu: ambient dust", "gpu: see-through list (back to front)", "gpu: sun glares and names",
        "gpu: screen effects (glow, death)", "gpu: names over heads", "gpu: interface",
    };
    constexpr uint32_t kGpuCount = sizeof(kGpu) / sizeof(kGpu[0]);
    constexpr uint32_t kGpuPasses = 5; // the first five: whole passes (their sum is the frame's GPU time)

    struct Recorder {
        FILE*    file = nullptr;
        double   start = 0.0;
        double   prevCounts[kCountCount] = {};
        bool     havePrev = false;
        wxl_gx_frame_row prev{};
        bool     havePrevRow = false;
        uint64_t rows = 0;
    };
    Recorder s_rec;

    constexpr uint64_t kMaxRows = 2000000; // about 15 minutes at 2000 fps: a forgotten launcher cannot fill the disk

    void WriteCsvName(FILE* f, const char* prefix, const char* name) {
        std::fputc(',', f);
        std::fputs(prefix, f);
        for (const char* c = name; *c; ++c) {
            std::fputc(*c == ',' || *c == ' ' || *c == ':' || *c == '(' || *c == ')' ? '_' : *c, f);
        }
    }

    double SectionMs(const wxl::frame::State& s, const char* name) {
        double ms = 0.0;
        for (uint32_t i = 0; i < s.sectionCount; i++) {
            if (wxl::frame::SameName(s.sections[i].name, name)) {
                ms += s.sections[i].ms;
            }
        }
        return ms;
    }

    double CountValue(const wxl::frame::State& s, const char* name) {
        for (uint32_t i = 0; i < s.countCount; i++) {
            if (wxl::frame::SameName(s.countNames[i], name)) {
                return s.countValues[i];
            }
        }
        return 0.0;
    }

    void Row(const wxl::frame::State& s, double frameMs) {
        Recorder& r = s_rec;
        if (!r.file || r.rows >= kMaxRows) {
            return;
        }
        r.rows++;
        const double now = wxl::frame::NowMs();
        if (r.rows == 1) {
            r.start = now;
        }

        const char* label = "";
        if (CVar* cvar = CVar::Lookup("gxStats")) {
            if (cvar->m_stringValue.m_str) {
                label = cvar->m_stringValue.m_str;
            }
        }
        float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f;
        if (CGCamera* camera = CGWorldFrame::GetActiveCamera()) {
            x = camera->m_position.x;
            y = camera->m_position.y;
            z = camera->m_position.z;
            const C3Vector f = camera->Forward();
            yaw   = static_cast<float>(std::atan2(f.y, f.x) * 57.29577951308232);
            pitch = static_cast<float>(std::asin(f.z < -1.0f ? -1.0f : f.z > 1.0f ? 1.0f : f.z) * 57.29577951308232);
        }

        FILE* out = r.file;
        std::fprintf(out, "%.1f,%.3f,%s,%d,%u,%.1f,%.1f,%.1f,%.1f,%.1f", now - r.start, frameMs, label, static_cast<int>(ClntObjMgrGetMapID()),
                     s.hot ? 1u : 0u, x, y, z, yaw, pitch);

        wxl_gx_frame_row row{};
        const bool vk = WarcraftXLGxFrameRow(&row) != 0;
        const bool diff = vk && r.havePrevRow && row.draws >= r.prev.draws;
        auto d = [&](uint64_t now_, uint64_t before) -> double {
            return diff && now_ >= before ? static_cast<double>(now_ - before) : 0.0;
        };
        std::fprintf(out, ",%llu,%.0f,%.0f,%.0f,%.0f,%.1f,%.0f,%.0f,%.0f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f",
                     static_cast<unsigned long long>(row.frame), d(row.draws, r.prev.draws), d(row.triangles, r.prev.triangles),
                     d(row.pipeline_changes, r.prev.pipeline_changes), d(row.blended, r.prev.blended),
                     d(row.upload_bytes, r.prev.upload_bytes) / 1024.0, d(row.pipelines_made, r.prev.pipelines_made),
                     d(row.draws_waiting, r.prev.draws_waiting), d(row.textures_made, r.prev.textures_made),
                     d(row.render_busy_ns, r.prev.render_busy_ns) / 1e6, d(row.render_wait_ns, r.prev.render_wait_ns) / 1e6,
                     row.gpu_wait_ms, row.present_ms, row.pipeline_ms, row.upload_ms, row.memory_ms, row.begin_ms);
        if (vk) {
            r.prev = row;
            r.havePrevRow = true;
        }

        for (uint32_t i = 0; i < kSectionCount; i++) {
            const double ms = SectionMs(s, kSections[i]);
            if (ms > 0.0) {
                std::fprintf(out, ",%.3f", ms);
            } else {
                std::fputs(",0", out);
            }
        }

        // Counts accumulate over FrameBreakdown's 5-second window: this frame's = the change.
        for (uint32_t i = 0; i < kCountCount; i++) {
            const double value = CountValue(s, kCounts[i]);
            double frameValue = value;
            if (r.havePrev && value >= r.prevCounts[i]) {
                frameValue = value - r.prevCounts[i];
            }
            r.prevCounts[i] = value;
            std::fprintf(out, ",%.2f", frameValue);
        }
        r.havePrev = true;

        std::fprintf(out, ",%llu", static_cast<unsigned long long>(row.gpu_frame));
        double gpuTotal = 0.0;
        double gpu[kGpuCount] = {};
        for (uint32_t k = 0; k < kGpuCount; k++) {
            for (uint32_t i = 0; i < row.gpu_count; i++) {
                if (row.gpu_names[i] && std::strcmp(row.gpu_names[i], kGpu[k]) == 0) {
                    gpu[k] += row.gpu_ms[i];
                }
            }
            if (k < kGpuPasses) {
                gpuTotal += gpu[k];
            }
        }
        std::fprintf(out, ",%.3f", gpuTotal);
        for (uint32_t k = 0; k < kGpuCount; k++) {
            std::fprintf(out, ",%.3f", gpu[k]);
        }
        std::fputc('\n', out);
    }

    // The counts reset when FrameBreakdown writes its AVERAGE block: the hook runs before it, so a
    // value lower than the last one is a new window (handled in Row).

    struct Install {
        Install() {
            char value[8];
            size_t got = 0;
            if (getenv_s(&got, value, sizeof(value), "WXL_FRAME_RECORD") != 0 || got == 0 || value[0] != '1') {
                return;
            }
            FILE* f = std::fopen("Logs\\FrameRecord.csv", "w");
            if (!f) {
                return;
            }
            std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
            std::fputs("t_ms,frame_ms,label,map,hot_frame,cam_x,cam_y,cam_z,cam_yaw_deg,cam_pitch_deg"
                       ",vk_frame,draws,triangles,pipeline_changes,blended_draws,upload_kib,pipelines_made,draws_waiting_pipeline"
                       ",textures_made,render_thread_busy_ms,main_waiting_render_thread_ms,main_waiting_gpu_ms,present_ms"
                       ",pipeline_compile_ms,upload_copy_ms,memory_alloc_ms,frame_begin_ms", f);
            for (uint32_t i = 0; i < kSectionCount; i++) {
                WriteCsvName(f, "cpu.", kSections[i]);
            }
            for (uint32_t i = 0; i < kCountCount; i++) {
                WriteCsvName(f, "n.", kCounts[i]);
            }
            std::fputs(",gpu_frame,gpu.total", f);
            for (uint32_t k = 0; k < kGpuCount; k++) {
                WriteCsvName(f, "gpu.", kGpu[k]);
            }
            std::fputc('\n', f);
            s_rec.file = f;
            wxl::frame::FrameRowHook() = &Row;
        }
        ~Install() {
            if (s_rec.file) {
                wxl::frame::FrameRowHook() = nullptr;
                std::fclose(s_rec.file);
                s_rec.file = nullptr;
            }
        }
    };
    Install s_install;
}

#endif
