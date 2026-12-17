#pragma once

#include "KdComponent.h"
#include "1_Framework/KdFramework.h"
#include "2_CoreSystem/Utilities/KdVoxelUtility.h"
#include "Editor/KdEditorData.h"
#include <cstdint>
#include <future>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class KdModelRendererComponent;
class KdVoxelizerComponent;
class KdMesh;
class MapSystem;
namespace KdVoxelDebris { struct Shard; }
class KdEditorData;
class Player;

//==========================================================
// ボクセル追加の「重い下ごしらえ」の結果
//   背景スレッドで作る（KdBreakableComponent のメンバには触らない）。
//   メインスレッドでは KdBreakableComponent::AppendPrepared で取り込むだけにする
//==========================================================
struct KdPreparedVoxels
{
	std::map<int, std::vector<Voxel>> byNode;                                  // ノード別ボクセル（グループ割り当て済み）
	std::map<int, std::unordered_map<int, KdModelData::MeshData>> groupMeshes; // ノード別・セル別メッシュ
};

//==========================================================
// 破壊時のヒット情報
//==========================================================
struct BreakHitInfo
{
	KdGameObject* pObj = nullptr;
	KdGameObject* pBreaker = nullptr; // 破壊しようとしている側（UFORingや射出済み破片など）
	int           nodeIndex = -1;
	int           meshDataIndex = -1;
	uint32_t      faceIndex = 0;
	KdVector3     hitPos = {};
	float         distance = FLT_MAX;
};

//==========================================================
//
// 破壊可能コンポーネント
// ボクセル単位の局所破壊・浮遊島の切り離し・破片生成・全破壊を管理する
//
//==========================================================
class KdBreakableComponent : public KdComponent
{
public:
	//=================================================
	// 初期設定・情報登録
	//=================================================
	KdBreakableComponent() {}
	~KdBreakableComponent() {}

	// ボクセル情報をまとめてセットする（空間ハッシュ・生存数もここで構築）
	void SetVoxels(const std::vector<Voxel>& voxels);

	// ボクセル情報を追加する（Voxelizerから呼ばれる）。
	// ここでセル分割（グループ割り当て）とグループ別メッシュ生成まで行う。
	void AppendVoxels(const std::vector<Voxel>& voxels);

	// 背景スレッドで呼べる下ごしらえ（セル分割・グループ別メッシュ生成）。メンバには触らない
	static std::shared_ptr<KdPreparedVoxels> PrepareVoxels(
		const std::vector<Voxel>& voxels,
		const std::shared_ptr<KdModel>& model,
		const KdMatrix& ownerWorld);

	// PrepareVoxels の結果を取り込む（メインスレッド専用。軽い登録処理だけ行う）
	void AppendPrepared(KdPreparedVoxels& prepared);

	const std::vector<Voxel>& GetVoxels() const { return m_voxels; }

	// 自分を生成した Voxelizer を登録する
	void SetVoxelizer(std::shared_ptr<KdVoxelizerComponent> v) { m_voxelizer = std::move(v); }

	//=================================================
	// 破壊
	//=================================================

	// レイヒット位置を含む（最寄りの）セルを破壊する
	void BreakByRayHit(const BreakHitInfo& hit);

	// 指定座標の周辺セルを破壊する
	void BreakVoxelsAround(int nodeIdx, const KdVector3& hitPos, float radius);

	// 旧ロジック: ノードの三角形単位の部分破壊
	void BreakNodePartial(KdModel::Node& node, const BreakHitInfo& hit, float radius);

	// 全破壊（破壊不能ノードは除く）。origin から外側へ、speed(m/秒)の速さで波状に壊れる。
	// speed <= 0 なら距離に関係なく、時間予算の許す限り最速で壊す。
	void StartBreakAll(const KdVector3& origin, float speed = 30.0f);

	// 全破壊を「seconds 秒かけて必ず終わる」ように開始する（波の速さは最遠セルまでの距離から自動計算）。
	void StartBreakAllOverTime(const KdVector3& origin, float seconds);

