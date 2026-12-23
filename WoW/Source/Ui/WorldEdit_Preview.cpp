#include "WorldEdit_Preview.h"

#if defined(WOWDECOMP_WORLD_EDIT)

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <new>
#include <typeinfo>
#include "Engine/Source/Base/CDataAllocator.h"
#include "Engine/Source/Base/Coordinate.h"
#include "Engine/Source/Base/Handle.h"
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/Frame/CRenderBatch.h"
#include "Engine/Source/Frame/CScriptObject.h"
#include "Engine/Source/FrameScript/FrameScript.h"
#include "Engine/Source/FrameXML/FrameXML.h"
#include "Engine/Source/Gx/CGxDevice/CGxDevice.h"
#include "Engine/Source/Gx/CGxLight.h"
#include "Engine/Source/Gx/Gx.h"
#include "Engine/Source/Model2/M2Model.h"
#include "Engine/Source/Services/Camera.h"
#include "Engine/Source/Services/Texture.h"
#include "Engine/Source/ShaderEffect/ShaderEffect.h"
#include "Engine/Source/Storm/H/storm.h"
#include "Engine/Source/Tempest/C3Vector.h"
#include "Engine/Source/Tempest/C44Matrix.h"
#include "Engine/Source/Tempest/CAaBox.h"
#include "Engine/Source/Tempest/CImVector.h"
#include "Engine/Source/Tempest/CRect.h"
#include "Engine/Source/lua-5.1/src/lauxlib.h"
#include "Engine/Source/lua-5.1/src/lua.h"
#include "WoW/Source/DB/DBClient/CreatureStats_C.h"
#include "WoW/Source/DB/DBClient/DBClient.h"
#include "WoW/Source/DB/Rec/CreatureDisplayInfoRec.h"
#include "WoW/Source/DB/Rec/CreatureModelDataRec.h"
#include "WoW/Source/DB/Rec/GameObjectDisplayInfoRec.h"
#include "WoW/Source/Object/ObjectClient/Types.h"
#include "WoW/Source/Ui/DressUpModelFrame.h"
#include "WoW/Source/WorldClient/MapEdits.h"
#include "WoW/Source/WorldClient/MapObj.h"
#include "WoW/Source/WorldClient/MapObjGroup.h"

// CCamera's values by index, for CameraSetFloat and CameraSetCoord.
static const uint32_t CAMERA_FAR = 2;
static const uint32_t CAMERA_NEAR = 3;
static const uint32_t CAMERA_FOV = 4;
static const uint32_t CAMERA_EYE = 7;
static const uint32_t CAMERA_TARGET = 8;

// The model is scaled to a radius of 1. The field of view is the frame's diagonal, and at this distance a ball of
// that radius just fits a square frame.
static const float VIEW_DISTANCE = 5.0f;
static const float VIEW_FOV = 0.6f;
static const float VIEW_PITCH = 0.3f;
static const float TURN_SPEED = 0.8f; // radians a second

// A city has hundreds of groups; these are enough to know it by.
static const int32_t MAX_GROUPS = 40;
static const int32_t MAX_GROUP_READS = 2; // started in one frame

// CMapObj::ReadGroup puts "_000" into the name of a building in a buffer of 256.
static const size_t MAX_PATH_LENGTH = 251;

class CGWorldEditPreview : public CGDressUpModelFrame {
    public:
    static CDataAllocator s_heap;

    static void operator delete(void* ptr);
    static CSimpleFrame* Create(CSimpleFrame* parent);

    explicit CGWorldEditPreview(CSimpleFrame* parent);
    ~CGWorldEditPreview() override;

    void Clear();
    bool ShowFile(const char* fileName);
    bool ShowGameObject(int32_t displayId);
    bool ShowCreature(int32_t displayId);
    int32_t IsReady();

    int32_t HideThis() override;
    void OnModelLoaded(CM2Model* model) override;
    void OnLayerUpdate(float elapsedSec) override;
    void OnFrameRender(CRenderBatch* batch, uint32_t layer) override;
    void UpdateModel() override;

