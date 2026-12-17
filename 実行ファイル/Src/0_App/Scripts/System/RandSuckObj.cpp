#include "KdFramework.h"
#include "RandSuckObj.h"
#include "MapSystem.h"

SetClassAssembly(RandSuckObj, "Component/Script/System");

namespace
{
	//=========================================================
	// 生成
	//=========================================================
	constexpr float kPoolPieceScale = 1.5f;  // "Pool" プレハブのスケール
	constexpr float kDefaultPieceScale = 5.0f;  // それ以外のプレハブのスケール
	constexpr float kMapEdgeMargin = 25.0f; // マップ端から配置を避ける余白

	const KdVector3 kFirstPiecePosition = { 30.0f, 0.0f, 0.0f }; // 1個目の固定配置位置（XZのみ使用）

	// マテリアルの発光色（RGB + 強度）
	const KdVector4 kEmissiveColor = { 0.35f, 0.35f, 0.35f, 1.5f };

	//=========================================================
	// 名前
	//=========================================================
	const char* const kPoolPrefabName = "Pool";      // スケールを小さくする対象のオブジェクト名
	const char* const kSuckPieceName = "SuckPiece"; // 生成後に付け直すオブジェクト名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void RandSuckObj::Awake()
{
	KdComponent::Awake();
}

void RandSuckObj::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto rootTransform = GetGameObject()->GetTransform();
	if (!rootTransform) return;

	// 有効Prefab一覧を構築
	const std::vector<int> validIndices = CollectValidPrefabIndices();
	if (validIndices.empty())
	{
		return;
	}

	// Map情報取得
	// Map は GameScene が実行時に生成するため、シーン保存時の参照ではなく名前（"Map"）で探す
	MapSystem* mapSystem = nullptr;
	if (!m_mapModel.GetGameObject())
	{
		if (auto mapObject = scene->Find("Map"))
		{
			m_mapModel.SetFromGuid(mapObject->GetGuid().ToString());
		}
	}
	if (auto mapObject = m_mapModel.GetGameObject())
	{
		if (auto component = mapObject->GetComponent<MapSystem>())
		{
			component->EnsureBuilt(); // マップの Start 前でも配置範囲が正しく取れるようにする
			mapSystem = component.get();
		}
	}

	// 配置リスト予約
	const int spawnCount = std::max(m_spawnCount, 0); // シーンごとに設定（チュートリアルは少なめ）
	m_pendingGroundObjects.reserve(spawnCount);

	// 生成処理
	for (int i = 0; i < spawnCount; ++i)
	{
		const int pickedIndex = validIndices[KdRandom::GetInt(0, static_cast<int>(validIndices.size()) - 1)];

		auto prefabAsset = m_randPrefabs[pickedIndex].GetAsset();
		if (!prefabAsset) continue;

		auto object = scene->Instatiate(prefabAsset->guid);
		if (!object) continue;

		object->SetSerializable(false);
		object->SetParent(GetGameObject(), true);

		// スケール設定
		if (object->GetName() == kPoolPrefabName)
		{
			object->GetTransform()->SetScale(KdVector3{ kPoolPieceScale });
		}
		else
		{
			object->GetTransform()->SetScale(KdVector3{ kDefaultPieceScale });
		}
		object->SetName(kSuckPieceName);

		// 座標設定（高さはレイ開始高さ。実際の接地位置は LateUpdate で決定）
		KdVector3 position = CalcSpawnPosition(mapSystem, rootTransform->GetPosition(), i);
		position.y = m_rayStartHeight;

		if (auto objectTransform = object->GetTransform())
		{
			objectTransform->SetPosition(position);
		}

		// 接地レイ判定待ちリストに追加
		m_pendingGroundObjects.push_back(object);

		// マテリアル発光色設定
		ApplyEmissiveColor(object);
	}
}

void RandSuckObj::Update()
{
	KdComponent::Update();
}

void RandSuckObj::LateUpdate()
{
	KdComponent::LateUpdate();
	
}

