#include "KdBreakableComponent.h"
#include "2_CoreSystem/Utilities/KdVoxelUtility.h"
#include "2_CoreSystem/Utilities/KdVoxelGroup.h"
#include "2_CoreSystem/Utilities/KdVoxelDebris.h"
#include "KdVoxelDebrisComponent.h"
#include "1_Framework/KdPerfProbe.h"
#include "1_Framework/KdFrameGovernor.h"
#include "0_App/Scripts/System/MapSystem.h"
#include <algorithm>
#include <chrono>
#include <queue>
#include <set>
#include "0_App/Scripts/UI/Score.h"
#include "0_App/Scripts/Character/Player.h"


SetClassAssembly(KdBreakableComponent, "Component");

static_assert(KdBreakableComponent::kGroupKeyStride == KdVoxelGroup::kKeyStride, "group key stride mismatch");

//==========================================================
// 定数・ヘルパー
//==========================================================
namespace
{
	// 破片の寿命・速度
	constexpr float kCubePieceLifeTime = 10.0f;
	constexpr float kCubePieceAngularSpeed = 5.0f;

	constexpr float kFragmentLifeTime = 8.0f;
	constexpr float kFragmentAngularSpeed = 90.0f;
	constexpr float kFragmentRandomVelocityFactor = 0.12f;
	constexpr float kFragmentUpwardVelocityFactor = 0.08f;
	constexpr int kEffectSubdivisionPerAxis = 2;

	constexpr int kLegacyPieceColorCount = 50;
	constexpr int kDetachAbsorbPieceMax = 4; // 崩落した1セルから出す吸収できる破片の最大数（崩落は一度に大量に壊れるため少なめ）
	constexpr float kLegacyPieceSizeMinRatio = 0.01f;
	constexpr float kLegacyPieceSizeMaxRatio = 0.1f;
	constexpr float kLegacyPieceSizeFloor = 0.05f;
	constexpr float kLegacyPieceSpeedMin = 0.5f;
	constexpr float kLegacyPieceSpeedMax = 1.5f;
	constexpr float kLegacyPieceAngularMin = 2.0f;
	constexpr float kLegacyPieceAngularMax = 6.0f;
	constexpr float kLegacyPieceLifeMin = 7.5f;
	constexpr float kLegacyPieceLifeMax = 15.0f;

	// スコア
	constexpr int   kScoreRandMin = 1;
	constexpr int   kScoreRandMax = 100;

	// 描画・島判定・コライダー更新をまとめる最短間隔（秒）。連続ヒットで毎フレーム再構築しないための間引き
	constexpr float kFlushInterval = 0.15f; // 再構築（描画メッシュ・コライダー・島判定）をまとめて行う間隔。大きいほど軽いが反映が遅れる

	void DebugLog(const char* fmt, ...)
	{
#ifdef _DEBUG
		char buf[256];
		va_list args;
		va_start(args, fmt);
		vsprintf_s(buf, fmt, args);
		va_end(args);
		OutputDebugStringA(buf);
#else
		(void)fmt;
#endif
	}

	bool GetNodeWorldAABB(const KdModel::Node& node, const KdMatrix& world, KdVector3& outMin, KdVector3& outMax)
	{
		if (!node.Mesh) return false;

		DirectX::BoundingBox wsBox;
		node.Mesh->GetBoundingBox().Transform(wsBox, world);

		outMin = { wsBox.Center.x - wsBox.Extents.x, wsBox.Center.y - wsBox.Extents.y, wsBox.Center.z - wsBox.Extents.z };
		outMax = { wsBox.Center.x + wsBox.Extents.x, wsBox.Center.y + wsBox.Extents.y, wsBox.Center.z + wsBox.Extents.z };
		return true;
	}

	// 点とAABBの距離の2乗（内側なら0）
	float PointToAabbDistSq(const KdVector3& p, const KdVector3& mn, const KdVector3& mx)
	{
		const float dx = std::max({ mn.x - p.x, 0.0f, p.x - mx.x });
		const float dy = std::max({ mn.y - p.y, 0.0f, p.y - mx.y });
		const float dz = std::max({ mn.z - p.z, 0.0f, p.z - mx.z });
		return dx * dx + dy * dy + dz * dz;
	}

	// MeshData の有効な三角形をコライダー用に追加する
	void AppendMeshTriangles(const KdModelData::MeshData& meshData, std::vector<KdCollisionShapeMesh::Triangle>& tris)
	{
		const auto& verts = meshData.Vertex.PosList;
		for (const auto& face : meshData.FaceDatas)
		{
			if (face.Idx[0] >= verts.size() || face.Idx[1] >= verts.size() || face.Idx[2] >= verts.size()) continue;
			tris.push_back({ verts[face.Idx[0]], verts[face.Idx[1]], verts[face.Idx[2]] });
		}
	}

	// 破片に爆散コンポーネントを付けて初期値を設定する
	template<typename PiecePtr>
	auto AttachExplode(const PiecePtr& piece, const KdVector3& velocity, const KdVector3& angularVelocity, float lifeTime)
	{
		auto explode = piece->template AddComponent<KdExplodePieceComponent>();
		explode->m_velocity = velocity;
		explode->m_angularVelocity = angularVelocity;
		explode->m_lifeTime = lifeTime;
		return explode;
	}
}

//==========================================================
// 初期化・ライフサイクル
//==========================================================
std::shared_ptr<KdModelRendererComponent> KdBreakableComponent::GetRenderer() const
{
	if (auto renderer = m_cachedRenderer.lock()) return renderer;

	auto owner = GetGameObject();
	if (!owner) return nullptr;

	auto renderer = owner->GetComponent<KdModelRendererComponent>();
	if (renderer)
	{
		m_cachedRenderer = renderer;
		m_cachedModel = renderer->GetSourceModel();
	}
	return renderer;
}

std::shared_ptr<Player> KdBreakableComponent::GetPlayer()
{
	auto obj = m_playerObj.GetGameObject();
	return obj ? obj->GetComponent<Player>() : nullptr;
}

void KdBreakableComponent::Start()
{
	KdComponent::Start();

	if (auto owner = GetGameObject())
	{
		m_voxelizer = owner->GetComponent<KdVoxelizerComponent>();
	}

	GetRenderer(); // レンダラー/モデルを先にキャッシュ

	m_voxels.clear();
	m_nodeCells.clear();
	m_debrisQueue.clear();
	CancelBreakAll();
	currentVoxels = 0;
	maxVoxels = 0;
	m_noBreakNodeNames = { "Base", "Terrain" };
}

void KdBreakableComponent::Update()
{
	KdComponent::Update();
	currentVoxels = m_aliveVoxelCount;

	UpdateBreakAll(); // 全破壊の進行（コンボ集計より前に回す）

	if (m_collapseSoundCooldown > 0.0f) m_collapseSoundCooldown -= KdTime::GetInstance().GetDeltaTime();

	if (m_comboPendingPieces > 0)
	{
		// 破片 kPiecesPerCombo 個につきコンボ+1（最低1）。1フレームの加算には上限を付ける
		constexpr int kPiecesPerCombo = 3;
		constexpr int kMaxComboPerFrame = 60;
		const int add = std::min(kMaxComboPerFrame, (m_comboPendingPieces + kPiecesPerCombo - 1) / kPiecesPerCombo);
		m_comboPendingPieces = 0;
		if (auto player = GetPlayer())
		{
			for (int i = 0; i < add; ++i) player->AddCombo();
		}
	}
}

void KdBreakableComponent::HeavyUpdate()
{
	currentVoxels = m_aliveVoxelCount;

	if (m_bitmapDirty)
	{
		RebuildDestroyedFaceBitmap();
	}

}

// 遅延させていた処理をフレーム末尾で一括実行する。
// 連続ヒット時に重い再構築（島判定・描画メッシュ・コライダー）が毎フレーム走らないよう、
// kFlushInterval ごとにまとめて行う。
void KdBreakableComponent::LateUpdate()
{
	KdComponent::LateUpdate();

	{
		KD_PERF("Breakable.ProcessDebrisQueue (破片生成)");
		ProcessDebrisQueue();
	} // 破片生成は毎フレーム時間予算内で進める
	if (m_debrisEnable && m_debrisPoolSize > 0) KdVoxelDebrisComponent::PrewarmPool(m_debrisPoolSize, m_debrisPoolPerFrame); // 破片オブジェクトを事前に少しずつ作る

	m_flushTimer += KdTime::GetInstance().GetDeltaTime();
	if (m_flushTimer < kFlushInterval) return;

	const bool pending = m_islandCheckDirty || !m_dirtyNodes.empty() || m_colliderDirty;
	if (!pending) return; // 何も無いときはタイマーを溜めておき、次の破壊で即反映する
	m_flushTimer = 0.0f;

	// 浮遊判定は、影響のあったノードごとに1回だけ
	if (m_islandCheckDirty)
	{
		// DetachFloatingIslands 内で m_islandCheckNodes を触らないようコピーして回す
		const auto nodes = m_islandCheckNodes;
		m_islandCheckNodes.clear();
		m_islandCheckDirty = false;
		for (int nodeIdx : nodes)
		{
			KD_PERF("Breakable.DetachFloatingIslands (島判定)");
			DetachFloatingIslands(nodeIdx, m_islandCheckOrigin);
		}
	}

	if (!m_dirtyNodes.empty())
	{
		if (auto renderer = GetRenderer())
		{
			for (int nodeIdx : m_dirtyNodes) renderer->MarkDrawMeshDirty(nodeIdx);
		}
		m_dirtyNodes.clear();
	}

	if (m_colliderDirty)
	{
		{
			KD_PERF("Breakable.UpdateMeshCollider");
			UpdateMeshCollider();
		}
		m_colliderDirty = false;
	}
}

