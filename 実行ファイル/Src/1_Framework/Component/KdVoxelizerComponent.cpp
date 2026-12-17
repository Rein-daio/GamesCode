#include "KdVoxelizerComponent.h"
#include "Component/KdModelRendererComponent.h"
#include "Component/KdColliderComponent.h"
#include "Component/KdBreakableComponent.h"
#include "Component/KdAnimationComponent.h"
#include "KdGameObject.h"
#include "KdFramework.h"
#include "1_Framework/KdGameSettings.h"
#include "KdScene.h"
#include "../../2_CoreSystem/Math/KdMath.h"
#include "../../2_CoreSystem/Graphics/KdMesh.h"
#include "../../2_CoreSystem/Graphics/KdMeshLoader.h"
#include "2_CoreSystem/Utilities/KdVoxelUtility.h"
#include"0_App/Scripts/System/VoxelManager.h"
//#include "Component/KdAssetManager.h" // ★ プレハブ共有・GUID管理用（実際の配置パスに合わせて調整してください）
#include <windows.h>
#include <chrono>
#include <fstream>

//---------------------------------------------------------
// 実行ファイルのディレクトリ取得
//---------------------------------------------------------
static std::string KdGetDir()
{
    char buffer[MAX_PATH];
    GetModuleFileNameA(NULL, buffer, MAX_PATH);
    std::string path(buffer);
    size_t pos = path.find_last_of("\\/");
    return path.substr(0, pos + 1);
}

// ★ ボクセル化したいノード名のリスト（例）
static const std::vector<std::string> kDefaultTargetNodes = {
     "Base",
     "Terrain",
     "Ground"
};
static const std::string kDefaultVoxelPiecePrefabRelPath = "Assets/Prefab/Voxel.prefab";
static constexpr float kMinimumVoxelPieceSize = 0.05f;
bool MatchNodePatterns(const std::string& nodeName, const std::vector<std::string>& patterns)
{
    for (auto& p : patterns)
    {
        if (nodeName.find(p) != std::string::npos)
        {
            return true;
        }
    }
    return false;
}

//=========================================================
// クラスのアセンブリ登録
//=========================================================
SetClassAssembly(KdVoxelizerComponent, "Component");

//=========================================================
// ★ VoxelCubeプレハブの事前登録
//    KdAssetManagerのランタイムプレハブ機構に一度だけ登録し、
//    以後は全インスタンスで同じ KdModel を共有する
//=========================================================
void KdVoxelizerComponent::RegisterVoxelCubePrefab(const std::string& path)
{
    // 既に登録済みなら何もしない
    if (KdAssetManager::GetInstance().GetRuntimePrefab<KdModel>("VoxelCube"))
    {
        return;
    }

    std::string pbf = path;
    if (pbf.empty())
    {
        std::string base = KdGetDir();
        size_t pos = base.find("x64\\Debug\\");
        if (pos != std::string::npos) base = base.substr(0, pos) + "Application\\";
        pbf = base + "Assets/Models/VoxelCube/VoxelCube.gltf";
    }

    KdAssetManager::GetInstance().RegisterRuntimePrefab("VoxelCube", [pbf]() -> std::shared_ptr<void>
        {
            auto model = std::make_shared<KdModel>();
            if (!model->Load(pbf))
            {
                return nullptr;
            }
            return model;
        });
}

//=========================================================
// Awake
//=========================================================
void KdVoxelizerComponent::Awake()
{
    KdComponent::Awake();
    GetGameObject()->StartInit();

    // ★ 未登録ならここで一度だけ登録（本来はゲーム起動時に済ませておくのが理想）
    RegisterVoxelCubePrefab();
    m_voxelModel = KdAssetManager::GetInstance().GetRuntimePrefab<KdModel>("VoxelCube");

    if (m_targetNodePatterns.empty())
    {
        m_targetNodePatterns = kDefaultTargetNodes;
    }
    auto scene =
        KdFramework::GetInstance().GetScene();

    if (scene)
    {
        auto mgrObj =
            scene->Find("VoxelManager");

        if (mgrObj)
        {
            m_voxelManager =
                mgrObj->GetComponent<VoxelManager>();
        }
    }

}

void KdVoxelizerComponent::Start()
{
    KdComponent::Start();
    //if (GetGameObject()->GetComponent<TargetObj>())
    //{
    //    return; // TargetObjがある場合は非同期化しない
    //}
    StartAsyncVoxelize();
}

//=========================================================
// Update
//=========================================================
void KdVoxelizerComponent::Update()
{
    KdComponent::Update();

    if (!m_running || m_done) return;

    if (m_future.valid() &&
        m_future.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready)
    {
        auto voxels = m_future.get();

        m_done = true;
        m_running = false;

        auto owner = GetGameObject();
        if (!owner) return;

        if (auto breakable = owner->GetComponent<KdBreakableComponent>())
        {
            if (m_prepared)
            {
                // 重い下ごしらえは背景スレッドで済んでいるので、ここは登録だけ
                breakable->AppendPrepared(*m_prepared);
                m_prepared.reset();
            }
            else
            {
                breakable->AppendVoxels(voxels);
            }
        }

        // OutputDebugStringA("[Voxelizer] Async voxelize done\n");
        GetGameObject()->EndInit();
    }
}

