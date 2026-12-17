#include "KdFramework.h"
#include "VoxelManager.h"

SetClassAssembly(VoxelManager, "Component/Script/System");

namespace
{
	//=========================================================
	// ボクセルカラー（HSV）
	//=========================================================
	constexpr float kHueSectorDeg  = 60.0f;  // 色相の1区画の角度（度）
	constexpr float kHueFullDeg    = 360.0f; // 色相の一周（度）
	constexpr float kVoxelSaturation = 0.8f; // ボクセル色の彩度
	constexpr float kVoxelValue      = 1.0f; // ボクセル色の明度
	constexpr float kFragmentEmissionFactor = 0.25f;

	KdVector4 MakeFragmentEmission(const KdVector4& baseColor)
	{
		return KdVector4(
			baseColor.x * kFragmentEmissionFactor,
			baseColor.y * kFragmentEmissionFactor,
			baseColor.z * kFragmentEmissionFactor,
			1.0f);
	}

	// HSV → RGB 変換（h: 0〜360度, s/v: 0〜1）
	KdVector3 HsvToRgb(float h, float s, float v)
	{
		const float chroma = v * s;
		const float x = chroma * (1.0f - std::abs(fmodf(h / kHueSectorDeg, 2.0f) - 1.0f));
		const float m = v - chroma;
		float r = 0.0f, g = 0.0f, b = 0.0f;

		if (h < kHueSectorDeg * 1.0f)      { r = chroma; g = x;      b = 0.0f; }
		else if (h < kHueSectorDeg * 2.0f) { r = x;      g = chroma; b = 0.0f; }
		else if (h < kHueSectorDeg * 3.0f) { r = 0.0f;   g = chroma; b = 0.0f; }
		else if (h < kHueSectorDeg * 4.0f) { r = 0.0f;   g = x;      b = chroma; }
		else if (h < kHueSectorDeg * 5.0f) { r = x;      g = 0.0f;   b = chroma; }
		else                               { r = chroma; g = 0.0f;   b = x; }

		return KdVector3(r + m, g + m, b + m);
	}
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void VoxelManager::Awake()
{
	KdComponent::Awake();
}

void VoxelManager::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto prefabAsset = m_voxelPrefab.GetAsset();
	if (!prefabAsset) return;

	m_pool.reserve(m_poolSize);

	// プール分のボクセルを事前生成（非アクティブで待機）
	for (int i = 0; i < m_poolSize; i++)
	{
		auto voxelObject = scene->Instatiate(prefabAsset->guid);
		if (!voxelObject) continue;
		voxelObject->SetParent(GetGameObject(), false);
		voxelObject->SetSerializable(false);
		voxelObject->SetEnable(false);
		
		PoolVoxel voxel;
		voxel.object = voxelObject;
		m_pool.push_back(voxel);
		m_pooledSet.insert(voxelObject.get());
	}

	BuildMaterialPool();
}

void VoxelManager::Update()
{
	KdComponent::Update();
}

void VoxelManager::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// プール貸出・返却API
//=========================================================
std::shared_ptr<KdGameObject> VoxelManager::AcquireVoxel(int colorIndex)
{
	auto voxelObject = PopValidPooledVoxel();
	if (!voxelObject) return nullptr;

	voxelObject->SetEnable(true);
	if (auto collider = voxelObject->GetComponent<KdColliderComponent>())
	{
		collider->SetEnable(true); // 返却時に無効化しているので、貸し出し時に戻す
	}

	if (auto renderer = voxelObject->GetComponent<KdModelRendererComponent>())
	{
		auto material = GetColorMaterial(colorIndex);
		renderer->SetSharedMaterial(0, material);
		//renderer->InstantiateAllMaterials();   // ★ 先に複製
		//auto& mats = renderer->GetMaterials();
		//if (!mats.empty())
		//{
		//	KdVector4 color = { 0.25f, 0.25f, 0.25f, 0.5f };

		//	for (auto mat : mats)
		//	{
		//		if (!mat) continue;
		//		mat->SetOpaque(true);
		//		mat->SetValue(0, "g_EmissiveColor", color);
		//	}
		//}
		
	}

	return voxelObject;
}

std::shared_ptr<KdGameObject> VoxelManager::AcquireVoxel(const KdVector4& baseColor)
{
	auto voxelObject = PopValidPooledVoxel();
	if (!voxelObject) return nullptr;

	ApplyFragmentBaseColor(voxelObject, KdVector4(baseColor.x, baseColor.y, baseColor.z, 1.0f));
	voxelObject->SetEnable(true);
	if (auto collider = voxelObject->GetComponent<KdColliderComponent>())
	{
		collider->SetEnable(true);
	}
	return voxelObject;
}