//==========================================================
// ボクセル登録・空間ハッシュ
//==========================================================
// グループ割り当てを行い、ノードごとに分けて渡す
static void SplitByNode(const std::vector<Voxel>& in, std::map<int, std::vector<Voxel>>& out)
{
	std::vector<Voxel> tmp = in;
	KdVoxelGroup::AssignGroups(tmp); // 整数セル座標とグループ番号（セル単位）を確定
	for (auto& v : tmp) out[v.nodeIndex].push_back(std::move(v));
}

void KdBreakableComponent::RegisterNodeVoxels(int nodeIdx, std::vector<Voxel>& nodeVoxels)
{
	auto& nc = m_nodeCells[nodeIdx];
	nc = NodeCells{};
	nc.minGy = INT_MAX;

	const int base = (int)m_voxels.size();
	for (int i = 0; i < (int)nodeVoxels.size(); ++i)
	{
		const Voxel& v = nodeVoxels[i];

		auto& cell = nc.byGroup[v.groupIndex];
		if (cell.voxels.empty())
		{
			cell.group = v.groupIndex;
			cell.gx = v.gx; cell.gy = v.gy; cell.gz = v.gz;
			nc.byCoord[KdVoxelGroup::PackCell(v.gx, v.gy, v.gz)] = v.groupIndex;
			nc.minGy = std::min(nc.minGy, v.gy);
		}
		cell.voxels.push_back(base + i);

		if (!v.isDestroyed)
		{
			m_aliveVoxelCount++;
			m_aliveVoxelPerNode[v.nodeIndex]++;
		}
	}
	nc.aliveCells = (int)nc.byGroup.size();

	m_voxels.insert(m_voxels.end(), nodeVoxels.begin(), nodeVoxels.end());
	maxVoxels = (int)m_voxels.size();
}

void KdBreakableComponent::SetVoxels(const std::vector<Voxel>& voxels)
{
	CancelBreakAll(); // セル構造を作り直すので、進行中の全破壊リストは無効

	m_voxels.clear();
	m_nodeCells.clear();
	m_aliveVoxelCount = 0;
	m_aliveVoxelPerNode.clear();
	m_destroyedGroups.clear();
	m_modifiedNodes.clear();
	m_fullyDestroyedNodes.clear();

	std::map<int, std::vector<Voxel>> byNode;
	SplitByNode(voxels, byNode);
	for (auto& [nodeIdx, nodeVoxels] : byNode) RegisterNodeVoxels(nodeIdx, nodeVoxels);

	RebuildVoxelGrid();
}

void KdBreakableComponent::BuildNodeMeshes(int nodeIdx, const std::vector<Voxel>& nodeVoxels)
{
	auto owner = GetGameObject();
	auto renderer = GetRenderer();
	auto model = m_cachedModel;
	if (!owner || !renderer || !model) return;

	const auto& nodes = model->GetAllNodes();
	if (nodeIdx < 0 || nodeIdx >= (int)nodes.size() || !nodes[nodeIdx].Mesh) return;

	// ボクセルはワールド座標で作られているため、同じ変換で三角形をセルへ切り分ける
	const KdMatrix nodeWorld = nodes[nodeIdx].Transform.GetWorldMatrix() * owner->GetTransform()->GetWorldMatrix();

	std::unordered_map<int, KdModelData::MeshData> groupMap;
	const int faces = KdVoxelGroup::BuildGroupMeshes(nodeVoxels, nodes[nodeIdx].Mesh->GetSourceMeshDatas(), nodeWorld, groupMap);
	DebugLog("[Breakable] node=%d voxels=%d cells=%d meshes=%d faces=%d\n",
		nodeIdx, (int)nodeVoxels.size(), (int)m_nodeCells[nodeIdx].byGroup.size(), (int)groupMap.size(), faces);

	m_nodeGroupMeshes[nodeIdx] = std::move(groupMap);
	renderer->MarkDrawMeshDirty(nodeIdx);
}

// 背景スレッド用：セル分割とグループ別メッシュ生成（メンバには触らない）
std::shared_ptr<KdPreparedVoxels> KdBreakableComponent::PrepareVoxels(
	const std::vector<Voxel>& voxels,
	const std::shared_ptr<KdModel>& model,
	const KdMatrix& ownerWorld)
{
	auto out = std::make_shared<KdPreparedVoxels>();
	if (voxels.empty()) return out;

	// Voxelizer は全ノード分を1回で渡してくるため、ノードごとに処理する
	SplitByNode(voxels, out->byNode);
	if (!model) return out;

	const auto& nodes = model->GetAllNodes();
	for (auto& [nodeIdx, nodeVoxels] : out->byNode)
	{
		if (nodeIdx < 0 || nodeIdx >= (int)nodes.size() || !nodes[nodeIdx].Mesh) continue;

		// ボクセルはワールド座標で作られているため、同じ変換で三角形をセルへ切り分ける
		const KdMatrix nodeWorld = nodes[nodeIdx].Transform.GetWorldMatrix() * ownerWorld;

		std::unordered_map<int, KdModelData::MeshData> groupMap;
		KdVoxelGroup::BuildGroupMeshes(nodeVoxels, nodes[nodeIdx].Mesh->GetSourceMeshDatas(), nodeWorld, groupMap);
		out->groupMeshes[nodeIdx] = std::move(groupMap);
	}
	return out;
}

// 同期版：その場で下ごしらえして取り込む
void KdBreakableComponent::AppendVoxels(const std::vector<Voxel>& voxels)
{
	if (voxels.empty()) return;

	auto owner = GetGameObject();
	GetRenderer(); // m_cachedModel を用意
	const KdMatrix world = (owner && owner->GetTransform()) ? owner->GetTransform()->GetWorldMatrix() : KdMatrix::Identity;

	auto prepared = PrepareVoxels(voxels, m_cachedModel, world);
	AppendPrepared(*prepared);
}

// メインスレッド：下ごしらえ済みのデータを登録する
void KdBreakableComponent::AppendPrepared(KdPreparedVoxels& prepared)
{
	if (prepared.byNode.empty()) return;

	auto renderer = GetRenderer();
	if (renderer)
	{
		m_originalMaterials = m_cachedModel ? m_cachedModel->GetMaterials() : m_originalMaterials;
	}

	for (auto& [nodeIdx, nodeVoxels] : prepared.byNode)
	{
		if (m_nodeCells.count(nodeIdx) > 0)
		{
			DebugLog("[Breakable] node=%d は登録済みのため無視\n", nodeIdx);
			continue;
		}
		RegisterNodeVoxels(nodeIdx, nodeVoxels);

		auto meshIt = prepared.groupMeshes.find(nodeIdx);
		if (meshIt != prepared.groupMeshes.end() && renderer)
		{
			m_nodeGroupMeshes[nodeIdx] = std::move(meshIt->second);
			renderer->MarkDrawMeshDirty(nodeIdx);
		}
	}

	// 空間ハッシュは即時再構築が必須
	RebuildVoxelGrid();
	RequestColliderRebuild();

	if (auto renderer = GetRenderer())
	{
		renderer->SetBreakableMaterials(renderer->GetMaterials());
	}
}

KdBreakableComponent::VoxelCellKey KdBreakableComponent::MakeCellKey(const KdVector3& pos, float cellSize)
{
	return {
		(int)std::floor(pos.x / cellSize),
		(int)std::floor(pos.y / cellSize),
		(int)std::floor(pos.z / cellSize)
	};
}

void KdBreakableComponent::RebuildVoxelGrid()
{
	m_voxelGrid.clear();
	if (m_voxels.empty()) return;

	m_voxelGridCellSize = m_voxels[0].size;
	if (m_voxelGridCellSize <= 0.0f) m_voxelGridCellSize = 1.0f;

	m_voxelGrid.reserve(m_voxels.size());
	for (int i = 0; i < (int)m_voxels.size(); ++i)
	{
		m_voxelGrid[MakeCellKey(m_voxels[i].center, m_voxelGridCellSize)].push_back(i);
	}
}

//==========================================================
// 破壊状態の問い合わせ
//==========================================================
bool KdBreakableComponent::HasDestroyedGroup(int nodeIdx) const
{
	return m_modifiedNodes.count(nodeIdx) > 0;
}

bool KdBreakableComponent::IsGroupDestroyed(int nodeIdx, int groupIdx) const
{
	auto it = m_destroyedGroups.find(nodeIdx);
	return it != m_destroyedGroups.end() && it->second.count(groupIdx) > 0;
}