//=========================================================
// 同期版（必要なら）
//=========================================================
void KdVoxelizerComponent::RunVoxelize()
{
    auto voxels = RunVoxelize_Internal();

    auto owner = GetGameObject();
    if (!owner) return;

    if (auto breakable = owner->GetComponent<KdBreakableComponent>())
    {
        breakable->AppendVoxels(voxels);
    }

    CreateVoxelCollider(voxels);
}

//=========================================================
// 非同期開始
//=========================================================
void KdVoxelizerComponent::StartAsyncVoxelize()
{
    if (m_running) return;
    m_running = true;
    m_done = false;

    // 背景スレッドで使うモデルとワールド行列（メインスレッドで取っておく）
    std::shared_ptr<KdModel> model;
    KdMatrix ownerWorld = KdMatrix::Identity;
    if (auto owner = GetGameObject())
    {
        if (auto renderer = owner->GetComponent<KdModelRendererComponent>())
        {
            model = renderer->GetSourceModel();
        }
        if (owner->GetTransform())
        {
            ownerWorld = owner->GetTransform()->GetWorldMatrix();
        }
    }

    m_prepared.reset();
    m_future = KdThreadPool::GetInstance().Enqueue([this, model, ownerWorld]() {
        auto voxels = RunVoxelize_Internal();

        // セル分割・グループ別メッシュ生成も背景で済ませる（メインスレッドの負荷を減らす）
        m_prepared = KdBreakableComponent::PrepareVoxels(voxels, model, ownerWorld);
        return voxels;
        });
}