void RandSuckObj::HeavyUpdate()
{
	if (m_pendingGroundObjects.empty())
	{
		return;
	}

	std::vector<std::shared_ptr<KdGameObject>> stillPending;
	stillPending.reserve(m_pendingGroundObjects.size());

	int processedCount = 0;

	for (auto& object : m_pendingGroundObjects)
	{
		if (!object) continue;

		// 1フレームあたりの判定数制限（負荷分散）
		if (processedCount >= kGroundCheckPerFrame)
		{
			stillPending.push_back(object);
			continue;
		}

		processedCount++;

		// 地形未ロード時は次回へ持ち越し
		if (PlaceOnGround(object))
		{
			stillPending.push_back(object);
		}
	}

	m_pendingGroundObjects.swap(stillPending);
}

//=========================================================
// 内部処理
//=========================================================
std::vector<int> RandSuckObj::CollectValidPrefabIndices() const
{
	std::vector<int> validIndices;
	validIndices.reserve(m_randPrefabs.size());

	for (int i = 0; i < static_cast<int>(m_randPrefabs.size()); ++i)
	{
		if (m_randPrefabs[i].GetAsset())
		{
			validIndices.push_back(i);
		}
	}
	return validIndices;
}

KdVector3 RandSuckObj::CalcSpawnPosition(const MapSystem* mapSystem, const KdVector3& rootPosition, int spawnIndex) const
{
	KdVector3 position = rootPosition;

	if (mapSystem)
	{
		// マップ範囲内（端の余白を除く）でランダム配置
		const auto mapX = mapSystem->GetMapX();
		const auto mapZ = mapSystem->GetMapZ();

		position.x = KdRandom::GetFloat(mapX.x + kMapEdgeMargin, mapX.y - kMapEdgeMargin);
		position.z = KdRandom::GetFloat(mapZ.x + kMapEdgeMargin, mapZ.y - kMapEdgeMargin);
	}
	else
	{
		// 配置半径内の円形領域に一様分布でランダム配置
		const float radius = m_placeRadius * sqrtf(KdRandom::GetFloat(0.0f, 1.0f));
		const float theta = KdRandom::GetFloat(0.0f, DirectX::XM_2PI);

		position.x += radius * cosf(theta);
		position.z += radius * sinf(theta);
	}

	// 1個目は固定位置に配置
	if (spawnIndex == 0)
	{
		position = kFirstPiecePosition;
	}

	return position;
}

void RandSuckObj::ApplyEmissiveColor(const std::shared_ptr<KdGameObject>& object) const
{
	auto renderer = object->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	for (auto& material : renderer->GetMaterials())
	{
		if (!material) continue;
		material->SetValue(0, "g_EmissiveColor", kEmissiveColor);
	}
}