    private:
    static void RenderPreview(void* arg);

    CreatureStats_C m_stats; // the base class keeps a pointer to it
    CMapObj* m_building;
    bool m_allGroups; // the building has no exterior that can be drawn
    bool m_fitted;
    C3Vector m_center;
    float m_radius;
    float m_angle;
    C3Vector m_eye;

    void Fit(const CAaBox& box);
    void Aim();
    bool IsWanted(int32_t index);
    CMapObjGroup* GetDrawnGroup(int32_t index);
    void LoadGroups();
    void RenderBuilding();
    void DrawBuilding();
    void DrawGroup(CMapObjGroup* group, bool blended);
};

CDataAllocator CGWorldEditPreview::s_heap(sizeof(CGWorldEditPreview), 1);

void CGWorldEditPreview::operator delete(void* ptr) {
    if (ptr) {
        CGWorldEditPreview::s_heap.PutData(ptr, nullptr, 0);
    }
}

CSimpleFrame* CGWorldEditPreview::Create(CSimpleFrame* parent) {
    void* data = CGWorldEditPreview::s_heap.GetData(0, typeid(CGWorldEditPreview).raw_name(), SLOG_OBJECT);
    return data ? new (data) CGWorldEditPreview(parent) : nullptr;
}

CGWorldEditPreview::CGWorldEditPreview(CSimpleFrame* parent) : CGDressUpModelFrame(parent), m_stats() {
    this->m_building = nullptr;
    this->m_allGroups = false;
    this->m_fitted = false;
    this->m_radius = 1.0f;
    this->m_angle = 0.0f;

    CCamera* camera = CameraCreate();
    CameraSetFloat(camera, CAMERA_FOV, VIEW_FOV);
    CameraSetFloat(camera, CAMERA_NEAR, 0.5f);
    CameraSetFloat(camera, CAMERA_FAR, 50.0f);
    this->SetCamera(camera);
    HandleClose(reinterpret_cast<HOBJECT>(camera));
}

CGWorldEditPreview::~CGWorldEditPreview() {
    if (this->m_building) {
        CMapObj::Delete(this->m_building);
        this->m_building = nullptr;
    }
}

void CGWorldEditPreview::Clear() {
    // SetModel also has the frame's drawing collected anew, which a building needs as much as a model.
    this->SetCreature(nullptr);
    this->SetModel(static_cast<CM2Model*>(nullptr));

    if (this->m_building) {
        CMapObj::Delete(this->m_building);
        this->m_building = nullptr;
    }

    this->m_allGroups = false;
    this->m_fitted = false;
    this->m_angle = 0.0f;
}

// Writes the name of the file to path. False when there is no such file: the loaders put an error model in its place.
static bool FindModel(const char* fileName, char (&path)[MAX_PATH_LENGTH + 1], bool& isBuilding) {
    if (!fileName || strlen(fileName) > MAX_PATH_LENGTH) {
        return false;
    }

    strcpy(path, fileName);
    char* extension = strrchr(path, '.');

    if (!extension) {
        return false;
    }

    if (!SStrCmpI(extension, ".mdx", STORM_MAX_STR) || !SStrCmpI(extension, ".mdl", STORM_MAX_STR)) {
        strcpy(extension, ".m2");
    }

    isBuilding = !SStrCmpI(extension, ".wmo", STORM_MAX_STR);
    return (isBuilding || !SStrCmpI(extension, ".m2", STORM_MAX_STR)) && SFile::FileExists(path);
}

bool CGWorldEditPreview::ShowFile(const char* fileName) {
    char path[MAX_PATH_LENGTH + 1];
    bool isBuilding = false;

    if (!FindModel(fileName, path, isBuilding)) {
        return false;
    }

    if (isBuilding) {
        if (!MapEdits::HasBuildingFiles(path)) {
            return false;
        }

        this->m_building = CMapObj::Create(path);
        return true;
    }

    CSimpleModel::SetModel(path);
    return this->m_model != nullptr;
}

