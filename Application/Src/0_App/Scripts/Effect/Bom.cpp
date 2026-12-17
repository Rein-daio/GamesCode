#include "KdFramework.h"
#include "Bom.h"
#include "../Character/Player.h"
#include "../UI/Score.h"
#include "Component/KdModelRendererComponent.h"
#include "Component/KdColliderComponent.h"
#include "Component/KdAnimationComponent.h"

SetClassAssembly(Bom, "Component/Script/Effect");

namespace
{
	//=========================================================
	// 爆発の見た目
	//=========================================================
	constexpr float kExplosionColorR = 1.0f; // 爆発カラー R
	constexpr float kExplosionColorG = 0.5f; // 爆発カラー G（オレンジ）
	constexpr float kExplosionColorB = 0.0f; // 爆発カラー B

	constexpr float kScaleGrowthRate      = 1.005f; // 1フレームあたりの拡大倍率
	constexpr float kMaxScaleLengthFactor = 25.0f;  // 拡大上限（スケール長 = ダメージ × この値）
	constexpr float kReferenceFps         = 60.0f;  // kScaleGrowthRate の基準フレームレート
	constexpr float kFadeCurvePower = 1.5f;   // 透過カーブ（1.0=一定の速さ、大きいほど最初はゆっくり→終盤に一気に透ける）
	//=========================================================
	// ヒット時のサイズ変化・スコア
	//=========================================================
	constexpr float kSizeUpMinDivisor = 4.0f;    // サイズ変化の下限側（-ダメージ / この値）
	constexpr int   kScoreRandomMin   = 1000;     // スコア乱数の最小値
	constexpr int   kScoreRandomMax   = 100000;   // スコア乱数の最大値

	//=========================================================
	// 名前
	//=========================================================
	const char* const kExplosionAnimationName = "MissileExplosion_Action"; // 爆発アニメーション名
	const char* const kScoreObjectName        = "Num";                     // スコアテキストのオブジェクト名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Bom::Awake()
{
	KdComponent::Awake();
}

void Bom::Start()
{
	KdComponent::Start();

	auto animation = m_animationComponent.GetRefComponent();
	if (animation)
	{
		animation->Play(kExplosionAnimationName);
	}
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto scoreObject = scene->Find(kScoreObjectName);
	if (scoreObject) m_scoreObject = scoreObject;

	m_explodeTimer = m_explodeTimerMax;
}

void Bom::Update()
{
	KdComponent::Update();

	const float dt = KdTime::GetInstance().GetDeltaTime();
	UpdateScale(dt);
	UpdateColor();
}

void Bom::LateUpdate()
{
	KdComponent::LateUpdate();
	const float dt = KdTime::GetInstance().GetDeltaTime();
	UpdateExplosion(dt);
}

//=========================================================
// 制御・情報取得API
//=========================================================
void Bom::Setup(float damage)
{
	m_damage = damage;
}

void Bom::UpdateColor()
{
	auto owner = GetGameObject();
	if (!owner) return;

	auto renderer = owner->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	auto& materials = renderer->GetMaterials();
	if (materials.empty()) return;

	// 爆発の全期間をかけて徐々に透過していく（アルファ 1.0 → 0.0）
	// 残り時間の割合（1→0）を使うので、m_explodeTimerMax が何秒でも同じ見え方になる
	const float lifeRatio = (m_explodeTimerMax > 0.0f)
		? std::clamp(m_explodeTimer / m_explodeTimerMax, 0.0f, 1.0f)
		: 0.0f;

	KdVector4 color;
	color.x = kExplosionColorR;
	color.y = kExplosionColorG;
	color.z = kExplosionColorB;
	color.w = std::pow(lifeRatio, kFadeCurvePower);

	for (auto& material : materials)
	{
		if (!material) continue;
		material->SetOpaque(true);
		material->SetValue(0, "g_BaseColor", color);
	}
}
//=========================================================
// 内部処理
//=========================================================
void Bom::UpdateScale(float dt)
{
	auto owner = GetGameObject();
	if (!owner) return;

	auto transform = owner->GetTransform();
	if (!transform) return;

	KdVector3 scale = transform->GetScale();
	const float maxScaleLength = m_damage * kMaxScaleLengthFactor;

	if (scale.Length() < maxScaleLength)
	{
		// 1フレームあたりの倍率を60FPS基準の毎秒倍率に直し、フレームレートに依存しないようにする
		scale *= std::pow(kScaleGrowthRate, dt * kReferenceFps);
	}
	transform->SetScale(scale);
}

void Bom::UpdateExplosion(float dt)
{
	m_explodeTimer -= dt;
	if (!m_isHitPlayer)
	{
		auto collider = m_damageArea.GetRefComponent();
		if (collider && collider->HitCheck(CollisionTags::Character))
		{
			for (auto& result : collider->GetResults())
			{
				auto otherShape = result.other.lock();
				if (!otherShape) continue;

				auto otherObject = otherShape->m_gameObject.lock();
				if (!otherObject) continue;

				auto player = otherObject->GetComponent<Player>();
				if (player)
				{
					if (!player->GetNotHit())
					{
						// プレイヤーを縮小し、縮小量に応じたスコアを加算
						auto sizeUp = KdRandom::GetFloat(-m_damage*2, -m_damage / kSizeUpMinDivisor);
						player->SetSizeUp(sizeUp);

						if (auto score = m_scoreObject ? m_scoreObject->GetComponent<Score>() : nullptr)
						{
							auto randomFactor = KdRandom::GetInt(kScoreRandomMin, kScoreRandomMax);
							score->SetScoreNum((sizeUp * randomFactor));
						}
						m_isHitPlayer = true;
					}

					return;
				}
			}
		}
	}

	if (m_explodeTimer <= 0.0f)
	{
		if (auto owner = GetGameObject()) owner->Destroy();
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Bom::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::DragFloat("Damage", &m_damage, 0.5f, 0.0f, 100.0f);
	ImGui::DragFloat("Explode Timer Max", &m_explodeTimerMax, 0.1f, 0.1f, 10.0f);
	ImGui::Text("Remaining Timer: %.2f", m_explodeTimer);

	if (auto collider = m_damageArea.GetRefComponent())
	{
		ImGui::Text("DamageArea Enabled: %s", collider->IsEnable() ? "true" : "false");
	}
	else
	{
		ImGui::Text("DamageArea: NOT SET");
	}

	m_damageArea.Editor_ImGui("m_damageArea");
	m_animationComponent.Editor_ImGui(u8"アニメーション");
}

void Bom::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	if (jsonData.contains("m_damage"))          m_damage          = jsonData["m_damage"];
	if (jsonData.contains("m_explodeTimerMax")) m_explodeTimerMax = jsonData["m_explodeTimerMax"];

	if (jsonData.contains("m_damageArea"))
		m_damageArea.Deserialize("m_damageArea", jsonData);
	if (jsonData.contains("m_animationComponent"))
		m_animationComponent.Deserialize("m_animationComponent", jsonData);
}

void Bom::PostDeserialize()
{
	m_damageArea.Link();
	m_animationComponent.Link();
}

void Bom::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["m_damage"]          = m_damage;
	outJson["m_explodeTimerMax"] = m_explodeTimerMax;
	m_damageArea.Serialize("m_damageArea", outJson);
	m_animationComponent.Serialize("m_animationComponent", outJson);
}
