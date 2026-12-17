#include "KdFramework.h"
#include "Laser.h"
#include "../Character/Tank.h"
#include "../Character/Fighteraircraft.h"
#include "Component/KdAnimationComponent.h"
#include "Component/KdColliderComponent.h"
#include "Component/KdBreakableComponent.h"

SetClassAssembly(Laser, "Component/Script/Effect");

namespace
{
	const KdVector3 kDownDirection = KdVector3(0.0f, -1.0f, 0.0f); // レーザーの照射方向（真下）

	//=========================================================
	// ビーム・インパクトの見た目
	//=========================================================
	constexpr float kBeamThicknessScale        = 0.1f;  // 基本の太さ → ビーム本体のスケール変換倍率
	constexpr float kImpactThicknessPerStack   = 0.15f;  // インパクトの太さに加算するスタック1つあたりの値
	constexpr float kImpactHeightScaleRatio    = 0.25f; // インパクトの高さ（太さに対する比率）
	constexpr float kImpactHeightOffset        = 0.02f; // 着弾面からのインパクト浮かせ量（Z-fighting防止）
	constexpr float kImpactHalfProgressRatio   = 0.5f;  // インパクトアニメーションを一時停止する進行度
	constexpr float kFadeCompleteRatio         = 1.0f;  // フェード完了とみなす進行度

	//=========================================================
	// ダメージ
	//=========================================================
	constexpr int   kTankDamagePerStack = 3;     // Tankに与えるダメージ（スタック1つあたり）
	constexpr float kDirectionEpsilonSq = 1e-8f; // 方向ベクトルが「ゼロ」とみなす長さの二乗