const std::unordered_map<int, KdModelData::MeshData>* KdBreakableComponent::GetGroupMeshes(int nodeIdx) const
{
	auto it = m_nodeGroupMeshes.find(nodeIdx);
	return it == m_nodeGroupMeshes.end() ? nullptr : &it->second;
}

void KdBreakableComponent::SetNodeMap(const std::unordered_map<int, KdModelData::MeshData>& nodeGroupMeshes, int index)
{
	m_nodeGroupMeshes[index] = nodeGroupMeshes;

	if (auto renderer = GetRenderer())
	{
		renderer->MarkDrawMeshDirty(index);
	}
}

void KdBreakableComponent::SetFaceGroupMap(int nodeIdx, int meshDataIdx, std::vector<int> faceGroups)
{
	auto& nodeMap = m_faceToGroup[nodeIdx];
	if ((int)nodeMap.size() <= meshDataIdx)
	{
		nodeMap.resize(meshDataIdx + 1);
	}
	nodeMap[meshDataIdx] = std::move(faceGroups);
}

bool KdBreakableComponent::IsFaceDestroyed(int nodeIdx, int meshDataIdx, uint32_t faceIdx) const
{
	auto itNode = m_faceToGroup.find(nodeIdx);
	if (itNode == m_faceToGroup.end()) return false; // 対応表が無いノードは常に当たる

	if (meshDataIdx < 0 || meshDataIdx >= (int)itNode->second.size()) return false;

	const auto& faces = itNode->second[meshDataIdx];
	if (faceIdx >= faces.size()) return false;

	const int groupIdx = faces[faceIdx];
	if (groupIdx < 0) return false; // グループ未割当の面は常に当たる

	return IsGroupDestroyed(nodeIdx, groupIdx);
}

bool KdBreakableComponent::IsFaceDestroyedFast(int nodeIdx, int meshDataIdx, uint32_t faceIdx) const
{
	auto itNode = m_destroyedFaceBitmap.find(nodeIdx);
	if (itNode == m_destroyedFaceBitmap.end()) return false;

	auto itMesh = itNode->second.find(meshDataIdx);
	if (itMesh == itNode->second.end()) return false;

	const auto& bits = itMesh->second;
	return faceIdx < bits.size() && bits[faceIdx];
}

void KdBreakableComponent::RebuildDestroyedFaceBitmap()
{
	m_destroyedFaceBitmap.clear();

	// 面→グループの対応表と破壊済みグループを突き合わせる
	for (const auto& [nodeIdx, meshVec] : m_faceToGroup)
	{
		auto& nodeBitmap = m_destroyedFaceBitmap[nodeIdx];

		for (int meshDataIdx = 0; meshDataIdx < (int)meshVec.size(); meshDataIdx++)
		{
			const auto& faceGroups = meshVec[meshDataIdx];
			auto& bits = nodeBitmap[meshDataIdx];
			bits.assign(faceGroups.size(), 0);

			for (size_t faceIdx = 0; faceIdx < faceGroups.size(); faceIdx++)
			{
				const int groupIdx = faceGroups[faceIdx];
				if (groupIdx >= 0 && IsGroupDestroyed(nodeIdx, groupIdx))
				{
					bits[faceIdx] = 1;
				}
			}
		}
	}

	m_bitmapDirty = false;
}

bool KdBreakableComponent::IsPositionVisible(const KdVector3& pos) const
{
	const int nodeIdx = FindHitNodeByVoxel(pos);
	if (nodeIdx < 0) return false; // 周辺が消えている

	const int voxelIdx = FindNearestVoxelByPoint(pos, nodeIdx);
	return voxelIdx >= 0 && voxelIdx < (int)m_voxels.size();
}

//==========================================================
// ボクセル検索
//==========================================================
int KdBreakableComponent::FindNearestVoxelByPoint(const KdVector3& hitPos, int targetNodeIdx) const
{
	int nearest = -1;
	float minDist = FLT_MAX;

	ForEachCandidateVoxel(hitPos, 1, [&](int vi, const Voxel& v)
		{
			if (v.isDestroyed || v.nodeIndex != targetNodeIdx) return;

			const float d = (v.center - hitPos).LengthSquared();
			if (d < minDist) { minDist = d; nearest = vi; }
		});

	return nearest;
}

int KdBreakableComponent::FindNearestVoxel(const KdVector3& hitPos, float maxDist) const
{
	int nearest = -1;
	float minDist = FLT_MAX;

	ForEachCandidateVoxel(hitPos, 1, [&](int vi, const Voxel& v)
		{
			if (v.isDestroyed) return;

			const float d = (v.center - hitPos).LengthSquared();
			if (d < minDist) { minDist = d; nearest = vi; }
		});

	return (nearest >= 0 && minDist <= maxDist * maxDist) ? nearest : -1;
}

int KdBreakableComponent::FindHitNodeByVoxel(const KdVector3& hitPos) const
{
	int bestNode = -1;
	float best = FLT_MAX;

	ForEachCandidateVoxel(hitPos, 1, [&](int, const Voxel& v)
		{
			if (v.isDestroyed) return;

			const float d = (v.center - hitPos).LengthSquared();
			if (d < best) { best = d; bestNode = v.nodeIndex; }
		});

	return bestNode;
}

// 破壊済みボクセルの検索は頻度が低いため線形探索のまま
int KdBreakableComponent::FindBrackVoxel(const KdVector3& hitPos) const
{
	int nearest = -1;
	float minDist = FLT_MAX;

	for (int i = 0; i < (int)m_voxels.size(); ++i)
	{
		const auto& v = m_voxels[i];
		if (!v.isDestroyed) continue;

		const float d = (v.center - hitPos).LengthSquared();
		if (d < minDist) { minDist = d; nearest = i; }
	}
	return nearest;
}

std::vector<int> KdBreakableComponent::GetAliveVoxelIndices(int nodeIdx) const
{
	std::vector<int> result;
	for (int i = 0; i < (int)m_voxels.size(); ++i)
	{
		const auto& v = m_voxels[i];
		if (v.isDestroyed) continue;
		if (nodeIdx >= 0 && v.nodeIndex != nodeIdx) continue;
		result.push_back(i);
	}
	return result;
}

std::vector<int> KdBreakableComponent::GetAliveVoxelsInRadius(const KdVector3& pos, float radius) const
{
	std::vector<int> result;
	const float r2 = radius * radius;
	const int range = m_voxelGridCellSize > 0.0f ? (int)std::ceil(radius / m_voxelGridCellSize) + 1 : 1;

	ForEachCandidateVoxel(pos, range, [&](int vi, const Voxel& v)
		{
			if (!v.isDestroyed && (v.center - pos).LengthSquared() < r2) result.push_back(vi);
		});

	return result;
}

//==========================================================
// 破壊不能ノード
//==========================================================
bool KdBreakableComponent::IsInsideNoBreakNode(const KdVector3& pos) const
{
	auto owner = GetGameObject();
	if (!owner || !GetRenderer() || !m_cachedModel) return false;

	const auto& nodes = m_cachedModel->GetAllNodes();
	const auto& world = owner->GetTransform()->GetWorldMatrix();

	for (uint32_t idx : m_cachedModel->GetMeshIndices())
	{
		const auto& node = nodes[idx];
		if (m_noBreakNodeNames.count(node.NodeName) == 0) continue;

		KdVector3 minP, maxP;
		if (!GetNodeWorldAABB(node, world, minP, maxP)) continue;

		if (pos.x >= minP.x && pos.x <= maxP.x &&
			pos.y >= minP.y && pos.y <= maxP.y &&
			pos.z >= minP.z && pos.z <= maxP.z)
		{
			return true;
		}
	}
	return false;
}

bool KdBreakableComponent::IsNoBreakNode(int nodeIndex) const
{
	if (!GetRenderer() || !m_cachedModel) return false;

	const auto& nodes = m_cachedModel->GetAllNodes();
	if (nodeIndex < 0 || nodeIndex >= (int)nodes.size()) return false;

	const std::string& name = nodes[nodeIndex].NodeName;
	for (const auto& nb : m_noBreakNodeNames)
	{
		if (name.find(nb) != std::string::npos) return true;
	}
	return false;
}

//==========================================================
// 破壊処理
//==========================================================
KdBreakableComponent::Cell* KdBreakableComponent::FindCell(int nodeIdx, int group)
{
	auto itNode = m_nodeCells.find(nodeIdx);
	if (itNode == m_nodeCells.end()) return nullptr;

	auto it = itNode->second.byGroup.find(group);
	return it == itNode->second.byGroup.end() ? nullptr : &it->second;
}

