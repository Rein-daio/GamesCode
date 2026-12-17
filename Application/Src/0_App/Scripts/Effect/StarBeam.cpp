#include "KdFramework.h"
#include "StarBeam.h"
#include "Component/KdModelRendererComponent.h"
#include "Component/KdVoxelAttractComponent.h"

SetClassAssembly(StarBeam, "Component/Script/Effect");

namespace
{
	//=========================================================
	// HSV→RGB 変換（S=1.0, V=1.0）
	//=========================================================
	constexpr float kHueMaxDeg       = 360.0f; // 色相の最大値（度）
	constexpr float kHueSectorDeg    = 60.0f;  // 色相の1区画の角度（度）
	constexpr int   kHueSectorCount  = 6;      // 色相の区画数
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void StarBeam::Awake()
{
	KdComponent::Awake();
}

void StarBeam::Start()
{
	KdComponent::Start();
	m_timer = m_duration;

	ApplyRandomMaterialColor();
}

void StarBeam::Update()
{
	KdComponent::Update();

	auto owner = GetGameObject();
	if (!owner) return;

	// KdVoxelAttractComponentの発射が完了（着弾または射程切れ）したら自身も破棄
	auto attract = owner->GetComponent<KdVoxelAttractComponent>();
	if (attract && attract->IsShotEnd())
	{
		owner->Destroy();
		return;
	}

	// タイムアウトによる破棄（安全弁）
	const float dt = KdTime::GetInstance().GetDeltaTime();
	m_timer -= dt;
	if (m_timer <= 0.0f)
	{
		owner->Destroy();
	}
}

void StarBeam::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 公開制御API
//=========================================================
void StarBeam::SetDirection(const KdVector3& direction)
{
	m_direction = direction;
	m_direction.Normalize();
}

void StarBeam::SetLength(float length)
{
	m_length = length;
}

void StarBeam::SetDuration(float seconds)
{
	m_duration = seconds;
	m_timer = seconds;
}

//=========================================================
// 内部処理
//=========================================================
void StarBeam::ApplyRandomMaterialColor()
{
	auto owner = GetGameObject();
	if (!owner) return;

	auto renderer = owner->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	renderer->InstantiateAllMaterials();
	auto& materials = renderer->GetMaterials();
	if (materials.empty()) return;

	// HSV→RGBで鮮やかなランダムカラーを生成（S=1.0, V=1.0）
	const float hueDeg      = KdRandom::GetFloat(0.0f, kHueMaxDeg);
	const float hueSector   = hueDeg / kHueSectorDeg;
	const int   sectorIndex = static_cast<int>(hueSector);
	const float fraction    = hueSector - static_cast<float>(sectorIndex);
	const float low         = 0.0f;              // 最小成分
	const float falling     = 1.0f - fraction;   // 下降中の成分
	const float rising      = fraction;          // 上昇中の成分

	KdVector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	switch (sectorIndex % kHueSectorCount)
	{
	case 0: color = { 1.0f,    rising,  low,     1.0f }; break;
	case 1: color = { falling, 1.0f,    low,     1.0f }; break;
	case 2: color = { low,     1.0f,    rising,  1.0f }; break;
	case 3: color = { low,     falling, 1.0f,    1.0f }; break;
	case 4: color = { rising,  low,     1.0f,    1.0f }; break;
	case 5: color = { 1.0f,    low,     falling, 1.0f }; break;
	}

	for (auto& material : materials)
	{
		if (!material) continue;
		material->SetOpaque(true);
		material->SetValue(0, "g_BaseColor", color);
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void StarBeam::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	ImGui::DragFloat(u8"寿命(安全弁)", &m_duration, 0.01f, 0.0f, 10.0f);
}

void StarBeam::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	KdJsonUtility::GetValue(jsonData, "Duration", &m_duration);
}

void StarBeam::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	outJson["Duration"] = m_duration;
}

void StarBeam::PostDeserialize()
{
}