	void CancelBreakAll();
	bool IsBreakingAll() const { return m_breakAllActive; }

	// 全破壊の進行度 0〜1（UI・演出用）
	float GetBreakAllProgress() const
	{
		return m_breakAllList.empty() ? 1.0f : (float)m_breakAllCursor / (float)m_breakAllList.size();
	}

	// 全破壊（ImGuiボタン用）：オブジェクトの中心から波状に壊す
	void BreakAllVoxels();

	// 全破片削除（ImGuiボタン用）
	void ClearAllPieces();
	void StartAttraction(const KdVector3& hitPos);

	//=================================================
	// 検索
	//=================================================
	int FindNearestVoxelByPoint(const KdVector3& hitPos, int targetNodeIdx) const;
	int FindNearestVoxel(const KdVector3& hitPos, float maxDist) const;
	int FindBrackVoxel(const KdVector3& hitPos) const;           // 破壊済みの最寄り（線形探索）
	int FindHitNode(const std::shared_ptr<KdModel>& model, const KdVector3& hitPos); // 旧ロジック
	int FindHitNodeByVoxel(const KdVector3& hitPos) const;

	bool IsInsideNoBreakNode(const KdVector3& pos) const;
	bool IsNoBreakNode(int nodeIndex) const;

	bool IsPositionVisible(const KdVector3& pos) const;

	//=================================================
	// グループ・面の破壊状態
	//=================================================

	// メッシュグループのキーは「groupIdx * kGroupKeyStride + materialIdx」
	// （KdVoxelGroup::kKeyStride と同じ値）
	static constexpr int kGroupKeyStride = 1000;

	bool HasDestroyedGroup(int nodeIdx) const;
	bool IsGroupDestroyed(int nodeIdx, int groupIdx) const;
	bool IsGroupVisible(int nodeIdx, int key) const
	{
		return !IsGroupDestroyed(nodeIdx, key / kGroupKeyStride);
	}

	const std::unordered_map<int, KdModelData::MeshData>* GetGroupMeshes(int nodeIdx) const;

	void SetNodeMap(const std::unordered_map<int, KdModelData::MeshData>& nodeGroupMeshes, int index);
	const std::unordered_map<int, std::unordered_map<int, KdModelData::MeshData>>& GetNodeMap() const
	{
		return m_nodeGroupMeshes;
	}

	void SetFaceGroupMap(int nodeIdx, int meshDataIdx, std::vector<int> faceGroups);
	bool IsFaceDestroyed(int nodeIdx, int meshDataIdx, uint32_t faceIdx) const;

	// 破壊済み面ビットマップ（O(1)判定）
	void RebuildDestroyedFaceBitmap();
	bool IsFaceDestroyedFast(int nodeIdx, int meshDataIdx, uint32_t faceIdx) const;

	bool IsNodeFullyDestroyed(int nodeIdx) const { return m_fullyDestroyedNodes.count(nodeIdx) > 0; }
	bool IsStatic() const { return m_modifiedNodes.empty(); } // 一度も破壊されていない

	//=================================================
	// 集計
	//=================================================
	int GetVoxelCount() const { return (int)m_voxels.size(); }
	int GetMaxVoxelCount() const { return maxVoxels; }
	int GetCurrentVoxelCount() const { return currentVoxels; }

	// 生存ボクセルのインデックス一覧（nodeIdx < 0 なら全ノード）
	std::vector<int> GetAliveVoxelIndices(int nodeIdx = -1) const;
	// 指定位置の半径内にある生存ボクセル
	std::vector<int> GetAliveVoxelsInRadius(const KdVector3& pos, float radius) const;

	//=================================================
	// 破片生成・コライダー
	//=================================================
	void UpdateMeshCollider();
	void SpawnCubePiece(const KdVector3& pos, float size);
	// maxPieceCountOverride > 0 のとき、1セルから出す吸収できる破片の最大数をその値にする（0なら従来どおり）
	void SpawnGlowingCubePiece(const KdVector3& pos, float size, const KdVector3& baseColor, float emissivePower, int maxPieceCountOverride = 0);

#ifdef _DEBUG
	// 生存しているのにグループ破壊で非表示になっているボクセル（セル単位破壊のため常に空のはず）
	std::vector<int> GetHiddenAliveVoxelIndices(int nodeIdx = -1) const;
	// デバッグ描画（生存=緑、生存だが非表示=赤）
	void DebugDrawAliveVoxels(bool hiddenOnly = false) const;
#endif