// 破壊の唯一の入口。
// セル内の全ボクセルを同時に破壊済みにするので、「生存だが非表示」は発生しない。
bool KdBreakableComponent::BreakCell(int nodeIdx, int group)
{
	Cell* cell = FindCell(nodeIdx, group);
	if (!cell || !cell->alive) return false;

	cell->alive = false;

	for (int vi : cell->voxels)
	{
		Voxel& v = m_voxels[vi];
		if (v.isDestroyed) continue;

		v.isDestroyed = true;
		if (m_aliveVoxelCount > 0) m_aliveVoxelCount--;

		auto it = m_aliveVoxelPerNode.find(nodeIdx);
		if (it != m_aliveVoxelPerNode.end() && --it->second <= 0)
		{
			m_fullyDestroyedNodes.insert(nodeIdx);
		}
	}

	m_nodeCells[nodeIdx].aliveCells--;
	m_destroyedGroups[nodeIdx].insert(group);

	// kStaticGroup は「どのボクセルにも属さない面」を入れる常時表示のグループ。
	// 最初の破壊でこれを消すと、当たっていない部分まで一緒に消える（表示も当たり判定も）。
	// そのため、このノードのボクセルが全て壊れた時だけ消す。
	if (m_fullyDestroyedNodes.count(nodeIdx) > 0)
	{
		// グループキーは group * kGroupKeyStride + materialIndex なので、
		// ノードのメッシュ群に static group が存在する場合だけ破壊状態にする。
		auto meshIt = m_nodeGroupMeshes.find(nodeIdx);
		if (meshIt != m_nodeGroupMeshes.end())
		{
			for (const auto& [key, mesh] : meshIt->second)
			{
				if (key / kGroupKeyStride == KdVoxelGroup::kStaticGroup)
				{
					m_destroyedGroups[nodeIdx].insert(KdVoxelGroup::kStaticGroup);
					break;
				}
			}
		}
	}

	m_modifiedNodes.insert(nodeIdx);
	m_dirtyNodes.insert(nodeIdx);
	m_bitmapDirty = true;
	RequestColliderRebuild();
	return true;
}

void KdBreakableComponent::RequestIslandCheck(int nodeIdx, const KdVector3& impulseOrigin)
{
	if (!m_enableIslandDetach) return;
	if (m_breakAllActive) return; // 全破壊中は全部壊れるので島判定は不要

	m_islandCheckDirty = true;
	m_islandCheckNodes.insert(nodeIdx);
	m_islandCheckOrigin = impulseOrigin; // 最後のヒット位置を代表として使う
}

// ヒット位置を含むセルの生存ボクセルを返す。
// セル外なら、AABBまでの距離が margin 以内で最も近いものを返す（同距離なら中心が近い方）。
int KdBreakableComponent::FindBreakTargetVoxel(const KdVector3& pos, float margin) const
{
	int best = -1;
	float bestD = FLT_MAX, bestC = FLT_MAX;
	const float m2 = margin * margin;
	const int range = m_voxelGridCellSize > 0.0f ? (int)std::ceil(margin / m_voxelGridCellSize + 0.5f) : 1;

	ForEachCandidateVoxel(pos, range, [&](int vi, const Voxel& v)
		{
			if (v.isDestroyed) return;

			KdVector3 mn, mx;
			KdVoxelGroup::GetVoxelBounds(v, mn, mx);

			const float d = PointToAabbDistSq(pos, mn, mx);
			if (d > m2) return;

			const float c = (v.center - pos).LengthSquared();
			if (d < bestD || (d == bestD && c < bestC)) { bestD = d; bestC = c; best = vi; }
		});

	return best;
}

void KdBreakableComponent::BreakByRayHit(const BreakHitInfo& hit)
{
	if (m_voxels.empty()) return;

	const float margin = m_voxels[0].size * 0.5f * m_hitRangeRatio;
	const int idx = FindBreakTargetVoxel(hit.hitPos, margin);
	if (idx < 0) return;

	// BreakCell 内で状態が変わるため、必要な値を先に控える
	const int nodeIdx = m_voxels[idx].nodeIndex;
	const int group = m_voxels[idx].groupIndex;
	const Voxel brokenVoxel = m_voxels[idx];

	if (IsNoBreakNode(nodeIdx)) return;
	if (!BreakCell(nodeIdx, group)) return;

	// 通常のヒット破壊だけ通知する。連続ヒットは CameraZoon 側で間引く


	SpawnVoxelPieceEffect(brokenVoxel, hit.hitPos);
	SpawnGlowingCubePiece(
		brokenVoxel.center,
		brokenVoxel.size,
		KdVector3(
			brokenVoxel.color.x,
			brokenVoxel.color.y,
			brokenVoxel.color.z),
		2.0f);

	RequestIslandCheck(nodeIdx, hit.hitPos);
}
void KdBreakableComponent::BreakVoxelsAround(int nodeIdx, const KdVector3& hitPos, float radius)
{
	const float r2 = radius * radius;
	const int range = m_voxelGridCellSize > 0.0f ? (int)std::ceil(radius / m_voxelGridCellSize) + 1 : 1;

	// 範囲内のセルを先に集めてから壊す（走査中に状態を変えない）
	std::vector<int> targets;
	std::unordered_set<int> seen;
	ForEachCandidateVoxel(hitPos, range, [&](int vi, const Voxel& v)
		{
			if (v.nodeIndex != nodeIdx || v.isDestroyed) return;

			KdVector3 mn, mx;
			KdVoxelGroup::GetVoxelBounds(v, mn, mx);
			if (PointToAabbDistSq(hitPos, mn, mx) < r2 && seen.insert(v.groupIndex).second) targets.push_back(vi);
		});

	for (int vi : targets)
	{
		const Voxel brokenVoxel = m_voxels[vi];
		if (BreakCell(nodeIdx, brokenVoxel.groupIndex))
		{
			SpawnVoxelPieceEffect(brokenVoxel, hitPos);
			SpawnCubePiece(brokenVoxel.center, brokenVoxel.size);
		}
	}

	if (!targets.empty()) RequestIslandCheck(nodeIdx, hitPos);
}

//==========================================================
// 全破壊（起点から波状に、時間予算内で少しずつ）
//==========================================================
// ImGuiボタン用：オブジェクトの中心から、距離制限なしで最速に壊す
void KdBreakableComponent::BreakAllVoxels()
{
	DebugLog("BreakAllVoxels: %d voxels\n", (int)m_voxels.size());

	KdVector3 origin = {};
	if (auto owner = GetGameObject()) origin = owner->GetTransform()->GetPosition();
	StartBreakAll(origin, 0.0f);
}

void KdBreakableComponent::StartBreakAll(const KdVector3& origin, float speed)
{
	m_breakAllList.clear();
	m_breakAllCursor = 0;
	m_breakAllElapsed = 0.0f;
	m_breakAllOrigin = origin;
	m_breakAllSpeed = speed;

	for (const auto& [nodeIdx, nc] : m_nodeCells)
	{
		if (IsNoBreakNode(nodeIdx)) continue; // 地面など破壊不能ノードは除外

		for (const auto& [group, cell] : nc.byGroup)
		{
			if (!cell.alive || cell.voxels.empty()) continue;

			const int rep = cell.voxels.front();
			m_breakAllList.push_back({ nodeIdx, group, rep, (m_voxels[rep].center - origin).Length() });
		}
	}

	// 起点に近い順に並べる（波が広がるように壊れる）
	std::sort(m_breakAllList.begin(), m_breakAllList.end(),
		[](const BreakAllEntry& a, const BreakAllEntry& b) { return a.dist < b.dist; });

	m_breakAllActive = !m_breakAllList.empty();
}

void KdBreakableComponent::StartBreakAllOverTime(const KdVector3& origin, float seconds)
{
	StartBreakAll(origin, 0.0f);
	if (!m_breakAllActive) return;

	// 最遠のセルに seconds 秒で届く速さにする
	const float maxDist = m_breakAllList.back().dist;
	m_breakAllSpeed = (maxDist > 0.0f) ? maxDist / std::max(seconds, 0.1f) : 0.0f;
}

void KdBreakableComponent::CancelBreakAll()
{
	m_breakAllActive = false;
	m_breakAllList.clear();
	m_breakAllCursor = 0;
}

void KdBreakableComponent::UpdateBreakAll()
{
	if (!m_breakAllActive) return;

	m_breakAllElapsed += KdTime::GetInstance().GetDeltaTime();
	const float reach = (m_breakAllSpeed > 0.0f) ? m_breakAllElapsed * m_breakAllSpeed : FLT_MAX;

	using Clock = std::chrono::steady_clock;
	const auto start = Clock::now();

	int brokenThisFrame = 0;
	while (m_breakAllCursor < m_breakAllList.size())
	{
		const BreakAllEntry e = m_breakAllList[m_breakAllCursor];
		if (e.dist > reach) break; // 波がまだ届いていない

		++m_breakAllCursor;

		// BreakCell 後は参照できなくなるため先にコピー
		const Voxel rep = m_voxels[e.repVoxel];
		if (!BreakCell(e.node, e.group)) continue; // 既に壊れていた（プレイヤーが壊した等）

		// 破片キューが混雑していたら、重い従来演出に落ちないようスコアだけ加算する
		if ((int)m_debrisQueue.size() >= m_debrisQueueMax * 8 / 10) AddScoreForPiece(rep.size);
		else SpawnVoxelPieceEffect(rep, m_breakAllOrigin);

		// 吸収できる破片は間引いて出す（全セルで出すと数千個になる）
		if (m_breakAllPieceStride <= 1 || (m_breakAllCursor % m_breakAllPieceStride) == 0)
		{
			SpawnGlowingCubePiece(rep.center, rep.size, KdVector3(rep.color.x, rep.color.y, rep.color.z), 2.0f, 1);
		}

		if (++brokenThisFrame >= m_breakAllMaxPerFrame) break;

		const float ms = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
		if (ms >= m_breakAllBudgetMs) break;
	}

	if (m_breakAllCursor >= m_breakAllList.size())
	{
		CancelBreakAll();
		if (auto player = GetPlayer()) player->PlaySE("Collapse");
	}
}