//=========================================================
// RunVoxelize_Internal
// モデル全体のAABBから voxelSize を決めて、ノードごとにボクセル化
//=========================================================
std::vector<Voxel> KdVoxelizerComponent::RunVoxelize_Internal()
{
    std::vector<Voxel> result;

    auto owner = GetGameObject();
    if (!owner) return result;

    auto renderer = owner->GetComponent<KdModelRendererComponent>();
    if (!renderer)
    {
        OutputDebugStringA("[Voxelizer] renderer null\n");
        return result;
    }

    auto model = renderer->GetSourceModel();
    if (!model)
    {
        OutputDebugStringA("[Voxelizer] model null\n");
        return result;
    }

    const KdMatrix& world = owner->GetTransform()->GetWorldMatrix();

    // ============================================================
    // ★ Step1：モデル全体のワールドAABBを計算する
    // ============================================================
    KdVector3 gMin(FLT_MAX, FLT_MAX, FLT_MAX);
    KdVector3 gMax(-FLT_MAX, -FLT_MAX, -FLT_MAX);
    bool anyValidNode = false;

    for (uint32_t meshIdx : model->GetMeshIndices())
    {
        const auto& node = model->GetAllNodes()[meshIdx];
        if (!node.Mesh) continue;

        // ★ 除外パターンチェック（Base/Terrain/Ground など）
        bool skip = false;
        for (auto& pat : m_targetNodePatterns)
        {
            if (node.NodeName.find(pat) != std::string::npos)
            {
                skip = true;
                break;
            }
        }
        if (skip) continue;

        anyValidNode = true;

        KdMatrix nodeWorld = node.Transform.GetWorldMatrix() * world;

        DirectX::BoundingBox box = node.Mesh->GetBoundingBox();
        DirectX::BoundingBox wsBox;
        box.Transform(wsBox, nodeWorld);

        KdVector3 bmin(
            wsBox.Center.x - wsBox.Extents.x,
            wsBox.Center.y - wsBox.Extents.y,
            wsBox.Center.z - wsBox.Extents.z);
        KdVector3 bmax(
            wsBox.Center.x + wsBox.Extents.x,
            wsBox.Center.y + wsBox.Extents.y,
            wsBox.Center.z + wsBox.Extents.z);

        gMin = KdVector3::Min(gMin, bmin);
        gMax = KdVector3::Max(gMax, bmax);

        /* char buf[256];
         sprintf_s(buf, "[Voxelizer] Node='%s' bmin=(%.1f,%.1f,%.1f) bmax=(%.1f,%.1f,%.1f)\n",
             node.NodeName.c_str(),
             bmin.x, bmin.y, bmin.z,
             bmax.x, bmax.y, bmax.z);
         OutputDebugStringA(buf);*/
    }

    /* if (!anyValidNode || gMin.x >= gMax.x)
     {
         OutputDebugStringA("[Voxelizer] 有効なノードなし または AABB異常\n");
         return result;
     }*/

     // ============================================================
     // ★ Step2：voxelSize を決める
     // ============================================================
    KdVector3 mapSize = gMax - gMin;
    float     mapVolume = (mapSize.x * mapSize.y * mapSize.z) / 3;

    float voxelSize = m_voxelSize; // 手動指定値をデフォルトに

    if (m_useAutoVoxelSize && mapVolume > 0.0f && std::isfinite(mapVolume))
    {
        // ★ Playerサイズに応じて目標ボクセル数を増やす
        float playerSizeFactor = 1.0f;
        auto scene = KdFramework::GetInstance().GetScene();
        if (scene)
        {
            auto playerObj = scene->Find("Player");
            if (playerObj)
            {
                KdVector3 scale = playerObj->GetTransform()->GetScale();
                playerSizeFactor = std::max(1.0f,
                    (scale.x + scale.y + scale.z) / 3.0f);
            }
        }

        // 難易度設定（標準の数 × ベース割合 × 倍率）を反映した目標ボクセル数
        const int resolvedTarget = KdGameSettings::Get().ResolveVoxelTarget(m_targetVoxelCount);
        float targetCount = (float)resolvedTarget * playerSizeFactor;
        float calculated = std::cbrt(mapVolume / targetCount);

        if (std::isfinite(calculated) && calculated > 0.01f)
        {
            voxelSize = calculated;
        }
    }

    // ★ activeRange：Map全体をカバーするよう対角線長×倍率
    float activeRange = (gMax - gMin).Length() * m_activeRangeScale;
    float chunkSize = voxelSize * 20.0f;

    // ★ playerPos：activeRangeの判定基準（Map中心をデフォルトに）
    KdVector3 playerPos = (gMin + gMax) * 0.5f;
    {
        auto scene = KdFramework::GetInstance().GetScene();
        if (scene)
        {
            auto playerObj = scene->Find("Player");
            if (playerObj)
            {
                playerPos = playerObj->GetTransform()->GetPosition();
            }
        }
    }

    /* {
         char buf[256];
         sprintf_s(buf,
             "[Voxelizer] voxelSize=%.2f chunkSize=%.2f activeRange=%.2f\n"
             "            playerPos=(%.1f,%.1f,%.1f)\n"
             "            gMin=(%.1f,%.1f,%.1f) gMax=(%.1f,%.1f,%.1f)\n",
             voxelSize, chunkSize, activeRange,
             playerPos.x, playerPos.y, playerPos.z,
             gMin.x, gMin.y, gMin.z,
             gMax.x, gMax.y, gMax.z);
         OutputDebugStringA(buf);
     }*/

     // ============================================================
   // ★ Step3：ノードごとにボクセル化
   // ============================================================

   // ★ 追加: このモデルのマテリアル配列を1回だけ取得しておく
    const auto& materials = renderer->GetMaterials();

    // ★ 追加: マテリアルIndexから実際の色(g_BaseColor)を取得するヘルパー
    //   同じマテリアルを何度も引くのは無駄なので、キャッシュしておく
    std::unordered_map<uint32_t, KdVector4> materialColorCache;
    auto GetMaterialBaseColor = [&materials, &materialColorCache](uint32_t materialIndex) -> KdVector4
        {
            // キャッシュ済みならそれを返す
            auto it = materialColorCache.find(materialIndex);
            if (it != materialColorCache.end())
            {
                return it->second;
            }

            KdVector4 color(1.0f, 1.0f, 1.0f, 1.0f); // ★ フォールバック: 白(不透明)

            if (materialIndex < materials.size() && materials[materialIndex])
            {
                if (auto pass = materials[materialIndex]->GetPass(0))
                {
                    if (pass->m_cBuffer)
                    {
                        pass->m_cBuffer->GetValue("g_BaseColor", color);
                    }
                }
            }

            materialColorCache[materialIndex] = color;
            return color;
        };

    for (uint32_t meshIdx : model->GetMeshIndices())
    {
        const auto& node = model->GetAllNodes()[meshIdx];
        if (!node.Mesh) continue;

        // ★ 除外パターンチェック
        bool skip = false;
        for (auto& pat : m_targetNodePatterns)
        {
            if (node.NodeName.find(pat) != std::string::npos)
            {
                skip = true;
                break;
            }
        }
        if (skip) continue;

        KdMatrix nodeWorld = node.Transform.GetWorldMatrix() * world;

        // ★ このノードのワールドAABBを minPos/maxPos として計算
        DirectX::BoundingBox nodeBox = node.Mesh->GetBoundingBox();
        DirectX::BoundingBox wsNodeBox;
        nodeBox.Transform(wsNodeBox, nodeWorld);

        KdVector3 nodeMin(
            wsNodeBox.Center.x - wsNodeBox.Extents.x,
            wsNodeBox.Center.y - wsNodeBox.Extents.y,
            wsNodeBox.Center.z - wsNodeBox.Extents.z);
        KdVector3 nodeMax(
            wsNodeBox.Center.x + wsNodeBox.Extents.x,
            wsNodeBox.Center.y + wsNodeBox.Extents.y,
            wsNodeBox.Center.z + wsNodeBox.Extents.z);

        int beforeCount = (int)result.size();

        // ★ MeshDataごとにVoxelizeMesh_ChunkedAABB_Rangeを呼ぶ
        for (const auto& mesh : node.Mesh->GetSourceMeshDatas())
        {
            // ★★★ 修正: 固定の黄色プレースホルダーではなく、
            //   このメッシュが実際に使っているマテリアルの本当の色を渡す
            KdVector4 realColor = GetMaterialBaseColor(mesh.MaterialIndex);

            auto voxels = VoxelizeMesh_ChunkedAABB_Range(
                nodeMin,
                nodeMax,
                voxelSize,
                chunkSize,
                playerPos,
                activeRange,
                nodeWorld,
                realColor,           // ★ ここを固定値→実際の色に変更
                mesh.MaterialIndex,
                mesh
            );

            // ★ nodeIndex / nodeName を設定
            for (auto& v : voxels)
            {
                v.nodeIndex = (int)meshIdx;
                v.nodeName = node.NodeName;
            }

            result.insert(result.end(), voxels.begin(), voxels.end());
        }

        /*  {
              char buf[256];
              sprintf_s(buf, "[Voxelizer] Node='%s' added=%d total=%d\n",
                  node.NodeName.c_str(),
                  (int)result.size() - beforeCount,
                  (int)result.size());
              OutputDebugStringA(buf);
          }*/
    }
    // ============================================================
    // ★ Step4：グループ番号を割り当て
    // ============================================================
    AssignGroups(result);

    {
        char buf[128];
        sprintf_s(buf, "[Voxelizer] 完了 総ボクセル数=%d\n", (int)result.size());
        OutputDebugStringA(buf);
    }

    return result;
}

