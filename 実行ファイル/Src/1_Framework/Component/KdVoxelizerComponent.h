#pragma once

//=========================================================
//
// ボクセル化管理コンポーネント
// オブジェクトのメッシュをボクセル（立方体群）として分割・構築する機能を持つ
//
//=========================================================
#include "KdComponent.h"
#include "../../2_CoreSystem/nlohmann/KdJsonUtility.h"
#include "../../2_CoreSystem/Graphics/KdAnimationData.h"
#include "../../2_CoreSystem/Graphics/KdMeshLoader.h"
#include "../../2_CoreSystem/Math/KdMath.h"
#include "../../2_CoreSystem/KdObject.h"

#include <memory>
#include <vector>
#include <string>
#include <functional>
#include <future>

class KdModelRendererComponent;
class VoxelManager;
struct Voxel;
struct KdPreparedVoxels;

class KdVoxelizerComponent : public KdComponent
{
public:
    KdVoxelizerComponent() {}
    // 背景スレッドが this を触ったまま解放されないよう、実行中なら終わるのを待つ
    ~KdVoxelizerComponent() { if (m_future.valid()) m_future.wait(); }

    virtual void Awake() override;
    virtual void Start() override;
    virtual void Update() override;

    // ★ 外部からも呼べるボクセル化トリガー
    void RunVoxelize();                        // 同期版（必要なら）
    std::vector<Voxel> RunVoxelize_Internal();  // 非同期タスク用の実処理

    // 既存
    std::shared_ptr<KdGameObject> SpawnVoxelPiece(
        const std::shared_ptr<KdModelData>& voxelModel,
        const KdMatrix& world);

    std::shared_ptr<KdGameObject> CreateVoxelObject(
        const KdVector3& center,
        float size,
        const KdVector3& debugColor);

    void CreateVoxelCollider(const std::vector<Voxel>& voxels);
    void CreateVoxelCollider_MeshData(
        const std::vector<Voxel>& voxels,
        const KdMatrix& nodeWorld);

    void AssignGroups(std::vector<Voxel>& voxels);

    void BuildGroupMeshes(
        int nodeIdx,
        const std::vector<Voxel>& voxels,
        std::unordered_map<int, KdModelData::MeshData>& outGroupMeshes);

    void BuildGroupMeshesFromOriginal(
        int nodeIdx,
        const std::vector<Voxel>& voxels,
        const std::vector<KdModelData::MeshData>& srcMeshes,
        std::unordered_map<int, KdModelData::MeshData>& outGroupMeshes);

    // ★ 非同期開始
    void StartAsyncVoxelize();

    // ★ VoxelCubeプレハブを事前登録する（KdAssetManagerのランタイムプレハブに登録）
    static void RegisterVoxelCubePrefab(const std::string& path = "");


    bool IsInitComponent() const override { return true; }


    //=================================================
    // シリアライズ・ImGui
    //=================================================
    virtual void Editor_ImGui() override;
    virtual void Deserialize(const nlohmann::json& jsonData) override;
    virtual void Serialize(nlohmann::json& outJson) const override;
    // ★ 変更：色そのものではなく、パレット番号を指定して返却する

    // ★ 変更：色を受け取りつつ、実際に使ったパレット番号を呼び出し元へ返す
      // ★ VoxelPiece（アニメーション付き破片）をPrefabから複製生成する

    std::shared_ptr<KdGameObject> InstantiateVoxelPiece(
        const KdVector3& center, float size, const KdVector4& baseColor, bool b = false);

    // 既存の演出コード向け。パレット色を使う場合はこちらを使用する。
    std::shared_ptr<KdGameObject> InstantiateVoxelPiece(
        const KdVector3& center, float size, int paletteIndex);

private:
    std::weak_ptr<VoxelManager> m_voxelManager;



    //=================================================
    // メンバ変数
    //=================================================

    // 構築されたボクセル用のモデルデータ（VoxelCube・共有プレハブ経由で取得）
    std::shared_ptr<KdModel> m_voxelModel;

    // 対象ノードパターン（"Base", "Terrain", "Ground" など）
    std::vector<std::string> m_targetNodePatterns;

    // ★ 非同期ボクセル化タスク
    std::future<std::vector<Voxel>> m_future;

    // ★ 背景スレッドで作った下ごしらえ済みデータ（セル分割・グループ別メッシュ）。future 完了後にメインで読む
    std::shared_ptr<KdPreparedVoxels> m_prepared;

    // ★ 完了フラグ
    bool m_done = false;

    // ★ 実行中フラグ（多重実行防止）
    bool m_running = false;

    //=================================================
    // ★ UI から調整可能なパラメータ
    //=================================================

    // voxelSize を自動計算するかどうか
    bool  m_useAutoVoxelSize = true;

    // 目標ボクセル数（自動計算時）
    int   m_targetVoxelCount = 16;

    // 手動指定時の voxelSize
    float m_voxelSize = 1000.0f;

    // activeRange の倍率（Map対角線長 × この値）
    float m_activeRangeScale = 1.25f;


    //=================================================
    // ★ VoxelPiece（アニメーション付き破片）Prefab関連
    //=================================================

    // エディタで割り当てる VoxelPiece.prefab の GUID
    std::string m_voxelPiecePrefabGuid;

    // 読み込んだ Prefab JSON のキャッシュ（毎回ファイルI/Oしないため）
    nlohmann::json m_voxelPiecePrefabJson;
    bool           m_voxelPiecePrefabLoaded = false;

    bool LoadVoxelPiecePrefabJson();
};