bool CGWorldEditPreview::ShowGameObject(int32_t displayId) {
    GameObjectDisplayInfoRec* record = g_gameObjectDisplayInfoDB.GetRecord(displayId);
    return record && this->ShowFile(record->m_modelName);
}

bool CGWorldEditPreview::ShowCreature(int32_t displayId) {
    CreatureDisplayInfoRec* display = g_creatureDisplayInfoDB.GetRecord(displayId);
    CreatureModelDataRec* modelData = display ? g_creatureModelDataDB.GetRecord(display->m_modelID) : nullptr;
    char path[MAX_PATH_LENGTH + 1];
    bool isBuilding = false;

    if (!modelData || !FindModel(modelData->m_modelName, path, isBuilding) || isBuilding) {
        return false;
    }

    this->m_stats.m_displayId[0] = displayId;
    this->SetCreature(&this->m_stats);
    return this->m_model != nullptr;
}

int32_t CGWorldEditPreview::IsReady() {
    if (!this->m_building) {
        return this->m_fitted && this->m_model && this->m_model->IsLoaded(0, 1);
    }

    if (this->m_fitted) {
        for (int32_t i = 0; i < this->m_building->m_mapObjGroupCount; i++) {
            if (this->GetDrawnGroup(i)) {
                return 1;
            }
        }
    }

    return 0;
}

int32_t CGWorldEditPreview::HideThis() {
    this->Clear();
    return CGDressUpModelFrame::HideThis();
}

void CGWorldEditPreview::OnModelLoaded(CM2Model* model) {
    // Not the base class's: it would put a camera of the model in place of this frame's.
    CSimpleModel::OnModelLoaded(model);

    // The model's own box holds all its animations, so a standing creature would fill only a part of the picture.
    M2SequenceInfo stand;
    model->GetSequenceInfo(ANIM_STAND, 0, stand);
    bool hasStandBox = (stand.m_bounds.t - stand.m_bounds.b).SquaredMag() > 0.01f;
    this->Fit(hasStandBox ? stand.m_bounds : model->GetBoundingBox());
}

void CGWorldEditPreview::OnLayerUpdate(float elapsedSec) {
    if (this->m_building) {
        this->LoadGroups();
    }

    if (this->m_fitted) {
        this->m_angle += elapsedSec * TURN_SPEED;
        this->Aim();
    }

    CGDressUpModelFrame::OnLayerUpdate(elapsedSec);
}

void CGWorldEditPreview::OnFrameRender(CRenderBatch* batch, uint32_t layer) {
    CSimpleFrame::OnFrameRender(batch, layer);

    if (layer == DRAWLAYER_ARTWORK && (this->m_model || this->m_building)) {
        batch->QueueCallback(&CGWorldEditPreview::RenderPreview, this);
    }
}

void CGWorldEditPreview::UpdateModel() {
    // The base class multiplies by the interface's scale; dividing by it here gives the model a radius of 1.
    this->m_modelScale = 1.0f / (this->m_radius * this->m_layoutScale * NDCToDDCHeight(1.0f) * 1.6666666f);
    CGDressUpModelFrame::UpdateModel();
}

void CGWorldEditPreview::RenderPreview(void* arg) {
    CGWorldEditPreview* preview = static_cast<CGWorldEditPreview*>(arg);

    if (preview->m_building) {
        preview->RenderBuilding();
    } else if (preview->m_model && preview->m_model->IsLoaded(0, 1)) {
        // RenderModel waits for the file of a model that is still loading.
        CSimpleModel::RenderModel(static_cast<CSimpleModel*>(preview));
    }
}

void CGWorldEditPreview::Fit(const CAaBox& box) {
    this->m_center = box.Center();
    this->m_radius = sqrtf((box.t - box.b).SquaredMag()) * 0.5f;

    if (!(this->m_radius > 0.01f)) {
        this->m_radius = 1.0f;
    }

    this->m_fitted = true;
    this->Aim();
}