//=========================================================
// SpawnVoxelPiece（元のまま：任意のModelDataから直接生成したい場合用）
//=========================================================
std::shared_ptr<KdGameObject> KdVoxelizerComponent::SpawnVoxelPiece(
    const std::shared_ptr<KdModelData>& modelData,
    const KdMatrix& world)
{
    auto obj = std::make_shared<KdGameObject>();
    obj->SetName("VoxelPiece");
    obj->SetSerializable(false);

    obj->GetTransform()->SetWorldMatrix(world);

    auto model = std::make_shared<KdModel>();
    model->CreateFromModelData(*modelData);

    auto renderer = obj->AddComponent<KdModelRendererComponent>();
    renderer->SetMode(model);

    auto col = obj->AddComponent<KdColliderComponent>();
    auto box = std::make_shared<KdCollisionShapeBox>();
    box->m_width = 1;
    box->m_height = 1;
    box->m_depth = 1;
    col->SetCollisionShape(box);

    auto scene = KdFramework::GetInstance().GetScene();
    obj->SetParent(scene->GetRootObject(), true);
    obj->SetEnable(true);

    return obj;
}


//=========================================================
// ★ VoxelPiece Prefab のJSONロード（キャッシュ付き）
//    GUID未設定の場合は、デフォルトパスから自動登録してGUIDを取得する
//=========================================================
bool KdVoxelizerComponent::LoadVoxelPiecePrefabJson()
{
    if (m_voxelPiecePrefabLoaded) return true;

    // ★ GUID未設定なら、デフォルトパスから自動登録を試みる
    if (m_voxelPiecePrefabGuid.empty())
    {
        std::string base = KdGetDir();
        size_t pos = base.find("x64\\Debug\\");
        if (pos != std::string::npos) base = base.substr(0, pos) + "Application\\";
        std::string fullPath = base + kDefaultVoxelPiecePrefabRelPath;

        // ★ 既に登録済み（メタファイルあり）ならGUIDが返る。無ければ新規メタファイル作成込みで登録される
        std::string guid = KdAssetManager::GetInstance().RegisterAsset(fullPath);
        if (guid.empty())
        {
            char buf[512];
            sprintf_s(buf, "[Voxelizer] VoxelPiece prefabの自動登録に失敗: %s\n", fullPath.c_str());
            OutputDebugStringA(buf);
            return false;
        }

        m_voxelPiecePrefabGuid = guid;
        OutputDebugStringA("[Voxelizer] VoxelPiece prefabを自動登録しました\n");
    }

    const std::string& path = KdAssetManager::GetInstance().GetFilePathWithGuid(m_voxelPiecePrefabGuid);
    if (path.empty())
    {
        OutputDebugStringA("[Voxelizer] VoxelPiece prefabのパスが見つかりません\n");
        return false;
    }

    std::ifstream ifs(path);
    if (!ifs)
    {
        OutputDebugStringA("[Voxelizer] VoxelPiece prefabファイルを開けません\n");
        return false;
    }

    ifs >> m_voxelPiecePrefabJson;
    m_voxelPiecePrefabLoaded = true;
    return true;
}
//=========================================================
// ★ VoxelPiece をPrefabから複製生成
//    アニメーション(Suck等)を持たせたい破片はこちらを使う
//=========================================================
std::shared_ptr<KdGameObject>
KdVoxelizerComponent::InstantiateVoxelPiece(
    const KdVector3& center,
    float size,
    const KdVector4& baseColor,
    bool b)
{
    auto voxelMgr =
        m_voxelManager.lock();

    if (!voxelMgr)
    {
        return nullptr;
    }

    auto obj =
        voxelMgr->AcquireVoxel(baseColor);

    if (!obj)
    {
        return nullptr;
    }

    //------------------------------------------------
    // サイズ補正
    //------------------------------------------------

    size = std::max(size, kMinimumVoxelPieceSize);

    //------------------------------------------------
    // Transform
    //------------------------------------------------

    auto trans =
        obj->GetTransform();
    if (!b)
    {
        if (trans)
        {
            trans->SetPosition(center);

            trans->SetScale(
                {
                    size,
                    size,
                    size
                });
        }
    }
    else
    {
        if (trans)
        {
            trans->SetPosition(center);

            trans->SetScale(
                {
                    0.01f,
                    0.01f,
                    0.01f
                });
        }
    }


    //------------------------------------------------
    // Collider再有効化
    //------------------------------------------------

    if (auto col =
        obj->GetComponent<KdColliderComponent>())
    {
        col->SetEnable(true);
    }



    obj->SetEnable(true);

    return obj;
}