	//=================================================
	// コンポーネント基本機能
	//=================================================
	void Start() override;
	void Update() override;
	void LateUpdate() override;
	void HeavyUpdate() override;

	void Deserialize(const nlohmann::json& jsonObj) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;
	void Editor_ImGui() override;

	//=================================================
	// エディタ用パラメータ
	//=================================================
	bool      m_debugColor = false;
	KdVector3 m_debugColorValue = { 1, 0, 0 };

private:
	//=================================================
	// ボクセル空間ハッシュ
	//=================================================
	struct VoxelCellKey
	{
		int x, y, z;
		bool operator==(const VoxelCellKey& o) const { return x == o.x && y == o.y && z == o.z; }
	};
	struct VoxelCellHash
	{
		size_t operator()(const VoxelCellKey& k) const
		{
			size_t h = std::hash<int>()(k.x);
			h ^= std::hash<int>()(k.y) + 0x9e3779b9 + (h << 6) + (h >> 2);
			h ^= std::hash<int>()(k.z) + 0x9e3779b9 + (h << 6) + (h >> 2);
			return h;
		}
	};

	static VoxelCellKey MakeCellKey(const KdVector3& pos, float cellSize);
	void RebuildVoxelGrid();

	// 近傍セル(範囲指定可)の各ボクセルへコールバックを適用する
	template<typename Func>
	void ForEachVoxelInNeighborCells(const KdVector3& pos, int range, Func&& func) const
	{
		if (m_voxelGrid.empty() || m_voxelGridCellSize <= 0.0f) return;

		const VoxelCellKey c = MakeCellKey(pos, m_voxelGridCellSize);
		for (int dz = -range; dz <= range; dz++)
			for (int dy = -range; dy <= range; dy++)
				for (int dx = -range; dx <= range; dx++)
				{
					auto it = m_voxelGrid.find({ c.x + dx, c.y + dy, c.z + dz });
					if (it == m_voxelGrid.end()) continue;

					for (int vi : it->second)
					{
						func(vi, m_voxels[vi]);
					}
				}
	}

	// 空間ハッシュが未構築なら全ボクセルを走査するフォールバック付き
	template<typename Func>
	void ForEachCandidateVoxel(const KdVector3& pos, int range, Func&& func) const
	{
		if (m_voxelGrid.empty() || m_voxelGridCellSize <= 0.0f)
		{
			for (int i = 0; i < (int)m_voxels.size(); ++i) func(i, m_voxels[i]);
			return;
		}
		ForEachVoxelInNeighborCells(pos, range, std::forward<Func>(func));
	}

	//=================================================
	// セル（ボクセルグリッドの1マス = 1グループ）
	//   同じマスにマテリアル違いで複数ボクセルが重なることがあるため、
	//   破壊は常にセル単位で行い、見た目と内部状態を一致させる。
	//=================================================
	struct Cell
	{
		int group = -1;
		int gx = 0, gy = 0, gz = 0;
		bool alive = true;
		std::vector<int> voxels; // m_voxels のインデックス
	};

	struct NodeCells
	{
		std::unordered_map<int, Cell> byGroup;
		std::unordered_map<uint64_t, int> byCoord; // 整数セル座標 → group
		int minGy = 0;                             // 最下段（地面に接する段）
		int aliveCells = 0;
	};

	//=================================================
	// 内部処理
	//=================================================
	std::shared_ptr<KdModelRendererComponent> GetRenderer() const;
	std::shared_ptr<Player> GetPlayer();

	KdVector3 RandomUnitVector() const;
	void SpawnVoxelPieceEffect(const Voxel& voxel, const KdVector3& impulseOrigin, float impulseScale = 1.0f);