void CGWorldEditPreview::Aim() {
    C3Vector target = this->m_center * (1.0f / this->m_radius);
    C3Vector toEye(cosf(this->m_angle) * cosf(VIEW_PITCH), sinf(this->m_angle) * cosf(VIEW_PITCH), sinf(VIEW_PITCH));
    this->m_eye = target + toEye * VIEW_DISTANCE;
    this->m_light.SetDirection(-toEye);

    if (this->m_camera) {
        CameraSetCoord(this->m_camera, CAMERA_EYE, this->m_eye);
        CameraSetCoord(this->m_camera, CAMERA_TARGET, target);
    }
}

bool CGWorldEditPreview::IsWanted(int32_t index) {
    return this->m_allGroups || (this->m_building->GetGroupFlags(index) & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR);
}

// Null when the group is not part of the picture, still loads or holds nothing to draw.
CMapObjGroup* CGWorldEditPreview::GetDrawnGroup(int32_t index) {
    CMapObjGroup* group = this->IsWanted(index) ? this->m_building->GetGroup(index, 0) : nullptr;

    if (!group || !group->m_batchListCount || !(group->m_extBatchCount || group->m_intBatchCount || group->m_transparencyBatchesCount)) {
        return nullptr;
    }

    return group;
}

void CGWorldEditPreview::LoadGroups() {
    CMapObj* building = this->m_building;

    if (!building->m_isGroupLoaded) {
        return;
    }

    int32_t count = building->m_mapObjGroupCount;

    if (!this->m_fitted) {
        this->Fit(building->m_bbox);
        this->m_allGroups = true;

        for (int32_t i = 0; i < count; i++) {
            if (building->GetGroupFlags(i) & CMapObjGroup::MOGP_FLAGS::F_EXTERIOR) {
                this->m_allGroups = false;
                break;
            }
        }
    }

    int32_t used = 0;
    int32_t started = 0;

    for (int32_t i = 0; i < count && used < MAX_GROUPS && started < MAX_GROUP_READS; i++) {
        if (!this->IsWanted(i)) {
            continue;
        }

        if (!building->IsGroupLoaded(i) && !building->IsGroupLoading(i)) {
            building->ReadGroup(i);
            started++;
        }

        used++;
    }

    // Some buildings have only empty groups outside; their rooms are the picture then.
    if (!this->m_allGroups && !started) {
        for (int32_t i = 0; i < count; i++) {
            if (this->IsWanted(i) && (building->IsGroupLoading(i) || this->GetDrawnGroup(i))) {
                return;
            }
        }

        this->m_allGroups = true;
    }
}

// CSimpleModel::RenderModel for a building.
void CGWorldEditPreview::RenderBuilding() {
    CRect rect = { 0.0f, 0.0f, 0.0f, 0.0f };

    if (!this->m_fitted || !this->m_camera || !this->GetRect(&rect)) {
        return;
    }

    C44Matrix projection;
    C44Matrix view;
    GxXformProjection(projection);
    GxXformView(view);

    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
    GxXformViewport(minX, maxX, minY, maxY, minZ, maxZ);

    CameraSetupWorldProjection(this->m_camera, rect, 0);
    DDCToNDC(rect.minX, rect.minY, &rect.minX, &rect.minY);
    DDCToNDC(rect.maxX, rect.maxY, &rect.maxX, &rect.maxY);
    rect.minX = std::clamp(rect.minX, 0.0f, 1.0f);
    rect.maxX = std::clamp(rect.maxX, 0.0f, 1.0f);
    rect.minY = std::clamp(rect.minY, 0.0f, 1.0f);
    rect.maxY = std::clamp(rect.maxY, 0.0f, 1.0f);

    if (rect.maxX - rect.minX > 0.000001f && rect.maxY - rect.minY > 0.000001f) {
        GxXformSetViewport(rect.minX * maxX, rect.maxX * maxX, rect.minY * maxY, rect.maxY * maxY, 0.0f, 1.0f);
        GxSceneClear(GxBufferBit_Depth, CImVector(0x00, 0x00, 0x00, 0xFF));
        this->DrawBuilding();
    }

    GxXformSetProjection(projection);
    GxXformSetView(view);
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
    CShaderEffect::UpdateProjMatrix();
}