	//=========================================================
	// 名前
	//=========================================================
	const char* const kImpactObjectName    = "LaserE";  // インパクトオブジェクト名
	const char* const kImpactAnimationName = "Impact";  // インパクトアニメーション名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Laser::Awake()
{
	KdComponent::Awake();
}

void Laser::Start()
{
	KdComponent::Start();

	auto impactObject = FindOrSpawnImpactObject();
	if (impactObject)
	{
		m_impactObject = impactObject;
		impactObject->SetEnable(false);
	}
}

void Laser::Update()
{
	KdComponent::Update();
	if (!m_isFiring) return;

	const float dt = KdTime::GetInstance().GetDeltaTime();
	if (m_isImpactHit)
	{
		m_timer += dt;
	}

	// プレイヤー追従：発射原点をプレイヤーの現在位置に同期
	if (m_player)
	{
		if (auto playerTransform = m_player->GetTransform())
		{
			m_origin = playerTransform->GetPosition();
		}
	}

	// レイキャストによる障害物・地面までの距離測定
	float hitDistance = m_maxLength;
	std::shared_ptr<KdGameObject> hitObject;
	const bool isHit = CastRay(m_origin, hitDistance, hitObject);
	const float targetLength = isHit ? hitDistance : m_maxLength;

	// ビームの伸長更新
	m_currentLength = std::min(m_currentLength + m_extendSpeed * dt, targetLength);
	const bool isReached = isHit && (m_currentLength >= targetLength);

	// 太さとフェード処理の更新
	float thickness = m_thickness;
	if (m_timer > m_minDuration)
	{
		// フェード開始に伴い、一時停止していたインパクトアニメーションを再開
		if (!m_isImpactResumed && m_isImpactHalfPaused)
		{
			if (auto impact = m_impactObject.lock())
			{
				if (auto animation = impact->GetComponent<KdAnimationComponent>())
				{
					animation->Resume();
				}
			}
			m_isImpactResumed = true;
		}

		// フェードアウト計算
		const float fadeRatio = (m_timer - m_minDuration) / m_fadeTime;
		if (fadeRatio >= kFadeCompleteRatio)
		{
			Finish();
			return;
		}
		thickness *= (1.0f - fadeRatio);
	}

	// ビーム本体のトランスフォーム反映
	ApplyBeam(m_currentLength, thickness * kBeamThicknessScale);

	// 着弾インパクトの反映
	const float impactThickness = std::min(
		static_cast<float>(m_stackCount) * kImpactThicknessPerStack + thickness * kBeamThicknessScale,
		thickness);
	ApplyImpact(isReached, m_origin + kDownDirection * m_currentLength, impactThickness);
}

void Laser::LateUpdate()
{
	KdComponent::LateUpdate();
	if (!m_isImpactHit) return;

	if (m_hitTimer > 0.0f)
	{
		const float dt = KdTime::GetInstance().GetDeltaTime();
		m_hitTimer -= dt;
	}
	ApplyHitDamage(); // 着弾中は毎フレーム当たり判定・破壊判定を実行
}

//=========================================================
// 公開制御API
//=========================================================
void Laser::Fire(const KdVector3& origin)
{
	m_origin = origin;
	m_currentLength = 0.0f;
	m_timer = 0.0f;
	m_isFiring = true;

	m_isImpactHit = false;
	m_isImpactHalfPaused = false;
	m_isImpactResumed = false;

	ApplyBeam(0.0f, m_thickness);
	ApplyImpact(false, KdVector3::Zero, 0.0f);
}

//=========================================================
// 内部処理
//=========================================================
std::shared_ptr<KdGameObject> Laser::FindOrSpawnImpactObject()
{
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return nullptr;

	auto existing = scene->Find(kImpactObjectName);
	if (existing)
	{
		return std::dynamic_pointer_cast<KdGameObject>(existing->shared_from_this());
	}
	return nullptr;
}

bool Laser::CastRay(const KdVector3& origin, float& outDistance, std::shared_ptr<KdGameObject>& outHitObject) const
{
	KdRayInfo ray;
	ray.startPos = origin;
	ray.rayDir = kDownDirection;
	ray.range = m_maxLength;
	ray.collisionMask = m_collisionMask;

	KdRayResult result = KdColliderManager::GetInstance().RayCast(ray);
	if (!result.isHit) return false;

	outDistance = (result.hitPos - origin).Length();

	if (auto shape = result.other.lock())
	{
		outHitObject = shape->m_gameObject.lock();
	}
	return true;
}

void Laser::ApplyBeam(float length, float thickness)
{
	auto owner = GetGameObject();
	if (!owner) return;

	auto transform = owner->GetTransform();
	if (!transform) return;

	transform->SetPosition(m_origin);
	transform->SetScale(KdVector3(thickness, length, thickness));
}

void Laser::ApplyImpact(bool isHit, const KdVector3& hitPosition, float thickness)
{
	auto impactObject = m_impactObject.lock();
	if (!impactObject) return;

	auto animation = impactObject->GetComponent<KdAnimationComponent>();
	if (!animation) return;

	if (!isHit)
	{
		impactObject->SetEnable(false);
		if (animation->GetProgressRatio(kImpactAnimationName) > 0.0f)
		{
			animation->Stop();
		}
		m_isImpactHit = false;
		m_isImpactHalfPaused = false;
		m_isImpactResumed = false;
		return;
	}

	auto transform = impactObject->GetTransform();
	if (!transform) return;

	impactObject->SetEnable(true);
	transform->SetPosition(hitPosition + KdVector3(0.0f, kImpactHeightOffset, 0.0f));
	transform->SetScale(KdVector3(thickness, thickness * kImpactHeightScaleRatio, thickness));

	// 着弾した瞬間：アニメーション再生開始
	if (!m_isImpactHit)
	{
		animation->Play(kImpactAnimationName, false);
		m_isImpactHit = true;
	}

	// 進行度が50%に達したら一旦ポーズ
	if (!m_isImpactHalfPaused && animation->GetProgressRatio(kImpactAnimationName) >= kImpactHalfProgressRatio)
	{
		animation->Pause();
		m_isImpactHalfPaused = true;
	}
}

void Laser::ApplyHitDamage()
{
	int tankHitCount = 0;
	auto impactObject = m_impactObject.lock();
	if (!impactObject) return;

	auto collider = impactObject->GetComponent<KdColliderComponent>();
	if (!collider || !collider->HitCheck(m_collisionMask)) return;

	for (auto& result : collider->GetResults())
	{
		auto otherShape = result.other.lock();
		if (!otherShape) continue;

		auto otherObject = otherShape->m_gameObject.lock();
		if (!otherObject) continue;

		// --- Tank 処理を優先 ---
		if (auto tank = otherObject->GetComponent<Tank>())
		{
			if (m_hitTimer <= 0.0f)
			{
				// ダメージ量（簡易）：スタック数ベース
				const int damage = m_stackCount * kTankDamagePerStack;
				tank->TakeDamage(damage);
				++tankHitCount;
			}
			continue;
		}
		if (auto FEnemy = otherObject->GetComponent<Fighteraircraft>())
		{
			if (m_hitTimer <= 0.0f)
			{
				// ダメージ量（簡易）：スタック数ベース
				FEnemy->IsRetreating();
				++tankHitCount;
			}
			continue;
		}

		auto breakable = otherObject->GetComponent<KdBreakableComponent>();
		if (!breakable) continue;

		KdVector3 normal = result.pushVector;
		const bool hasNormal = normal.LengthSquared() >= kDirectionEpsilonSq;
		if (hasNormal) normal.Normalize();

		auto impactTransform = impactObject->GetTransform();
		const KdVector3 impactPosition = impactTransform ? impactTransform->GetPosition() : m_origin;

		// レイキャストで正確な衝突点を算出
		KdRayInfo ray;
		ray.startPos = impactPosition;
		auto otherTransform = otherObject->GetTransform();
		if (!hasNormal && !otherTransform) continue;
		ray.rayDir = hasNormal ? -normal : (otherTransform->GetPosition() - impactPosition);
		if (ray.rayDir.LengthSquared() < kDirectionEpsilonSq) continue;
		ray.rayDir.Normalize();
		ray.range = m_maxLength;
		ray.collisionMask = m_collisionMask;

		KdRayResult rayResult = KdColliderManager::GetInstance().RayCast(ray);

		bool rayHitTarget = false;
		if (rayResult.isHit)
		{
			auto rayShape = rayResult.other.lock();
			auto rayObject = rayShape ? rayShape->m_gameObject.lock() : nullptr;
			rayHitTarget = rayObject.get() == otherObject.get();
		}

		BreakHitInfo hitInfo;
		hitInfo.pObj = otherObject.get();
		hitInfo.pBreaker = GetGameObject() ? GetGameObject().get() : nullptr;
		// 別オブジェクトへのレイ命中位置を、この対象の破壊位置に流用しない。
		hitInfo.hitPos = rayHitTarget ? rayResult.hitPos : result.hitPos;

		breakable->BreakByRayHit(hitInfo);
	}

	// Tankにダメージを与えたら次の判定までクールダウン
	if (tankHitCount > 0)
	{
		m_hitTimer = m_hitInterval;
	}
}

void Laser::Finish()
{
	m_isFiring = false;
	m_isEnd = true;
	if (auto owner = GetGameObject()) owner->Destroy();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Laser::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::DragFloat("MaxLength", &m_maxLength, 0.5f, 1.0f, 500.0f);
	ImGui::DragFloat("ExtendSpeed", &m_extendSpeed, 1.0f, 1.0f, 1000.0f);
	ImGui::DragFloat("MinDuration", &m_minDuration, 0.01f, 0.0f, 10.0f);
	ImGui::DragFloat("FadeTime", &m_fadeTime, 0.01f, 0.01f, 5.0f);
	ImGui::DragFloat("Thickness", &m_thickness, 0.01f, 0.01f, 10.0f);
}

void Laser::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_maxLength   = jsonData.value("maxLength", m_maxLength);
	m_extendSpeed = jsonData.value("extendSpeed", m_extendSpeed);
	m_minDuration = jsonData.value("minDuration", m_minDuration);
	m_fadeTime    = jsonData.value("fadeTime", m_fadeTime);
	m_thickness   = jsonData.value("thickness", m_thickness);
}

void Laser::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	outJson["maxLength"]   = m_maxLength;
	outJson["extendSpeed"] = m_extendSpeed;
	outJson["minDuration"] = m_minDuration;
	outJson["fadeTime"]    = m_fadeTime;
	outJson["thickness"]   = m_thickness;
}

void Laser::PostDeserialize()
{
}