//==========================================================
// 浮遊島の切り離し
//==========================================================
void KdBreakableComponent::DetachCell(int nodeIdx, int group, const KdVector3& impulseOrigin)
{
	const Cell* cell = FindCell(nodeIdx, group);
	if (!cell || !cell->alive || cell->voxels.empty()) return;

	// BreakCell 後は参照できなくなるため先に控える
	const Voxel rep = m_voxels[cell->voxels.front()];

	if (!BreakCell(nodeIdx, group)) return;
	SpawnVoxelPieceEffect(rep, impulseOrigin, 0.65f);

	// 崩落でも吸収できる破片を出す。
	// 以前は撃って壊したときだけ出ていたため、崩落した建物からは見た目の破片しか出ず、
	// 「吸い込める破片が出てこない」ことがあった
	SpawnGlowingCubePiece(
		rep.center,
		rep.size,
		KdVector3(rep.color.x, rep.color.y, rep.color.z),
		2.0f,
		kDetachAbsorbPieceMax);
}

// セル単位の連結成分（26近傍）を調べ、地面（最下段）とつながっていない島を切り離す。
// m_anchorToGround が OFF のときは最大の島だけを残す。
void KdBreakableComponent::DetachFloatingIslands(int nodeIdx, const KdVector3& impulseOrigin)
{
	auto itNode = m_nodeCells.find(nodeIdx);
	if (itNode == m_nodeCells.end() || itNode->second.aliveCells <= 0) return;
	const NodeCells& nc = itNode->second;

	struct Island { std::vector<int> groups; bool anchored = false; };
	std::vector<Island> islands;
	std::unordered_set<int> visited;

	for (const auto& [startGroup, startCell] : nc.byGroup)
	{
		if (!startCell.alive || !visited.insert(startGroup).second) continue;

		Island island;
		std::queue<int> queue;
		queue.push(startGroup);

		while (!queue.empty())
		{
			const int g = queue.front();
			queue.pop();

			const Cell& c = nc.byGroup.at(g);
			island.groups.push_back(g);
			if (c.gy <= nc.minGy) island.anchored = true;

			for (int dz = -1; dz <= 1; dz++)
				for (int dy = -1; dy <= 1; dy++)
					for (int dx = -1; dx <= 1; dx++)
					{
						if (dx == 0 && dy == 0 && dz == 0) continue;

						const auto it = nc.byCoord.find(KdVoxelGroup::PackCell(c.gx + dx, c.gy + dy, c.gz + dz));
						if (it == nc.byCoord.end()) continue;

						const int ng = it->second;
						if (!nc.byGroup.at(ng).alive) continue;
						if (!visited.insert(ng).second) continue;
						queue.push(ng);
					}
		}
		islands.push_back(std::move(island));
	}
	if (islands.size() <= 1 && (islands.empty() || islands[0].anchored || !m_anchorToGround)) return;

	// 残す島を決める
	std::vector<bool> keep(islands.size(), false);
	if (m_anchorToGround)
	{
		// 最下段(minGy)は登録時の最下段なので、土台を壊されると anchored な島が無くなる。
		// その場合は残り全部が宙に浮いているので、全て切り離す（keep は全て false のまま）
		for (size_t i = 0; i < islands.size(); ++i) keep[i] = islands[i].anchored;
	}
	else
	{
		size_t best = 0;
		for (size_t i = 1; i < islands.size(); ++i) if (islands[i].groups.size() > islands[best].groups.size()) best = i;
		keep[best] = true;
	}

	int detachedCells = 0;
	for (size_t i = 0; i < islands.size(); ++i)
	{
		if (keep[i]) continue;
		if ((int)islands[i].groups.size() < m_minDetachedIslandVoxels) continue;

		for (int g : islands[i].groups) DetachCell(nodeIdx, g, impulseOrigin);
		detachedCells += (int)islands[i].groups.size();
	}

	// ある程度まとまった塊が崩れ落ちた時だけ崩落音を鳴らす（小さな欠けでは鳴らさない）
	constexpr int   kCollapseSoundMinCells = 12;
	constexpr float kCollapseSoundInterval = 0.8f;
	if (detachedCells >= kCollapseSoundMinCells && m_collapseSoundCooldown <= 0.0f)
	{
		if (auto player = GetPlayer()) player->PlaySE("Collapse");
		m_collapseSoundCooldown = kCollapseSoundInterval;
	}
}

//==========================================================
// コライダー
//==========================================================
void KdBreakableComponent::UpdateMeshCollider()
{
	auto owner = GetGameObject();
	if (!owner || !m_cachedModel) return;

	auto col = owner->GetComponent<KdColliderComponent>();
	if (!col) return;

	auto shape = std::dynamic_pointer_cast<KdCollisionShapeMesh>(col->GetCollisionShape());
	if (!shape) return;

	std::vector<KdCollisionShapeMesh::Triangle> tris;

	for (const auto& n : m_cachedModel->GetAllNodes())
	{
		if (!n.Mesh) continue;

		const auto* groupMap = GetGroupMeshes(n.NodeIndex);
		if (groupMap && !groupMap->empty())
		{
			// 破壊されていないグループのみ
			for (const auto& [key, meshData] : *groupMap)
			{
				if (IsGroupVisible(n.NodeIndex, key)) AppendMeshTriangles(meshData, tris);
			}
		}
		else
		{
			for (const auto& meshData : n.Mesh->GetSourceMeshDatas())
			{
				AppendMeshTriangles(meshData, tris);
			}
		}
	}

	shape->SetMeshTriangles(tris);
	shape->UpdateWorldAABB(owner->GetTransform()->GetWorldMatrix());
}

//==========================================================
// 破片生成
//==========================================================
KdVector3 KdBreakableComponent::RandomUnitVector() const
{
	KdVector3 v(KdRandom::GetFloat(-200, 200), KdRandom::GetFloat(50, 300), KdRandom::GetFloat(-200, 200));
	if (v.LengthSquared() < 0.0001f) return KdVector3(0, 50, 0);

	v.Normalize();
	return v;
}

void KdBreakableComponent::SpawnCubePiece(const KdVector3& pos, float size)
{
	if (!m_voxelizer) return;

	auto piece = m_voxelizer->CreateVoxelObject(pos, size, m_debugColorValue);
	if (!piece) return;

	AttachExplode(piece, RandomUnitVector() * m_explodePower, RandomUnitVector() * kCubePieceAngularSpeed, kCubePieceLifeTime);
}

// 壊れたセルを個別オブジェクトの破片として飛ばす。
// 実メッシュの破片を作れない場合（無効設定・三角形なし）は従来の小立方体にする。
void KdBreakableComponent::SpawnVoxelPieceEffect(
	const Voxel& voxel,
	const KdVector3& impulseOrigin,
	float impulseScale)
{
	AddScoreForPiece(voxel.size);

	DebrisRequest req;
	req.voxel = voxel;
	req.origin = impulseOrigin;
	req.impulseScale = impulseScale;

	QueueDebris(req); // 無効時・混雑時は QueueDebris が従来演出へ切り替える
}

//==========================================================
// 破片エフェクト
//   壊れたセルの実メッシュ（外壁の一部）をボロノイ状に割り、厚みを付けた個別オブジェクトにする。
//==========================================================
std::function<float(float, float)> KdBreakableComponent::MakeGroundFunc()
{
	auto map = m_mapSystem.lock();
	if (!map)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		auto mapObj = scene ? scene->Find("Map") : nullptr;
		if (mapObj) map = mapObj->GetComponent<MapSystem>();
		m_mapSystem = map;
	}
	if (!map) return {};

	// 破片1個ごとにコピーされるので、弱参照だけ持たせる
	return [weak = std::weak_ptr<MapSystem>(map)](float x, float z) -> float
		{
			auto m = weak.lock();
			if (!m) return -1.0e9f;
			float h = m->GetGroundHeight(x, z);
			if (m->HasRoad()) h = std::max(h, m->GetRoadHeight());
			return h;
		};
}

std::shared_ptr<KdMaterial> KdBreakableComponent::GetDebrisMaterial(uint32_t materialIndex)
{
	if (materialIndex >= m_originalMaterials.size()) return nullptr;
	const auto& original = m_originalMaterials[materialIndex];
	if (!original) return nullptr;

	return original; // 破片は元のマテリアルのまま（半透明にしない）
}