// Drawn without the world's shaders, whose light, fog and shadows are those of the place the player is at.
void CGWorldEditPreview::DrawBuilding() {
    // The camera's view holds no position, so the eye is taken off here.
    C44Matrix world;
    world.Translate(-this->m_eye);
    world.Scale(1.0f / this->m_radius);
    GxXformPush(GxXform_World, world);
    g_theGxDevicePtr->RsPush();

    GxRsSet(GxRs_VertexShader, 0);
    GxRsSet(GxRs_PixelShader, 0);
    g_theGxDevicePtr->RsSet(GxRs_Texture1, static_cast<void*>(nullptr));
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_DepthTest, 1);
    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_ColorWrite, GxColorWrite_All);
    GxRsSet(GxRs_ColorOp0, GxTexOp_Mod);
    GxRsSet(GxRs_AlphaOp0, GxTexOp_Mod);
    GxRsSet(GxRs_Lighting, 1);
    GxRsSet(GxRs_NormalizeNormals, 1);
    // 1 takes only the specular color from the vertices, which hold the light of the building's own rooms. The light
    // has no specular color; OpenGL is told so only while the exponent is not 0.
    GxRsSet(GxRs_ColorMaterial, 1);
    GxRsSet(GxRs_MatSpecularExp, 1.0f);
    GxRsSet(GxRs_MatDiffuse, static_cast<int32_t>(0xFFFFFFFF));
    GxRsSet(GxRs_MatEmissive, 0);
    GxRsSet(GxRs_MatSpecular, 0);

    CGxLight light;
    light.m_flags |= CGxLight::FLAGS::F_ENABLED;
    light.m_dir = this->m_light.m_dir;
    light.m_ambientColor = C3Vector(0.45f, 0.45f, 0.45f);
    light.m_dirColor = C3Vector(0.7f, 0.7f, 0.7f);
    g_theGxDevicePtr->LightSet(0, light, C3Vector());
    g_theGxDevicePtr->LightEnable(0, 1);

    for (uint32_t i = 1; i < 4; i++) {
        g_theGxDevicePtr->LightEnable(i, 0);
    }

    for (bool blended : { false, true }) {
        GxRsSet(GxRs_DepthWrite, blended ? 0 : 1);

        for (int32_t i = 0; i < this->m_building->m_mapObjGroupCount; i++) {
            CMapObjGroup* group = this->GetDrawnGroup(i);

            if (group && !(blended && (group->m_unkLoadedFlag & CMapObjGroup::RUNTIME_FLAGS::ALL_BATCHES_OPAQUE))) {
                this->DrawGroup(group, blended);
            }
        }
    }

    g_theGxDevicePtr->LightEnable(0, 0);
    g_theGxDevicePtr->RsPop();
    GxXformPop(GxXform_World);
}