	// 全破壊を毎フレーム少しずつ進める（Update から呼ぶ）
	void UpdateBreakAll();

	//=================================================
	// 破片エフェクト（壊れたセルの実メッシュを個別オブジェクトにする）
	//=================================================
	struct DebrisRequest
	{
		Voxel     voxel;               // 壊れたセル（代表ボクセル）
		KdVector3 origin = {};         // 衝撃の中心（破片はここから遠ざかる）
		float     impulseScale = 1.0f;
	};

	// 1セル分の破片を生成。三角形が無い等で作れなければ false
	bool SpawnDebrisForCell(const DebrisRequest& req);
	std::shared_ptr<KdGameObject> CreateDebrisObject(const KdVoxelDebris::Shard& shard);
	// 破片に使うマテリアル（元のマテリアルをそのまま返す）
	std::shared_ptr<KdMaterial> GetDebrisMaterial(uint32_t materialIndex);
	std::function<float(float, float)> MakeGroundFunc();
	// 従来の小立方体による演出（破片を作れないときの代替）
	void SpawnCubeEffect(const Voxel& voxel, const KdVector3& impulseOrigin, float impulseScale);
	// 生成依頼をキューに積み、毎フレーム時間予算の範囲で消化する（重い処理を分散）
	void QueueDebris(const DebrisRequest& req);
	void ProcessDebrisQueue();

	// ノードのボクセルを登録してセル構造を作る（m_voxels へ追記）
	void RegisterNodeVoxels(int nodeIdx, std::vector<Voxel>& nodeVoxels);
	// ノードのグループ別メッシュを作る
	void BuildNodeMeshes(int nodeIdx, const std::vector<Voxel>& nodeVoxels);

	Cell* FindCell(int nodeIdx, int group);

	// 破壊の唯一の入口：セル内の全ボクセルを破壊済みにして状態を更新する
	bool BreakCell(int nodeIdx, int group);

	// ヒット位置を含むセル（無ければ許容距離内で最寄り）を探す。見つからなければ -1
	int FindBreakTargetVoxel(const KdVector3& pos, float margin) const;

	// 浮遊島（地面とつながっていない部分）
	void DetachFloatingIslands(int nodeIdx, const KdVector3& impulseOrigin);
	void DetachCell(int nodeIdx, int group, const KdVector3& impulseOrigin);

	// スコア加算（Score / Player が無ければ何もしない）
	void AddScoreForPiece(float size);

	// フレーム末尾にまとめて処理するリクエスト
	void RequestColliderRebuild() { m_colliderDirty = true; }
	void RequestIslandCheck(int nodeIdx, const KdVector3& impulseOrigin);

	//=================================================
	// メンバ変数
	//=================================================

	// ボクセル
	std::vector<Voxel> m_voxels;
	std::unordered_map<VoxelCellKey, std::vector<int>, VoxelCellHash> m_voxelGrid;
	float m_voxelGridCellSize = 0.0f;

	// 生存数（ボクセル単位）
	int m_aliveVoxelCount = 0;
	int maxVoxels = 0;
	int currentVoxels = 0;
	std::unordered_map<int, int> m_aliveVoxelPerNode;

	// セル
	std::unordered_map<int, NodeCells> m_nodeCells;

	// 破壊状態
	std::unordered_map<int, std::unordered_set<int>> m_destroyedGroups; // ノード→破壊済みグループ
	std::unordered_set<int> m_modifiedNodes;                           // 1個でも破壊されたノード
	std::unordered_set<int> m_fullyDestroyedNodes;
	std::unordered_map<int, std::vector<std::vector<int>>> m_faceToGroup;
	std::unordered_map<int, std::unordered_map<int, std::vector<uint8_t>>> m_destroyedFaceBitmap;

	// グループメッシュ・元データ
	std::unordered_map<int, std::unordered_map<int, KdModelData::MeshData>> m_nodeGroupMeshes;
	std::unordered_map<int, std::vector<KdModelData::MeshData>> m_originalMeshesPerNode;
	std::vector<std::shared_ptr<KdMaterial>> m_originalMaterials;