std::shared_ptr<KdGameObject> KdBreakableComponent::CreateDebrisObject(const KdVoxelDebris::Shard& shard)
{
	// この破片が使うマテリアルだけに詰め直す（SetMode が全マテリアルを複製するため、数を最小にする）
	std::vector<KdModelData::MeshData> meshes;
	std::vector<std::shared_ptr<KdMaterial>> materials;
	std::unordered_map<uint32_t, uint32_t> remap;

	for (const auto& src : shard.meshes)
	{
		if (src.FaceDatas.empty()) continue;
		if (src.MaterialIndex >= m_originalMaterials.size() || !m_originalMaterials[src.MaterialIndex]) continue;

		auto it = remap.find(src.MaterialIndex);
		if (it == remap.end())
		{
			it = remap.emplace(src.MaterialIndex, (uint32_t)materials.size()).first;
			materials.push_back(GetDebrisMaterial(src.MaterialIndex));
		}
		meshes.push_back(src);
		meshes.back().MaterialIndex = it->second;
	}
	if (meshes.empty()) return nullptr;

	auto mesh = std::make_shared<KdMesh>();
	if (!mesh->CreateFromMeshDatas(meshes)) return nullptr;

	KdModel::Node node;
	node.NodeName = "Debris";
	node.NodeIndex = 0;
	node.Mesh = mesh;

	auto model = std::make_shared<KdModel>();
	model->AddNode(node);
	model->SetMaterials(materials);

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return nullptr;

	// 事前に作っておいた破片オブジェクトを使い回す（無ければ従来どおり新規作成）
	auto obj = KdVoxelDebrisComponent::AcquireFromPool();
	if (obj)
	{
		auto renderer = obj->GetComponent<KdModelRendererComponent>();
		if (!renderer) obj = nullptr;
		else
		{
			obj->GetTransform()->SetWorldMatrix(KdMatrix::CreateTranslation(shard.center)); // 回転・スケールも初期化
			renderer->SetMode(model, false); // マテリアルは共有（Clone しない）
			obj->SetEnable(true);
		}
	}
	if (!obj)
	{
		obj = std::make_shared<KdGameObject>();
		obj->Initialize("VoxelDebris");
		obj->SetSerializable(false);
		obj->GetTransform()->SetWorldMatrix(KdMatrix::CreateTranslation(shard.center));
		obj->AddComponent<KdModelRendererComponent>()->SetMode(model, false);
		obj->AddComponent<KdVoxelDebrisComponent>();
		obj->SetParent(scene->GetRootObject(), true);
		obj->SetEnable(true);
	}
	return obj;
}

// 1セル分の破片を生成する。三角形が無い等で作れなければ false（呼び出し側が従来の演出へ切り替える）
bool KdBreakableComponent::SpawnDebrisForCell(const DebrisRequest& req)
{
	// 上限に達していたら何も出さない（描画負荷を守る）
	const int live = KdVoxelDebrisComponent::GetLiveCount();
	// 負荷が高いときは同時数の上限を自動で下げる（KdFrameGovernor）
	const int maxLive = (int)(m_debrisMaxLive * KdFrameGovernor::DebrisScale());
	// 上限に達したら false を返し、呼び出し側で軽量演出(SpawnCubeEffect)に落とす。
	// true を返すと何も出ないままセルだけ消えるため、ボクセルが透明に見えてしまう
	if (live >= maxLive) return false;

	auto owner = GetGameObject();
	auto model = m_cachedModel;
	if (!owner || !model) return false;

	const int nodeIdx = req.voxel.nodeIndex;
	const int group = req.voxel.groupIndex;

	const auto& nodes = model->GetAllNodes();
	if (nodeIdx < 0 || nodeIdx >= (int)nodes.size()) return false;

	const auto* groupMap = GetGroupMeshes(nodeIdx);
	const Cell* cell = FindCell(nodeIdx, group);
	if (!groupMap || !cell || cell->voxels.empty()) return false;

	// セルのAABBと、使われているマテリアル
	KdVector3 bmin(FLT_MAX, FLT_MAX, FLT_MAX), bmax(-FLT_MAX, -FLT_MAX, -FLT_MAX);
	std::set<int> materials;
	for (int vi : cell->voxels)
	{
		KdVector3 mn, mx;
		KdVoxelGroup::GetVoxelBounds(m_voxels[vi], mn, mx);
		bmin = KdVector3::Min(bmin, mn);
		bmax = KdVector3::Max(bmax, mx);
		materials.insert(m_voxels[vi].materialIndex);
	}

	// セルの三角形を集める（ボクセルと同じワールド座標へ）
	const KdMatrix nodeWorld = nodes[nodeIdx].Transform.GetWorldMatrix() * owner->GetTransform()->GetWorldMatrix();
	std::vector<KdVoxelDebris::SrcTri> tris;
	bool found = false;
	for (int mat : materials)
	{
		auto it = groupMap->find(KdVoxelGroup::MakeKey(group, mat));
		if (it == groupMap->end()) continue;
		KdVoxelDebris::GatherTriangles(it->second, nodeWorld, tris);
		found = true;
	}
	if (!found)
	{
		// ボクセルのマテリアルと面のマテリアルが食い違う場合の保険
		for (const auto& kv : *groupMap)
		{
			if (kv.first / kGroupKeyStride != group) continue;
			KdVoxelDebris::GatherTriangles(kv.second, nodeWorld, tris);
		}
	}
	if (tris.empty()) return false;

	KdVoxelDebris::Params prm;
	// 見た目の破片は 1セルにつき 4個固定（A/B/C/D。四方向へ1つずつ飛ばす）
	constexpr int kDebrisShardCount = 4;
	prm.shardCount = kDebrisShardCount;
	prm.thicknessRatio = m_debrisThickness;
	prm.seed = (uint32_t)(nodeIdx * 73856093u) ^ (uint32_t)(group * 19349663u) ^ 0x5bd1e995u;

	const auto shards = KdVoxelDebris::Fracture(tris, bmin, bmax, prm);
	if (shards.empty()) return false;

	const auto ground = MakeGroundFunc();

	// 四方向（右・前・左・後ろ）を、破片ごとに重複なくランダムに割り当てる
	//   例：A が右なら、B は前・C は左・D は後ろ（並びはセルごとにランダム）
	const KdVector3 kFourDirs[4] = {
		KdVector3(1.0f, 0.0f, 0.0f),   // 右
		KdVector3(0.0f, 0.0f, 1.0f),   // 前
		KdVector3(-1.0f, 0.0f, 0.0f),  // 左
		KdVector3(0.0f, 0.0f, -1.0f),  // 後ろ
	};
	int dirOrder[4] = { 0, 1, 2, 3 };
	for (int i = 3; i > 0; --i) std::swap(dirOrder[i], dirOrder[KdRandom::GetInt(0, i)]); // シャッフル

	int shardNo = 0;
	for (const auto& shard : shards)
	{
		if (KdVoxelDebrisComponent::GetLiveCount() >= maxLive) break;
		auto obj = CreateDebrisObject(shard);
		if (!obj) continue;

		// 割り当てられた方向 + 少しのばらつき + 少し上
		KdVector3 dir = kFourDirs[dirOrder[shardNo % 4]] + RandomUnitVector() * 0.15f + KdVector3(0.0f, 0.35f, 0.0f);
		++shardNo;
		dir.Normalize();
		const float speed = m_explodePower * m_debrisSpeedScale * req.impulseScale * KdRandom::GetFloat(10.0f, 20.0f);

		auto comp = obj->GetComponent<KdVoxelDebrisComponent>();
		if (!comp) continue;
		comp->Setup(
			dir * speed,
			RandomUnitVector() * KdRandom::GetFloat(50.0f, 100.0f),
			0.025f,
			1.5f,
			ground);
	}
	return true;
}

// 生成依頼をキューに積む。実際の生成は ProcessDebrisQueue が時間予算内で行う
void KdBreakableComponent::QueueDebris(const DebrisRequest& req)
{
	if (!m_debrisEnable || m_debrisMaxLive <= 0 || (int)m_debrisQueue.size() >= m_debrisQueueMax)
	{
		// 無効 / 溜まりすぎ：重い処理は行わず従来の軽い演出にする
		SpawnCubeEffect(req.voxel, req.origin, req.impulseScale);
		return;
	}
	m_debrisQueue.push_back(req);
}

void KdBreakableComponent::ProcessDebrisQueue()
{
	if (m_debrisQueue.empty()) return;

	using Clock = std::chrono::steady_clock;
	const auto start = Clock::now();

	while (!m_debrisQueue.empty())
	{
		const DebrisRequest req = m_debrisQueue.front();
		m_debrisQueue.pop_front();

		if (!SpawnDebrisForCell(req)) SpawnCubeEffect(req.voxel, req.origin, req.impulseScale);

		const float ms = std::chrono::duration<float, std::milli>(Clock::now() - start).count();
		if (ms >= m_debrisBudgetMs) break; // 少なくとも1セルは必ず進める
	}
}