// The world may draw the same group, so its batches are left as they are.
void CGWorldEditPreview::DrawGroup(CMapObjGroup* group, bool blended) {
    // As CMapObj::RenderGroup: this changes the vertex colors, which the world does not write to the buffers again.
    if (group->m_colorVertexList && !(group->m_unkLoadedFlag & CMapObjGroup::RUNTIME_FLAGS::TRANS_VERTEX_ATTENUATION_HANDLED)) {
        this->m_building->AttenTransVerts(group);
    }

    group->m_timer = 0.0f;
    group->AllocVB();
    group->SetIndexVB();
    group->SetVertexVB();

    for (int32_t i = 0; i < group->m_batchListCount; i++) {
        const SMOBatch& batch = group->m_batchList[i];

        if (batch.m_texture >= this->m_building->m_materialsCount) {
            continue;
        }

        SMOMaterial& material = this->m_building->m_materialList[batch.m_texture];

        if ((material.m_blendMode > GxBlend_AlphaKey) != blended) {
            continue;
        }

        CTexture* texture = material.Textures()[SMOMaterial::MAPID_DIFFUSE];
        CGxTex* gxTex = texture ? TextureGetGxTex(texture, 0, nullptr) : nullptr;

        if (!gxTex) {
            continue;
        }

        GxTexSetWrap(gxTex, static_cast<EGxTexWrapMode>((material.m_flags & SMOMaterial::F_CLAMP_S) == 0), static_cast<EGxTexWrapMode>((material.m_flags & SMOMaterial::F_CLAMP_T) == 0));
        g_theGxDevicePtr->RsSet(GxRs_Texture0, gxTex);
        GxRsSet(GxRs_Culling, static_cast<int32_t>((material.m_flags & SMOMaterial::F_UNCULLED) == 0));
        GxRsSet(GxRs_BlendingMode, static_cast<int32_t>(material.m_blendMode));
        GxUpdateAlphaRef(GxRs_AlphaRef);
        CGxBatch draw;
        draw.m_primType = GxPrim_Triangles;
        draw.m_start = batch.m_indexStart;
        draw.m_count = batch.m_indexCount;
        draw.m_minIndex = batch.m_vertexStart;
        draw.m_maxIndex = batch.m_vertexEnd;
        g_theGxDevicePtr->Draw(&draw, 1);
    }
}

namespace WorldEdit {
    // The script type of a frame is its base class's, so other frames would pass a test for that.
    static CGWorldEditPreview* ReadView(lua_State* L) {
        CGWorldEditPreview* view = dynamic_cast<CGWorldEditPreview*>(FrameScript_GetObjectThis(L, CScriptObject::GetObjectType()));

        if (!view) {
            luaL_error(L, "WorldEditPreview frame expected");
        }

        return view;
    }

    // shown = WorldEdit_PreviewModel(view, kind, model): 1, or nil when it cannot be shown. The view must be visible;
    // hiding it frees the model. kind "doodad" or "building": model is a file. "gameobject" or "creature": a display
    // id.
    static int32_t Script_PreviewModel(lua_State* L) {
        CGWorldEditPreview* view = ReadView(L);
        const char* kind = lua_tostring(L, 2);
        bool shown = false;
        view->Clear();

        if (kind && view->m_isVisible) {
            if (!strcmp(kind, "doodad") || !strcmp(kind, "building")) {
                shown = view->ShowFile(lua_tostring(L, 3));
            } else if (!strcmp(kind, "gameobject")) {
                shown = view->ShowGameObject(static_cast<int32_t>(lua_tointeger(L, 3)));
            } else if (!strcmp(kind, "creature")) {
                shown = view->ShowCreature(static_cast<int32_t>(lua_tointeger(L, 3)));
            }
        }

        if (!shown) {
            view->Clear();
            lua_pushnil(L);
            return 1;
        }

        lua_pushnumber(L, 1.0);
        return 1;
    }

    // ready = WorldEdit_IsPreviewReady(view): 1 once there is something to see, else nil.
    static int32_t Script_IsPreviewReady(lua_State* L) {
        if (ReadView(L)->IsReady()) {
            lua_pushnumber(L, 1.0);
        } else {
            lua_pushnil(L);
        }

        return 1;
    }

    void RegisterPreview() {
        FrameScript_RegisterFunction("WorldEdit_PreviewModel", Script_PreviewModel);
        FrameScript_RegisterFunction("WorldEdit_IsPreviewReady", Script_IsPreviewReady);
    }

    void RegisterPreviewFrame() {
        FrameXML_RegisterFactory("WorldEditPreview", CGWorldEditPreview::Create, false);
    }
}

#endif