std::shared_ptr<KdGameObject>
KdVoxelizerComponent::InstantiateVoxelPiece(
    const KdVector3& center,
    float size,
    int paletteIndex)
{
    auto voxelMgr = m_voxelManager.lock();
    if (!voxelMgr) return nullptr;

    auto obj = voxelMgr->AcquireVoxel(paletteIndex);
    if (!obj) return nullptr;

    size = std::max(size, kMinimumVoxelPieceSize);
    if (auto trans = obj->GetTransform())
    {
        trans->SetPosition(center);
        trans->SetScale({ size, size, size });
    }
    if (auto col = obj->GetComponent<KdColliderComponent>()) col->SetEnable(true);
    obj->SetEnable(true);
    return obj;
}

//=========================================================
// CreateVoxelObject
//    デバッグ表示・および Prefab未設定時のフォールバック用
//    共有 VoxelCube モデル(m_voxelModel)を使う
//=========================================================
std::shared_ptr<KdGameObject> KdVoxelizerComponent::CreateVoxelObject(
    const KdVector3& center,
    float size,
    const KdVector3& debugColor)
{
    auto obj = std::make_shared<KdGameObject>();
    obj->Initialize("VoxelPiece");
    obj->SetSerializable(false);
    if (size > 3)
    {
        size = 3;
    }
    if (size < 1)
    {
        size = 1;
    }
    KdMatrix world =
        KdMatrix::CreateScale(size) *
        KdMatrix::CreateTranslation(center);
    obj->GetTransform()->SetWorldMatrix(world);

    auto renderer = obj->AddComponent<KdModelRendererComponent>();
    renderer->SetMode(m_voxelModel);
    renderer->InstantiateAllMaterials();   // ★ 先に複製

    KdVector4 baseColor(debugColor.x, debugColor.y, debugColor.z, 1.0f);
    auto& mats = renderer->GetMaterials();
    if (!mats.empty())
    {
        for (auto& m : mats)
        {
            if (!m) continue;
            m->SetOpaque(true);
            m->SetValue(0, "g_BaseColor", baseColor);
            m->SetValue(0, "g_EmissiveColor", KdVector4(baseColor.x * 0.25f, baseColor.y * 0.25f, baseColor.z * 0.25f, 1.0f));
        }
    }

    auto col = obj->AddComponent<KdColliderComponent>();
    auto box = std::make_shared<KdCollisionShapeBox>();
    box->m_width = size;
    box->m_height = size;
    box->m_depth = size;
    box->m_tags = CollisionTags::SuckObject;
    col->SetCollisionShape(box);

    auto scene = KdFramework::GetInstance().GetScene();
    obj->SetParent(scene->GetRootObject(), true);

    obj->SetEnable(true);
    obj->SetSerializable(false);
    auto trans = obj->GetTransform();
    trans->SetScale({ size, size, size });
    return obj;
}