bool RandSuckObj::PlaceOnGround(
	const std::shared_ptr<KdGameObject>& object
) const
{
	if (!object)
	{
		return false;
	}

	auto transform = object->GetTransform();

	if (!transform)
	{
		return false;
	}

	const KdVector3 currentPos = transform->GetPosition();

	//-------------------------------------------------
	// 地面検索
	//-------------------------------------------------
	KdRayInfo ray;

	ray.startPos =
	{
		currentPos.x,
		m_rayStartHeight,
		currentPos.z
	};

	ray.rayDir =
	{
		0.0f,
		-1.0f,
		0.0f
	};

	ray.range =
		m_rayStartHeight +
		m_rayExtraRange;

	ray.collisionMask =
		CollisionTags::StageObject;

	auto result =
		KdColliderManager::GetInstance().RayCast(ray);

	//-------------------------------------------------
	// 地形未ロード
	//-------------------------------------------------
	if (!result.isHit)
	{
		return true;
	}

	//-------------------------------------------------
	// 配置目標位置
	//-------------------------------------------------
	KdVector3 placePosition =
		result.hitPos;

	//-------------------------------------------------
	// モデル高さ取得
	//-------------------------------------------------
	float modelHalfHeight = 0.0f;

	auto renderer =
		object->GetComponent<KdModelRendererComponent>();

	if (renderer)
	{
		auto model =
			renderer->GetSourceModel();

		if (model)
		{
			for (uint32_t meshIndex : model->GetMeshIndices())
			{
				auto& node =
					model->GetAllNodes()[meshIndex];

				if (!node.Mesh)
				{
					continue;
				}

				const auto box =
					node.Mesh->GetBoundingBox();

				modelHalfHeight =
					std::max(
						modelHalfHeight,
						box.Extents.y
					);
			}
		}
	}

	//-------------------------------------------------
	// スケール反映
	//-------------------------------------------------
	const KdVector3 scale =
		transform->GetScale();

	placePosition.y +=
		modelHalfHeight *
		scale.y;

	//-------------------------------------------------
	// 浮いているか確認
	//-------------------------------------------------
	const float heightDiff =
		currentPos.y -
		placePosition.y;

	//-------------------------------------------------
	// 地面から浮いている時のみ接地
	//-------------------------------------------------
	if (heightDiff > kGroundTolerance)
	{
		transform->SetPosition(placePosition);
	}

	//-------------------------------------------------
	// 配置完了
	//-------------------------------------------------
	return false;
}
//=========================================================
// エディタ・シリアライズ
//=========================================================
void RandSuckObj::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Separator();
	ImGui::Text(u8"ランダム配置Prefabリスト");

	int removeIndex = -1;

	for (size_t i = 0; i < m_randPrefabs.size(); ++i)
	{
		ImGui::PushID(static_cast<int>(i));

		std::string label = "[" + std::to_string(i) + "]";
		m_randPrefabs[i].Editor_ImGui(label);

		ImGui::SameLine();
		if (ImGui::Button(u8"削除"))
		{
			removeIndex = static_cast<int>(i);
		}

		ImGui::PopID();
	}

	if (removeIndex >= 0)
	{
		m_randPrefabs.erase(m_randPrefabs.begin() + removeIndex);
	}

	if (ImGui::Button(u8"要素を追加"))
	{
		m_randPrefabs.push_back(KdRefPrefab());
	}

	ImGui::Separator();
	ImGui::DragInt(u8"生成数", &m_spawnCount, 1, 0, 1000);
	ImGui::DragFloat(u8"配置半径", &m_placeRadius, 0.1f, 0.0f, 500.0f);
	ImGui::DragFloat(u8"レイ開始高さ", &m_rayStartHeight, 1.0f, 0.0f, 1000.0f);
	ImGui::DragFloat(u8"レイ追加範囲", &m_rayExtraRange, 1.0f, 0.0f, 500.0f);

	ImGui::Separator();
	m_mapModel.Editor_ImGui(u8"Mapオブジェクト(配置範囲の基準)");
}

void RandSuckObj::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	m_randPrefabs.clear();

	if (jsonData.contains("RandPrefabCount"))
	{
		const int count = jsonData["RandPrefabCount"].get<int>();
		m_randPrefabs.resize(count);

		for (int i = 0; i < count; ++i)
		{
			m_randPrefabs[i].Deserialize("RandPrefab_" + std::to_string(i), jsonData);
		}
	}

	if (jsonData.contains("SpawnCount"))
	{
		m_spawnCount = jsonData["SpawnCount"].get<int>();
	}

	if (jsonData.contains("PlaceRadius"))
	{
		m_placeRadius = jsonData["PlaceRadius"].get<float>();
	}

	if (jsonData.contains("RayStartHeight"))
	{
		m_rayStartHeight = jsonData["RayStartHeight"].get<float>();
	}

	if (jsonData.contains("RayExtraRange"))
	{
		m_rayExtraRange = jsonData["RayExtraRange"].get<float>();
	}

	m_mapModel.Deserialize("MapModel", jsonData);
}

void RandSuckObj::PostDeserialize()
{
	for (auto& prefab : m_randPrefabs)
	{
		prefab.Link();
	}

	m_mapModel.Link();
}

void RandSuckObj::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["RandPrefabCount"] = static_cast<int>(m_randPrefabs.size());
	for (size_t i = 0; i < m_randPrefabs.size(); ++i)
	{
		m_randPrefabs[i].Serialize("RandPrefab_" + std::to_string(i), outJson);
	}

	outJson["SpawnCount"] = m_spawnCount;
	outJson["PlaceRadius"] = m_placeRadius;
	outJson["RayStartHeight"] = m_rayStartHeight;
	outJson["RayExtraRange"] = m_rayExtraRange;

	m_mapModel.Serialize("MapModel", outJson);
}