void KdBreakableComponent::SpawnCubeEffect(
	const Voxel& voxel,
	const KdVector3& impulseOrigin,
	float impulseScale)
{
	if (!m_voxelizer) return;

	KdVector3 direction = voxel.center - impulseOrigin;
	if (direction.LengthSquared() < 0.0001f) direction = RandomUnitVector();
	else direction.Normalize();

	// 全小片で基準速度を共有し、元セルの外形を保ったまま飛ばす。
	const KdVector3 baseVelocity =
		direction * (m_explodePower * impulseScale) +
		KdVector3(0.0f, 1.0f, 0.0f) * (m_explodePower * kFragmentUpwardVelocityFactor);

	const float pieceSize = voxel.size / static_cast<float>(kEffectSubdivisionPerAxis);
	const float offset = pieceSize * 0.5f;
	for (int z = 0; z < kEffectSubdivisionPerAxis; ++z)
		for (int y = 0; y < kEffectSubdivisionPerAxis; ++y)
			for (int x = 0; x < kEffectSubdivisionPerAxis; ++x)
			{
				Voxel effectVoxel = voxel;
				effectVoxel.size = pieceSize;
				effectVoxel.center += KdVector3(
					(x == 0 ? -offset : offset),
					(y == 0 ? -offset : offset),
					(z == 0 ? -offset : offset));

				auto piece = m_voxelizer->InstantiateVoxelPiece(
					effectVoxel.center, 0.01f, effectVoxel.color, true);
				if (!piece) continue;
				const int randNum = KdRandom::GetInt(1000, 1000000);
				m_spawnedPieces.push_back(piece);
				AddScoreForPiece(randNum);
				auto explode = AttachExplode(
					piece,
					baseVelocity + RandomUnitVector() * (m_explodePower * kFragmentRandomVelocityFactor),
					RandomUnitVector() * kFragmentAngularSpeed,
					1);
				explode->m_isVisualEffect = true;
				explode->m_voxelizer = m_voxelizer.get();
				if (auto collider = piece->GetComponent<KdColliderComponent>()) collider->SetEnable(false);
			}

}

void KdBreakableComponent::AddScoreForPiece(float size)
{
	auto scoreObj = m_scoreObj.GetGameObject();
	if (!scoreObj) return;

	auto score = scoreObj->GetComponent<Score>();
	if (!score) return;

	const float combo = GetPlayer() ? GetPlayer()->GetComboMultiplier() : 1.0f;
	const int randNum = KdRandom::GetInt(kScoreRandMin, kScoreRandMax);

	score->SetScoreNum(std::abs((int)(size * randNum * combo)));

	// 全破壊（自爆演出）中はコンボを伸ばさない。数千セルが一度に壊れてコンボが上限に張り付くのを防ぐ。
	// コンボは破片数に応じて加算する（Updateでまとめて反映）。破片1個ごとに即加算すると伸びすぎるため
	if (!m_breakAllActive) ++m_comboPendingPieces;
}

void KdBreakableComponent::SpawnGlowingCubePiece(const KdVector3& pos, float size, const KdVector3& baseColor, float emissivePower, int maxPieceCountOverride)
{
	(void)baseColor;
	(void)emissivePower;
	if (!m_voxelizer) return;

	const int maxPieceCount = (maxPieceCountOverride > 0)
		? maxPieceCountOverride
		: KdGameSettings::Get().GetMaxPieceCount(); // 難易度設定（ベース数 × 倍率）
	const int pieceCount = KdRandom::GetInt(1, maxPieceCount);
	for (int i = 0; i < pieceCount; ++i)
	{
		const int colorIndex = KdRandom::GetInt(0, kLegacyPieceColorCount - 1);
		const float pieceSize = std::max(
			kLegacyPieceSizeFloor,
			size * KdRandom::GetFloat(kLegacyPieceSizeMinRatio, kLegacyPieceSizeMaxRatio));
		auto piece = m_voxelizer->InstantiateVoxelPiece(pos, pieceSize, colorIndex);
		if (!piece) continue;

		m_spawnedPieces.push_back(piece);
		//AddScoreForPiece(size);
		auto explode = AttachExplode(
			piece,
			RandomUnitVector() * m_explodePower * KdRandom::GetFloat(kLegacyPieceSpeedMin, kLegacyPieceSpeedMax),
			RandomUnitVector() * KdRandom::GetFloat(kLegacyPieceAngularMin, kLegacyPieceAngularMax),
			KdRandom::GetFloat(kLegacyPieceLifeMin, kLegacyPieceLifeMax));
		explode->m_voxelizer = m_voxelizer.get();
	}

}

void KdBreakableComponent::ClearAllPieces()
{
	CancelBreakAll();
	m_debrisQueue.clear();
	auto& gameObjects = KdFramework::GetInstance().GetScene()->GetCollectedObjects();
	for (auto& obj : gameObjects)
	{
		const auto& name = obj->GetName();
		if (name == "VoxelPiece" || name == "BreakPiece" || name == "VoxelDebris")
		{
			obj->Destroy();
		}
	}
}

void KdBreakableComponent::StartAttraction(const KdVector3& hitPos)
{
	(void)hitPos;

	// 無効な破片を除去
	m_spawnedPieces.erase(
		std::remove_if(m_spawnedPieces.begin(), m_spawnedPieces.end(),
			[](const std::weak_ptr<KdGameObject>& p)
			{
				auto sp = p.lock();
				return !sp || !sp->IsEnable();
			}),
		m_spawnedPieces.end());

	auto target = m_playerObj.GetGameObject();

	for (auto& wp : m_spawnedPieces)
	{
		auto piece = wp.lock();
		if (!piece || piece->GetComponent<KdVoxelAttractComponent>()) continue;

		piece->AddComponent<KdVoxelAttractComponent>()->SetTarget(target);
	}
}

//==========================================================
// 旧ロジック（三角形単位の破壊）
//==========================================================
int KdBreakableComponent::FindHitNode(const std::shared_ptr<KdModel>& model, const KdVector3& hitPos)
{
	if (!model) return -1;

	const auto& nodes = model->GetAllNodes();
	const KdMatrix& world = GetGameObject()->GetTransform()->GetWorldMatrix();

	float bestDist = FLT_MAX;
	int bestNode = -1;

	for (uint32_t meshIdx : model->GetMeshIndices())
	{
		const auto& node = nodes[meshIdx];
		if (!node.Mesh || m_noBreakNodeNames.count(node.NodeName) > 0) continue;

		for (const auto& mesh : node.Mesh->GetSourceMeshDatas())
		{
			for (const auto& face : mesh.FaceDatas)
			{
				const KdVector3 p0 = KdVector3::Transform(mesh.Vertex.PosList[face.Idx[0]], world);
				const KdVector3 p1 = KdVector3::Transform(mesh.Vertex.PosList[face.Idx[1]], world);
				const KdVector3 p2 = KdVector3::Transform(mesh.Vertex.PosList[face.Idx[2]], world);

				const float d = (((p0 + p1 + p2) / 3.0f) - hitPos).LengthSquared();
				if (d < bestDist)
				{
					bestDist = d;
					bestNode = (int)meshIdx;
				}
			}
		}
	}
	return bestNode;
}

void KdBreakableComponent::BreakNodePartial(KdModel::Node& node, const BreakHitInfo& hit, float radius)
{
	if (m_noBreakNodeNames.count(node.NodeName) > 0)
	{
		DebugLog("[Breakable] このノードは破壊禁止\n");
		return;
	}
	if (!node.Mesh) return;

	const int nodeIdx = node.NodeIndex;

	auto& srcMeshes = m_originalMeshesPerNode[nodeIdx];
	if (srcMeshes.empty())
	{
		srcMeshes = node.Mesh->GetSourceMeshDatas();
	}
	if (srcMeshes.empty())
	{
		DebugLog("[Breakable] MeshData が空のため破壊不可\n");
		return;
	}

	const KdMatrix objectWorld = hit.pObj->GetTransform()->GetWorldMatrix();
	const KdMatrix nodeWorld = node.Transform.GetWorldMatrix() * objectWorld;

	std::vector<KdModelData::MeshData> newMeshes;
	int destroyedCount = 0;

	for (const auto& mesh : srcMeshes)
	{
		KdModelData::MeshData newMesh = mesh;
		newMesh.FaceDatas.clear();

		const auto& verts = mesh.Vertex.PosList;

		for (const auto& face : mesh.FaceDatas)
		{
			const KdVector3 wp0 = KdVector3::Transform(verts[face.Idx[0]], nodeWorld);
			const KdVector3 wp1 = KdVector3::Transform(verts[face.Idx[1]], nodeWorld);
			const KdVector3 wp2 = KdVector3::Transform(verts[face.Idx[2]], nodeWorld);

			if (KdMath::PointToTriangleDistance(hit.hitPos, wp0, wp1, wp2) < radius)
			{
				SpawnCubePiece((wp0 + wp1 + wp2) / 3.0f, radius * 0.5f);
				destroyedCount++;
				continue;
			}
			newMesh.FaceDatas.push_back(face);
		}
		newMeshes.push_back(std::move(newMesh));
	}

	if (destroyedCount == 0)
	{
		DebugLog("[Breakable] 破壊対象の三角形が見つかりませんでした\n");
		return;
	}

	node.Mesh->SetSourceMeshDatas(newMeshes);
	m_originalMeshesPerNode[nodeIdx] = std::move(newMeshes);

	// コライダーを再構築
	if (auto col = hit.pObj->GetComponent<KdColliderComponent>())
	{
		auto shape = std::dynamic_pointer_cast<KdCollisionShapeMesh>(col->GetCollisionShape());
		auto modelRenderer = hit.pObj->GetComponent<KdModelRendererComponent>();
		auto model = modelRenderer ? modelRenderer->GetModel() : nullptr;

		if (shape)
		{
			std::vector<KdCollisionShapeMesh::Triangle> tris;

			if (model)
			{
				for (const auto& n : model->GetAllNodes())
				{
					if (!n.Mesh) continue;

					const KdMatrix nodeLocalMat = n.Transform.GetWorldMatrix();

					for (const auto& meshData : n.Mesh->GetSourceMeshDatas())
					{
						const auto& verts = meshData.Vertex.PosList;
						for (const auto& face : meshData.FaceDatas)
						{
							if (face.Idx[0] >= verts.size() || face.Idx[1] >= verts.size() || face.Idx[2] >= verts.size()) continue;

							tris.push_back({
								KdVector3::Transform(verts[face.Idx[0]], nodeLocalMat),
								KdVector3::Transform(verts[face.Idx[1]], nodeLocalMat),
								KdVector3::Transform(verts[face.Idx[2]], nodeLocalMat) });
						}
					}
				}
			}
			shape->SetMeshTriangles(tris);
		}
	}

	DebugLog("[Breakable] Node %d: %d 個の三角形を破壊\n", nodeIdx, destroyedCount);
}