	// 破壊不能ノード名
	std::unordered_set<std::string> m_noBreakNodeNames;

	// 破片
	std::vector<std::weak_ptr<KdGameObject>> m_spawnedPieces;
	std::shared_ptr<KdVoxelizerComponent> m_voxelizer = nullptr;

	// キャッシュ
	mutable std::weak_ptr<KdModelRendererComponent> m_cachedRenderer;
	mutable std::shared_ptr<KdModel> m_cachedModel;

	// 参照
	KdRefGameObject m_playerObj;
	KdRefGameObject m_scoreObj;

	// 遅延処理フラグ
	std::unordered_set<int> m_dirtyNodes;
	float m_flushTimer = 1.0f; // 描画・島判定・コライダー更新の間引き用
	float m_collapseSoundCooldown = 0.0f; // 崩落音の連打防止
	int m_comboPendingPieces = 0; // このフレームに出た破片数（Updateでコンボ加算に変換する）
	bool m_colliderDirty = false;
	bool m_bitmapDirty = false;
	bool m_islandCheckDirty = false;
	std::unordered_set<int> m_islandCheckNodes;
	KdVector3 m_islandCheckOrigin = {};

	// エディタ用パラメータ
	int   m_divideCount = 8;
	float m_explodePower = 8.0f;
	int   m_subdivideLevel = 4;
	int   m_minDetachedIslandVoxels = 1; // これ未満のセル数の島は切り離さない
	bool  m_enableIslandDetach = true;   // 浮遊島の切り離しを行う
	bool  m_anchorToGround = true;       // ON: 最下段につながっていない部分が崩れる / OFF: 最大の島だけ残す
	// 破片エフェクト
	bool  m_debrisEnable = true;          // 壊れたセルを実メッシュの破片にする
	int   m_debrisShards = 6;             // 1セルを割る数（1〜12）
	float m_debrisThickness = 0.25f;      // 破片の厚み（セルの大きさ比）

	// 破片用の半透明マテリアル（元マテリアルを複製してアルファを設定したもの。透明度が変わったら作り直す）
	float m_debrisSpeedScale = 1.0f;      // 飛び散る速さ（m_explodePower に掛ける）
	float m_debrisLifeTime = 8.0f;        // 破片の寿命（秒）
	std::weak_ptr<MapSystem> m_mapSystem;
	int   m_debrisPoolSize = 100;         // 事前に作っておく破片オブジェクト数（0で無効＝従来どおり都度生成）
	int   m_debrisPoolPerFrame = 8;       // 1フレームに補充する数（起動時のヒッチ防止）
	int   m_debrisMaxLive = 200;          // 同時に存在できる破片数の上限
	float m_debrisBudgetMs = 6.0f;        // 1フレームに破片生成へ使ってよい時間（ms）
	int   m_debrisQueueMax = 1500;        // 生成待ちの上限（超えた分は従来演出）
	std::deque<DebrisRequest> m_debrisQueue;

	float m_hitRangeRatio = 1.0f;        // ヒット位置がセル外のとき、セル半分×この比率まで最寄りセルを許容

	//=================================================
	// 全破壊（波状・分割実行）
	//=================================================
	struct BreakAllEntry { int node; int group; int repVoxel; float dist; };
	std::vector<BreakAllEntry> m_breakAllList;
	size_t    m_breakAllCursor = 0;
	bool      m_breakAllActive = false;
	float     m_breakAllElapsed = 0.0f;
	float     m_breakAllSpeed = 30.0f;     // 波の速さ(m/秒)。0以下で距離制限なし
	KdVector3 m_breakAllOrigin = {};
	float     m_breakAllBudgetMs = 4.0f;   // 1フレームに全破壊へ使ってよい時間
	int       m_breakAllMaxPerFrame = 300; // 1フレームに壊すセル数の上限
	int       m_breakAllPieceStride = 3;   // 吸収できる破片は N セルに1回だけ出す
};