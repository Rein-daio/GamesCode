#include "KdFramework.h"
#include "MapSystem.h"

SetClassAssembly(MapSystem, "Component/Script/System");

namespace
{
	constexpr float kBoundsCenterBlend = 0.5f; // 複数メッシュの境界中心を平均する際の重み

	const char* const kMapObjectName = "Map"; // マップオブジェクト名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void MapSystem::Awake()
{
	KdComponent::Awake();
}

void MapSystem::Start()
{
	KdComponent::Start();
	EnsureBuilt();
}

void MapSystem::EnsureBuilt()
{
	if (m_isBuilt) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// 参照が未設定なら、シーン内の "Map" オブジェクトを使用
	if (!m_mapModel.GetGameObject())
	{
		auto mapObject = scene->Find(kMapObjectName);

		if (mapObject)
		{
			m_mapModel.SetFromGuid(
				mapObject->GetGuid().ToString());
		}
	}

	// マップモデルが取れない間は構築済みにしない（取れた時点で再試行できるようにする）
	if (!m_mapModel.GetGameObject()) return;

	BuildMapBounds();
	BuildHeightGrid();
	BuildRoadHeight();
	m_isBuilt = true;
}

void MapSystem::Update()
{
	KdComponent::Update();
}

void MapSystem::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// マップ境界・高さグリッド構築
//=========================================================
void MapSystem::BuildMapBounds()
{
	auto mapObject = m_mapModel.GetGameObject();
	if (!mapObject) return;

	auto mapRenderer = mapObject->GetComponent<KdModelRendererComponent>();
	if (!mapRenderer) return;

	auto model = mapRenderer->GetSourceModel();
	if (!model) return;

	bool isFirstMesh = true;

	for (uint32_t meshIndex : model->GetMeshIndices())
	{
		const auto& node = model->GetAllNodes()[meshIndex];
		if (!node.Mesh) continue;

		DirectX::BoundingBox box = node.Mesh->GetBoundingBox();

		if (isFirstMesh)
		{
			m_mapBounds = box;
			isFirstMesh = false;
		}
		else
		{
			// 中心は平均、範囲は最大値を採用
			m_mapBounds.Center.x = (m_mapBounds.Center.x + box.Center.x) * kBoundsCenterBlend;
			m_mapBounds.Center.y = (m_mapBounds.Center.y + box.Center.y) * kBoundsCenterBlend;
			m_mapBounds.Center.z = (m_mapBounds.Center.z + box.Center.z) * kBoundsCenterBlend;

			m_mapBounds.Extents.x = std::max(m_mapBounds.Extents.x, box.Extents.x);
			m_mapBounds.Extents.y = std::max(m_mapBounds.Extents.y, box.Extents.y);
			m_mapBounds.Extents.z = std::max(m_mapBounds.Extents.z, box.Extents.z);
		}
		m_bottomY = m_mapBounds.Center.y - m_mapBounds.Extents.y;
		m_mapX = { m_mapBounds.Center.x - m_mapBounds.Extents.x, m_mapBounds.Center.x + m_mapBounds.Extents.x };
		m_mapZ = { m_mapBounds.Center.z - m_mapBounds.Extents.z, m_mapBounds.Center.z + m_mapBounds.Extents.z };
	}
}

void MapSystem::BuildHeightGrid()
{
	m_heightGrid.clear();

	auto mapObject = m_mapModel.GetGameObject();
	if (!mapObject) return;

	auto renderer = mapObject->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	auto model = renderer->GetSourceModel();
	if (!model) return;

	const KdMatrix mapWorld = mapObject->GetTransform()->GetWorldMatrix();

	for (uint32_t meshIndex : model->GetMeshIndices())
	{
		const auto& node = model->GetAllNodes()[meshIndex];
		if (!node.Mesh) continue;

		DirectX::BoundingBox box = node.Mesh->GetBoundingBox();

		DirectX::BoundingBox worldBox;
		box.Transform(worldBox, node.Transform.GetWorldMatrix() * mapWorld);

		const float minX = worldBox.Center.x - worldBox.Extents.x;
		const float maxX = worldBox.Center.x + worldBox.Extents.x;
		const float minZ = worldBox.Center.z - worldBox.Extents.z;
		const float maxZ = worldBox.Center.z + worldBox.Extents.z;
		const float topY = worldBox.Center.y + worldBox.Extents.y;

		// メッシュの上面高さを、覆うセルすべてに最大値で登録
		for (float x = minX; x <= maxX; x += m_gridSize)
		{
			for (float z = minZ; z <= maxZ; z += m_gridSize)
			{
				auto& cell = m_heightGrid[ToCellKey(x, z)];
				cell.height = std::max(cell.height, topY);
			}
		}
	}
}

void MapSystem::BuildRoadHeight()
{
	m_hasRoad = false;

	auto mapObject = m_mapModel.GetGameObject();
	if (!mapObject) return;

	auto renderer = mapObject->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	auto model = renderer->GetSourceModel();
	if (!model) return;

	const KdMatrix mapWorld = mapObject->GetTransform()->GetWorldMatrix();

	bool isFound = false;
	float topY = -FLT_MAX;
	for (uint32_t meshIndex : model->GetMeshIndices())
	{
		const auto& node = model->GetAllNodes()[meshIndex];
		if (!node.Mesh) continue;
		if (node.NodeName.find(m_roadNodeName) == std::string::npos) continue;

		DirectX::BoundingBox box = node.Mesh->GetBoundingBox();
		DirectX::BoundingBox worldBox;
		box.Transform(worldBox, node.Transform.GetWorldMatrix() * mapWorld);

		topY = std::max(topY, worldBox.Center.y + worldBox.Extents.y);
		isFound = true;
	}

	if (isFound)
	{
		m_roadTopY = topY;
		m_hasRoad = true;
	}
}

//=========================================================
// 高さ取得
//=========================================================
float MapSystem::GetGroundHeight(float x, float z) const
{
	auto it = m_heightGrid.find(ToCellKey(x, z));

	if (it != m_heightGrid.end())
	{
		return it->second.height;
	}

	return m_bottomY;
}

MapSystem::CellKey MapSystem::ToCellKey(float x, float z) const
{
	CellKey key;
	key.x = static_cast<int>(floor(x / m_gridSize));
	key.z = static_cast<int>(floor(z / m_gridSize));
	return key;
}

//=========================================================
// ノード検索・配置
//=========================================================
std::vector<std::pair<std::string, KdVector3>> MapSystem::CollectNodePositionsByPattern(const std::string& pattern) const
{
	std::vector<std::pair<std::string, KdVector3>> nodes;

	// const_castでconst修飾子を外してGameObjectを取得
	auto mapObject = const_cast<KdRefGameObject&>(m_mapModel).GetGameObject();
	if (!mapObject) return nodes;

	auto renderer = mapObject->GetComponent<KdModelRendererComponent>();
	if (!renderer) return nodes;

	auto model = renderer->GetSourceModel();
	if (!model) return nodes;

	const KdMatrix& mapWorld = mapObject->GetTransform()->GetWorldMatrix();

	for (auto& node : model->GetAllNodes())
	{
		if (node.NodeName.find(pattern) == std::string::npos) continue;

		// ノードのローカル行列 × Mapのワールド行列 でワールド座標を求める
		KdMatrix nodeWorld = node.Transform.GetWorldMatrix() * mapWorld;
		nodes.emplace_back(node.NodeName, KdVector3::Transform(KdVector3::Zero, nodeWorld));
	}

	return nodes;
}

std::vector<KdVector3> MapSystem::FindPointsByNamePattern(const std::string& pattern) const
{
	std::vector<KdVector3> points;
	for (const auto& node : CollectNodePositionsByPattern(pattern))
	{
		points.push_back(node.second);
	}
	return points;
}

std::vector<KdVector3> MapSystem::FindPointsByNamePatternSorted(const std::string& pattern) const
{
	auto nodes = CollectNodePositionsByPattern(pattern);

	// ノード名の昇順（TankPoint_00, _01, ... の順）
	std::sort(nodes.begin(), nodes.end(),
		[](const auto& a, const auto& b) { return a.first < b.first; });

	std::vector<KdVector3> points;
	points.reserve(nodes.size());
	for (const auto& node : nodes)
	{
		points.push_back(node.second);
	}
	return points;
}

void MapSystem::SpawnPrefabAtPoints(const KdRefPrefab& prefab, const std::vector<KdVector3>& points, const std::string& objectName)
{
	auto prefabAsset = prefab.GetAsset();
	if (!prefabAsset) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	for (const auto& position : points)
	{
		auto object = scene->Instatiate(prefabAsset->guid);
		if (!object) continue;

		object->SetSerializable(false);
		object->SetName(objectName);

		auto transform = object->GetTransform();
		if (transform)
		{
			transform->SetPosition(position);
		}
	}
}

void MapSystem::SpawnRefGameObjectAtPoints(
	KdRefGameObject& refObject,
	const std::vector<KdVector3>& points,
	const std::string& objectName)
{
	if (points.empty()) return;

	// 参照している GameObject を取得
	auto object = refObject.GetGameObject();
	if (!object) return;

	object->SetName(objectName);

	auto transform = object->GetTransform();
	if (transform)
	{
		// 最初のポイントだけ使う
		transform->SetPosition(points[0]);
	}
	object->SetEnable(false);
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void MapSystem::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_mapModel.Editor_ImGui(u8"Mapオブジェクト");
	ImGui::Text("  Z : %.3f", m_mapBounds.Center.z);

	// サイズ（半径）
	ImGui::Text("Extents");
	ImGui::Text("  X : %.3f", m_mapBounds.Extents.x);
	ImGui::Text("  Y : %.3f", m_mapBounds.Extents.y);
	ImGui::Text("  Z : %.3f", m_mapBounds.Extents.z);

	ImGui::Separator();
	ImGui::Text("Map Range");

	ImGui::Text("Bottom Y : %.3f", m_bottomY);

	ImGui::Text("Map X : %.3f ～ %.3f",
		m_mapX.x, m_mapX.y);

	ImGui::Text("Map Z : %.3f ～ %.3f",
		m_mapZ.x, m_mapZ.y);
}

void MapSystem::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_mapModel.Deserialize("MapModel", jsonData);
}

void MapSystem::PostDeserialize()
{
	m_mapModel.Link();
}

void MapSystem::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_mapModel.Serialize("MapModel", outJson);
}