//==========================================================
// デバッグ（Debugビルドのみ）
//==========================================================
#ifdef _DEBUG
std::vector<int> KdBreakableComponent::GetHiddenAliveVoxelIndices(int nodeIdx) const
{
	std::vector<int> result;
	for (int i = 0; i < (int)m_voxels.size(); ++i)
	{
		const auto& v = m_voxels[i];
		if (v.isDestroyed) continue;
		if (nodeIdx >= 0 && v.nodeIndex != nodeIdx) continue;

		if (IsGroupDestroyed(v.nodeIndex, v.groupIndex)) result.push_back(i);
	}
	return result;
}

void KdBreakableComponent::DebugDrawAliveVoxels(bool hiddenOnly) const
{
	for (const auto& v : m_voxels)
	{
		if (v.isDestroyed) continue;

		const bool hidden = IsGroupDestroyed(v.nodeIndex, v.groupIndex);
		if (hiddenOnly && !hidden) continue;

		KdVector3 mn, mx;
		KdVoxelGroup::GetVoxelBounds(v, mn, mx);
		const KdVector3 half = (mx - mn) * 0.5f;
		const KdVector4 c = hidden ? KdVector4(1, 0, 0, 1) : KdVector4(0, 1, 0, 1);
		KdDebugDrawer::GetInstance().AddDebugBox(v.center, half, KdQuaternion::Identity, KdColor(c.x, c.y, c.z, c.w));
	}
}
#endif

//==========================================================
// シリアライズ・エディタ
//==========================================================
void KdBreakableComponent::Deserialize(const nlohmann::json& jsonObj)
{
	KdComponent::Deserialize(jsonObj);

	m_divideCount = jsonObj.value("DivideCount", 4);
	m_explodePower = jsonObj.value("ExplodePower", 8.0f);
	m_subdivideLevel = jsonObj.value("SubdivideLevel", 1);
	m_minDetachedIslandVoxels = jsonObj.value("MinDetachedIslandVoxels", 1);
	m_anchorToGround = jsonObj.value("AnchorToGround", true);
	m_enableIslandDetach = jsonObj.value("EnableIslandDetach", true);
	m_hitRangeRatio = jsonObj.value("HitRangeRatio", 1.0f);
	m_debrisEnable = jsonObj.value("DebrisEnable", true);
	m_debrisShards = jsonObj.value("DebrisShards", 6);
	m_debrisThickness = jsonObj.value("DebrisThickness", 0.30f);
	m_debrisSpeedScale = jsonObj.value("DebrisSpeedScale", 1.0f);
	m_debrisLifeTime = jsonObj.value("DebrisLifeTime", 8.0f);
	m_debrisMaxLive = jsonObj.value("DebrisMaxLive", 200);
	m_debrisBudgetMs = jsonObj.value("DebrisBudgetMs", 6.0f);
	m_breakAllBudgetMs = jsonObj.value("BreakAllBudgetMs", 4.0f);
	m_breakAllMaxPerFrame = jsonObj.value("BreakAllMaxPerFrame", 300);
	m_breakAllPieceStride = jsonObj.value("BreakAllPieceStride", 3);
	m_playerObj.Deserialize("Player", jsonObj);
	m_scoreObj.Deserialize("Score", jsonObj);
}

void KdBreakableComponent::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["DivideCount"] = m_divideCount;
	outJson["ExplodePower"] = m_explodePower;
	outJson["SubdivideLevel"] = m_subdivideLevel;
	outJson["MinDetachedIslandVoxels"] = m_minDetachedIslandVoxels;
	outJson["EnableIslandDetach"] = m_enableIslandDetach;
	outJson["AnchorToGround"] = m_anchorToGround;
	outJson["HitRangeRatio"] = m_hitRangeRatio;
	outJson["DebrisEnable"] = m_debrisEnable;
	outJson["DebrisShards"] = m_debrisShards;
	outJson["DebrisThickness"] = m_debrisThickness;
	outJson["DebrisSpeedScale"] = m_debrisSpeedScale;
	outJson["DebrisLifeTime"] = m_debrisLifeTime;
	outJson["DebrisMaxLive"] = m_debrisMaxLive;
	outJson["DebrisBudgetMs"] = m_debrisBudgetMs;
	outJson["BreakAllBudgetMs"] = m_breakAllBudgetMs;
	outJson["BreakAllMaxPerFrame"] = m_breakAllMaxPerFrame;
	outJson["BreakAllPieceStride"] = m_breakAllPieceStride;
	m_playerObj.Serialize("Player", outJson);
	m_scoreObj.Serialize("Score", outJson);
}

void KdBreakableComponent::PostDeserialize()
{
	KdComponent::PostDeserialize();
	m_playerObj.Link();
	m_scoreObj.Link();
}

void KdBreakableComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Checkbox("Debug Color", &m_debugColor);
	ImGui::ColorEdit3("Piece Color", &m_debugColorValue.x);
	ImGui::DragInt("Divide Count", &m_divideCount, 1, 1, 100);
	ImGui::DragFloat("Explode Power", &m_explodePower, 0.1f, 0.0f, 100.0f);
	ImGui::DragInt("Subdivide Level", &m_subdivideLevel, 1, 0, 3);
	ImGui::Checkbox("Enable Island Detach", &m_enableIslandDetach);
	ImGui::Checkbox("Anchor To Ground", &m_anchorToGround);
	ImGui::DragInt("Min Detached Island Voxels", &m_minDetachedIslandVoxels, 1, 1, 1000);
	ImGui::DragFloat("Hit Range Ratio", &m_hitRangeRatio, 0.01f, 0.3f, 2.0f);

	if (ImGui::TreeNode("Debris (individual pieces)"))
	{
		ImGui::Checkbox("Enable Debris", &m_debrisEnable);
		ImGui::DragInt("Shards Per Cell", &m_debrisShards, 1, 1, KdVoxelDebris::kMaxShards);
		ImGui::DragFloat("Thickness (x cell)", &m_debrisThickness, 0.01f, 0.0f, 1.0f);
		ImGui::DragFloat("Speed Scale", &m_debrisSpeedScale, 0.05f, 0.0f, 5.0f);
		ImGui::DragFloat("Life Time", &m_debrisLifeTime, 0.1f, 1.0f, 60.0f);
		ImGui::DragInt("Max Live Debris", &m_debrisMaxLive, 1, 0, 5000);
		ImGui::DragFloat("Budget ms / frame", &m_debrisBudgetMs, 0.1f, 0.5f, 33.0f);
		ImGui::Text("Live %d / Queue %d", KdVoxelDebrisComponent::GetLiveCount(), (int)m_debrisQueue.size());
		ImGui::TreePop();
	}
	m_playerObj.Editor_ImGui("Player");
	m_scoreObj.Editor_ImGui("Score");

	if (ImGui::Button("Voxel Break"))
	{
		BreakAllVoxels();
	}
	if (ImGui::Button("Clear All Pieces"))
	{
		ClearAllPieces();
	}

	if (ImGui::TreeNode("Break All (self-destruct)"))
	{
		ImGui::DragFloat("Budget ms / frame", &m_breakAllBudgetMs, 0.1f, 0.5f, 33.0f);
		ImGui::DragInt("Max Cells / frame", &m_breakAllMaxPerFrame, 1, 1, 5000);
		ImGui::DragInt("Absorb Piece Stride", &m_breakAllPieceStride, 1, 1, 20);
		ImGui::Text("State: %s (%d / %d)", m_breakAllActive ? "running" : "idle", (int)m_breakAllCursor, (int)m_breakAllList.size());
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Voxel Debug"))
	{
		ImGui::Text("Voxel Count : %d (alive %d)", (int)m_voxels.size(), m_aliveVoxelCount);
		for (const auto& [nodeIdx, nc] : m_nodeCells)
		{
			ImGui::Text("Node %d : cells %d / alive %d, destroyed groups %d",
				nodeIdx, (int)nc.byGroup.size(), nc.aliveCells,
				m_destroyedGroups.count(nodeIdx) ? (int)m_destroyedGroups.at(nodeIdx).size() : 0);
		}
		ImGui::TreePop();
	}
}