// プールから1個取り出す。すでに破棄済み（Destroy 済みで親から外れる）の個体は捨てて次を探す。
// 破棄済みを貸し出すと、プールには残っているのに画面に出てこない破片になる。
std::shared_ptr<KdGameObject> VoxelManager::PopValidPooledVoxel()
{
	while (!m_pool.empty())
	{
		PoolVoxel voxel = m_pool.back();
		m_pool.pop_back();

		if (!voxel.object) continue;
		m_pooledSet.erase(voxel.object.get());

		if (voxel.object->IsDestroy()) continue;
		return voxel.object;
	}
	return nullptr;
}

void VoxelManager::ReleaseVoxel(const std::shared_ptr<KdGameObject>& voxelObject)
{
	if (!voxelObject) return;

	// 二重返却すると同じ個体が2回貸し出され、色や状態が混ざる。すでにプール内なら何もしない
	if (!m_pooledSet.insert(voxelObject.get()).second) return;

	voxelObject->RemoveComponent<KdExplodePieceComponent>();
	voxelObject->RemoveComponent<KdVoxelAttractComponent>();

	PoolVoxel voxel;
	voxel.object = voxelObject;

	voxelObject->SetEnable(false);
	if (auto collider = voxelObject->GetComponent<KdColliderComponent>())
	{
		collider->SetEnable(false);
	}
	//ApplyFragmentBaseColor(voxelObject, KdVector4(0.0f, 0.0f, 0.0f, 1.0f));
	//ApplyFragmentEmissive(voxelObject, KdVector4(0.0f, 0.0f, 0.0f, 0.0f));
	m_pool.push_back(voxel);
}

void VoxelManager::ApplyFragmentBaseColor(
	const std::shared_ptr<KdGameObject>& voxelObject,
	const KdVector4& color) 
{
	if (!voxelObject) return;

	auto renderer =
		voxelObject->GetComponent<KdModelRendererComponent>();

	if (!renderer) return;

	renderer->InstantiateAllMaterials();

	for (const auto& material : renderer->GetMaterials())
	{
		if (!material) continue;

		material->SetValue(
			0,
			"g_BaseColor",
			color);
	}
}
void VoxelManager::ApplyFragmentEmissive(
	const std::shared_ptr<KdGameObject>& voxelObject,
	const KdVector4& emissive) 
{
	if (!voxelObject) return;

	auto renderer =
		voxelObject->GetComponent<KdModelRendererComponent>();

	if (!renderer) return;

	renderer->InstantiateAllMaterials();

	for (const auto& material : renderer->GetMaterials())
	{
		if (!material) continue;

		material->SetValue(
			0,
			"g_EmissiveColor",
			emissive);
	}
}
//=========================================================
// マテリアルプール
//=========================================================
void VoxelManager::BuildMaterialPool()
{
	m_colorMaterialPool.clear();
	m_colorMaterialPool.resize(kColorCount);

	if (m_pool.empty()) return;

	auto voxelObject = m_pool.front().object;
	if (!voxelObject) return;

	auto renderer = voxelObject->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	const auto& materials = renderer->GetMaterials();
	if (materials.empty()) return;

	auto sourceMaterial = materials[0];
	if (!sourceMaterial) return;

	// 色相を均等に割り振ったカラー別マテリアルを生成
	for (int i = 0; i < kColorCount; i++)
	{
		auto material = sourceMaterial->Clone();

		const float hue = (kHueFullDeg / kColorCount) * i;
		const KdVector3 rgb = HsvToRgb(hue, kVoxelSaturation, kVoxelValue);
		const KdVector4 color(rgb.x, rgb.y, rgb.z, 1.0f);

		material->SetValue(0, "g_BaseColor", color);
		//material->SetValue(0, "g_EmissiveColor", MakeFragmentEmission(color));

		m_colorMaterialPool[i] = material;
	}
}

const std::shared_ptr<KdMaterial>& VoxelManager::GetColorMaterial(int index) const
{
	static std::shared_ptr<KdMaterial> emptyMaterial;

	if (m_colorMaterialPool.empty())
	{
		return emptyMaterial;
	}

	index = std::clamp(index, 0, static_cast<int>(m_colorMaterialPool.size()) - 1);
	return m_colorMaterialPool[index];
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void VoxelManager::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	m_voxelPrefab.Editor_ImGui(u8"VoxelPrefab");
	ImGui::DragInt(u8"Pool Size", &m_poolSize, 1, 100, 10000);
	ImGui::Text(u8"残りPool数 : %d", static_cast<int>(m_pool.size()));
}

void VoxelManager::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_voxelPrefab.Deserialize("VoxelPrefab", jsonData);
	KdJsonUtility::GetValue(jsonData, "PoolSize", &m_poolSize);
}

void VoxelManager::PostDeserialize()
{
	m_voxelPrefab.Link();
}

void VoxelManager::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_voxelPrefab.Serialize("VoxelPrefab", outJson);
	outJson["PoolSize"] = m_poolSize;
}