void KdVoxelizerComponent::CreateVoxelCollider(const std::vector<Voxel>& voxels)
{
    if (voxels.empty())
    {
        OutputDebugStringA("[Voxelizer] CreateVoxelCollider skipped (0 voxels)\n");
        return;
    }

    KdVector3 gMin(FLT_MAX, FLT_MAX, FLT_MAX);
    KdVector3 gMax(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    for (auto& v : voxels)
    {
        KdVector3 half(v.size * 0.5f);
        gMin = KdVector3::Min(gMin, v.center - half);
        gMax = KdVector3::Max(gMax, v.center + half);
    }

    KdVector3 center = (gMin + gMax) * 0.5f;
    KdVector3 size = (gMax - gMin);

    auto colliderObj = std::make_shared<KdGameObject>();
    colliderObj->Initialize("VoxelCollider");
    colliderObj->SetSerializable(false);

    colliderObj->GetTransform()->SetWorldMatrix(
        KdMatrix::CreateTranslation(center)
    );

    auto col = colliderObj->AddComponent<KdColliderComponent>();

    auto box = std::make_shared<KdCollisionShapeBox>();
    box->m_width = size.x;
    box->m_height = size.y;
    box->m_depth = size.z;
    box->m_tags = CollisionTags::BreakableObject;

    col->SetCollisionShape(box);

    auto scene = KdFramework::GetInstance().GetScene();
    colliderObj->SetParent(scene->GetRootObject(), true);
    colliderObj->SetEnable(true);
    colliderObj->SetSerializable(false);
}

void KdVoxelizerComponent::CreateVoxelCollider_MeshData(
    const std::vector<Voxel>& voxels,
    const KdMatrix& nodeWorld)
{
    if (voxels.empty()) return;

    KdVector3 gMin(FLT_MAX, FLT_MAX, FLT_MAX);
    KdVector3 gMax(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    for (auto& v : voxels)
    {
        KdVector3 half(v.size * 0.5f);
        gMin = KdVector3::Min(gMin, v.center - half);
        gMax = KdVector3::Max(gMax, v.center + half);
    }

    KdVector3 center = (gMin + gMax) * 0.5f;
    KdVector3 size = (gMax - gMin);

    auto colliderObj = std::make_shared<KdGameObject>();
    colliderObj->Initialize("VoxelCollider");
    colliderObj->SetSerializable(false);

    colliderObj->GetTransform()->SetWorldMatrix(
        KdMatrix::CreateTranslation(center)
    );

    auto col = colliderObj->AddComponent<KdColliderComponent>();

    auto box = std::make_shared<KdCollisionShapeBox>();
    box->m_width = size.x;
    box->m_height = size.y;
    box->m_depth = size.z;
    box->m_tags = CollisionTags::SuckObject;

    col->SetCollisionShape(box);

    auto scene = KdFramework::GetInstance().GetScene();
    colliderObj->SetParent(scene->GetRootObject(), true);
    colliderObj->SetEnable(true);
}

//=========================================================
// AssignGroups
//=========================================================
void KdVoxelizerComponent::AssignGroups(
    std::vector<Voxel>& voxels)
{
    if (voxels.empty())
    {
        return;
    }

    for (int i = 0; i < (int)voxels.size(); ++i)
    {
        voxels[i].groupIndex = i;
    }

#ifdef _DEBUG
    char buf[256];

    sprintf_s(
        buf,
        "[AssignGroups] voxel=%d groups=%d (1Voxel=1Group)\n",
        (int)voxels.size(),
        (int)voxels.size());

    OutputDebugStringA(buf);
#endif
}

//=========================================================
// BuildGroupMeshes（元のまま）
//=========================================================
void KdVoxelizerComponent::BuildGroupMeshes(
    int nodeIdx,
    const std::vector<Voxel>& voxels,
    std::unordered_map<int, KdModelData::MeshData>& outGroupMeshes)
{
    outGroupMeshes.clear();

    for (const auto& v : voxels)
    {
        auto& mesh = outGroupMeshes[v.groupIndex];
        mesh.MaterialIndex = v.materialIndex;
        AddCubeToMesh(mesh, v.center, v.size, v.color);
    }

    for (auto& kv : outGroupMeshes)
    {
        auto& mesh = kv.second;

        const size_t faceCount = mesh.Vertex.PosList.size() / 3;
        mesh.FaceDatas.resize(faceCount);

        for (size_t i = 0; i < faceCount; ++i)
        {
            mesh.FaceDatas[i].Idx[0] = static_cast<uint32_t>(i * 3 + 0);
            mesh.FaceDatas[i].Idx[1] = static_cast<uint32_t>(i * 3 + 1);
            mesh.FaceDatas[i].Idx[2] = static_cast<uint32_t>(i * 3 + 2);
        }
    }
}

//=========================================================
// BuildGroupMeshesFromOriginal（元のまま）
//=========================================================
void KdVoxelizerComponent::BuildGroupMeshesFromOriginal(
    int nodeIdx,
    const std::vector<Voxel>& voxels,
    const std::vector<KdModelData::MeshData>& srcMeshes,
    std::unordered_map<int, KdModelData::MeshData>& outGroupMeshes)
{
    outGroupMeshes.clear();

    if (voxels.empty() || srcMeshes.empty())
    {
        return;
    }

    const float s = voxels[0].size;

    struct VoxelAABB
    {
        KdVector3 min;
        KdVector3 max;
        int groupIndex;
    };

    std::vector<VoxelAABB> voxelAABBs;
    voxelAABBs.reserve(voxels.size());

    const float half = s * 0.5f;

    for (const auto& v : voxels)
    {
        VoxelAABB aabb;

        aabb.min = v.center - KdVector3(half, half, half);
        aabb.max = v.center + KdVector3(half, half, half);
        aabb.groupIndex = v.groupIndex;

        voxelAABBs.push_back(aabb);
    }

    auto owner = GetGameObject();

    KdMatrix nodeWorld = KdMatrix::Identity;

    if (owner)
    {
        auto renderer =
            owner->GetComponent<KdModelRendererComponent>();

        if (renderer)
        {
            auto model = renderer->GetSourceModel();

            if (model)
            {
                const auto& nodes = model->GetAllNodes();

                if (nodeIdx >= 0 &&
                    nodeIdx < (int)nodes.size())
                {
                    nodeWorld =
                        nodes[nodeIdx].Transform.GetWorldMatrix()
                        * owner->GetTransform()->GetWorldMatrix();
                }
            }
        }
    }

    const float kMaxTriExtent = s * 1.5f;

    for (const auto& src : srcMeshes)
    {
        const auto& verts = src.Vertex.PosList;

        for (const auto& face : src.FaceDatas)
        {
            KdVector3 wp0 =
                KdVector3::Transform(
                    verts[face.Idx[0]],
                    nodeWorld);

            KdVector3 wp1 =
                KdVector3::Transform(
                    verts[face.Idx[1]],
                    nodeWorld);

            KdVector3 wp2 =
                KdVector3::Transform(
                    verts[face.Idx[2]],
                    nodeWorld);

            KdVector3 triCenter =
                (wp0 + wp1 + wp2) / 3.0f;

            // 大きすぎる三角形は除外
            KdVector3 triMin =
                KdVector3::Min(
                    wp0,
                    KdVector3::Min(wp1, wp2));

            KdVector3 triMax =
                KdVector3::Max(
                    wp0,
                    KdVector3::Max(wp1, wp2));

            KdVector3 triExtent =
                triMax - triMin;

            if (triExtent.x > kMaxTriExtent ||
                triExtent.y > kMaxTriExtent ||
                triExtent.z > kMaxTriExtent)
            {
                continue;
            }

            int foundGroup = -1;
            float bestOverlapVolume = 0.0f;

            //----------------------------------------------------
            // TriangleAABB と VoxelAABB の重なり量で判定
            //----------------------------------------------------
            for (const auto& aabb : voxelAABBs)
            {
                const float overlapX =
                    std::min(triMax.x, aabb.max.x) -
                    std::max(triMin.x, aabb.min.x);

                if (overlapX <= 0.0f)
                {
                    continue;
                }

                const float overlapY =
                    std::min(triMax.y, aabb.max.y) -
                    std::max(triMin.y, aabb.min.y);

                if (overlapY <= 0.0f)
                {
                    continue;
                }

                const float overlapZ =
                    std::min(triMax.z, aabb.max.z) -
                    std::max(triMin.z, aabb.min.z);

                if (overlapZ <= 0.0f)
                {
                    continue;
                }

                const float overlapVolume =
                    overlapX *
                    overlapY *
                    overlapZ;

                if (overlapVolume > bestOverlapVolume)
                {
                    bestOverlapVolume = overlapVolume;
                    foundGroup = aabb.groupIndex;
                }
            }

            //----------------------------------------------------
            // フォールバック
            //----------------------------------------------------
            if (foundGroup < 0)
            {
                for (const auto& aabb : voxelAABBs)
                {
                    if (
                        triCenter.x >= aabb.min.x &&
                        triCenter.x <= aabb.max.x &&
                        triCenter.y >= aabb.min.y &&
                        triCenter.y <= aabb.max.y &&
                        triCenter.z >= aabb.min.z &&
                        triCenter.z <= aabb.max.z)
                    {
                        foundGroup = aabb.groupIndex;
                        break;
                    }
                }
            }

            //----------------------------------------------------
            // 完全に所属先がなければスキップ
            //----------------------------------------------------
            if (foundGroup < 0)
            {
                continue;
            }


            int key =
                foundGroup * KdBreakableComponent::kGroupKeyStride +
                src.MaterialIndex;

            auto& gm = outGroupMeshes[key];

            gm.MaterialIndex = src.MaterialIndex;

            const bool srcHasNormals =
                !src.Vertex.NormalList.empty();

            const bool srcHasTangents =
                !src.Vertex.TangentList.empty();

            const uint32_t base =
                (uint32_t)gm.Vertex.PosList.size();

            for (int n = 0; n < 3; n++)
            {
                uint32_t srcIdx = face.Idx[n];

                gm.Vertex.PosList.push_back(
                    verts[srcIdx]);

                if (srcHasNormals)
                {
                    gm.Vertex.NormalList.push_back(
                        src.Vertex.NormalList[srcIdx]);
                }

                if (srcHasTangents)
                {
                    gm.Vertex.TangentList.push_back(
                        src.Vertex.TangentList[srcIdx]);
                }

                if (srcIdx < src.Vertex.UVList.size())
                {
                    gm.Vertex.UVList.push_back(
                        src.Vertex.UVList[srcIdx]);
                }
                else
                {
                    gm.Vertex.UVList.push_back(
                        KdVector2(0.0f, 0.0f));
                }

                if (srcIdx < src.Vertex.ColorList.size())
                {
                    gm.Vertex.ColorList.push_back(
                        src.Vertex.ColorList[srcIdx]);
                }
                else
                {
                    gm.Vertex.ColorList.push_back(
                        0xFFFFFFFF);
                }
            }

            KdModelData::FaceData f;

            f.Idx[0] = base + 0;
            f.Idx[1] = base + 1;
            f.Idx[2] = base + 2;

            gm.FaceDatas.push_back(f);
        }
    }
    int maxFaces = 0;
    int maxGroup = -1;

    for (auto& [key, mesh] : outGroupMeshes)
    {
        if ((int)mesh.FaceDatas.size() > maxFaces)
        {
            maxFaces = (int)mesh.FaceDatas.size();
            maxGroup = key;
        }
    }

    char buf[256];

    sprintf_s(
        buf,
        "[MAX] group=%d faces=%d\n",
        maxGroup,
        maxFaces);

    OutputDebugStringA(buf);
    for (const auto& [key, mesh] : outGroupMeshes)
    {
        if (mesh.FaceDatas.size() > 50)
        {
            char buf[256];

            sprintf_s(
                buf,
                "[LargeGroup] key=%d faces=%zu\n",
                key,
                mesh.FaceDatas.size());

            OutputDebugStringA(buf);
        }
    }
}
//=========================================================
// シリアライズ・ImGui 設定
//=========================================================

//---------------------------------------------------------
// Jsonからのデータ読み込み
//---------------------------------------------------------
void KdVoxelizerComponent::Deserialize(const nlohmann::json& jsonData)
{
    KdComponent::Deserialize(jsonData);
    KdJsonUtility::GetValue(jsonData, "TargetNodePatterns", &m_targetNodePatterns);
    KdJsonUtility::GetValue(jsonData, "VoxelPiecePrefabGuid", &m_voxelPiecePrefabGuid);
    KdJsonUtility::GetValue(jsonData, "UseAutoVoxelSize", &m_useAutoVoxelSize);
    // KdJsonUtility::GetValue(jsonData, "TargetVoxelCount", &m_targetVoxelCount);
    KdJsonUtility::GetValue(jsonData, "VoxelSize", &m_voxelSize);
    KdJsonUtility::GetValue(jsonData, "ActiveRangeScale", &m_activeRangeScale);
}

//---------------------------------------------------------
// Jsonへのデータ書き出し
//---------------------------------------------------------
void KdVoxelizerComponent::Serialize(nlohmann::json& outJson) const
{
    KdComponent::Serialize(outJson);
    outJson["TargetNodePatterns"] = m_targetNodePatterns;
    outJson["VoxelPiecePrefabGuid"] = m_voxelPiecePrefabGuid;
    outJson["UseAutoVoxelSize"] = m_useAutoVoxelSize;
    //outJson["TargetVoxelCount"] = m_targetVoxelCount;
    outJson["VoxelSize"] = m_voxelSize;
    outJson["ActiveRangeScale"] = m_activeRangeScale;
}

//---------------------------------------------------------
// ImGuiの表示更新
//---------------------------------------------------------
void KdVoxelizerComponent::Editor_ImGui()
{
    KdComponent::Editor_ImGui();

    if (ImGui::CollapsingHeader(u8"Voxelizer Target Nodes", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Text(u8"対象ノード名パターン（部分一致）");

        // 既存パターン表示
        for (int i = 0; i < m_targetNodePatterns.size(); i++)
        {
            ImGui::PushID(i);

            char buf[128];
            strcpy_s(buf, m_targetNodePatterns[i].c_str());

            if (ImGui::InputText(u8"##pattern", buf, sizeof(buf)))
            {
                m_targetNodePatterns[i] = buf;
            }

            ImGui::SameLine();
            if (ImGui::Button(u8"削除"))
            {
                m_targetNodePatterns.erase(m_targetNodePatterns.begin() + i);
                ImGui::PopID();
                break;
            }

            ImGui::PopID();
        }

        // 新規追加
        static char newPattern[128] = "";
        ImGui::InputText(u8"追加パターン", newPattern, sizeof(newPattern));
        ImGui::SameLine();
        if (ImGui::Button(u8"追加"))
        {
            if (strlen(newPattern) > 0)
            {
                m_targetNodePatterns.push_back(newPattern);
                newPattern[0] = '\0';
            }
        }
    }

    if (ImGui::CollapsingHeader(u8"Voxelizer Params", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox(u8"Use Auto VoxelSize", &m_useAutoVoxelSize);

        if (m_useAutoVoxelSize)
        {
            ImGui::SliderInt(u8"Target Voxel Count", &m_targetVoxelCount, 1, 5000);
        }
        else
        {
            ImGui::SliderFloat(u8"Voxel Size", &m_voxelSize, 10.0f, 50000.0f);
        }

        ImGui::SliderFloat(u8"Active Range Scale", &m_activeRangeScale, 0.5f, 40.0f);
    }

    if (ImGui::CollapsingHeader(u8"VoxelPiece Prefab", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Text(u8"現在のGUID: %s", m_voxelPiecePrefabGuid.empty() ? u8"(未設定)" : m_voxelPiecePrefabGuid.c_str());

        // ★ Asset Managerで選択中のPrefabアセットを割り当てる
        if (ImGui::Button(u8"選択中のアセットを割り当てる"))
        {
            auto selected = KdAssetManager::GetInstance().GetSelectedAsset();
            if (selected && selected->Type == "Prefab")
            {
                m_voxelPiecePrefabGuid = selected->guid;
                m_voxelPiecePrefabLoaded = false; // ★ 変更したのでキャッシュを破棄して再読み込みさせる
            }
        }

        if (ImGui::Button(u8"クリア"))
        {
            m_voxelPiecePrefabGuid.clear();
            m_voxelPiecePrefabLoaded = false;
        }
    }

}