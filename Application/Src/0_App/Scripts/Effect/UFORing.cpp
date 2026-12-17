#include "KdFramework.h"
#include "UFORing.h"
#include "../Character/Player.h"
#include "../Character/Tank.h"
#include "../Character/Fighteraircraft.h"
#include "../System/MapSystem.h"
#include "../System/VoxelManager.h"
#include "0_App/Scripts/UI/Score.h"
#include "Component/KdColliderComponent.h"
#include "Component/KdModelRendererComponent.h"
#include "Component/KdExplodePieceComponent.h"
#include "Component/KdVoxelAttractComponent.h"
#include "Component/KdVoxelizerComponent.h"
#include "Component/KdBreakableComponent.h"

#ifdef min
#undef min
#endif
#ifdef max
#undef max
#endif

SetClassAssembly(UFORing, "Component/Script/Effect");

namespace
{
	//=========================================================
	// 吸引（SuckPiece / 破片への吸引コンポーネント付与）
	//=========================================================
	constexpr float kPieceAngularVelocityRange = 50.0f; // 破片の角速度の範囲（±）
	constexpr float kPieceAngularFactorMin     = 2.0f;  // 角速度に掛ける倍率の最小値
	constexpr float kPieceAngularFactorMax     = 6.0f;  // 角速度に掛ける倍率の最大値
	constexpr float kPieceLifetimeMin          = 0.5f;  // 吸引される破片の寿命の最小値（秒）
	constexpr float kPieceLifetimeMax          = 3.0f;  // 吸引される破片の寿命の最大値（秒）

	constexpr float kVoxelSizeMin = 1.0f; // SuckPiece変換時のボクセルサイズ下限
	constexpr float kVoxelSizeMax = 3.0f; // SuckPiece変換時のボクセルサイズ上限

	//=========================================================
	// 確率的な破壊判定
	//=========================================================
	constexpr float kBreakCheckInterval = 0.3f; // 破壊判定のインターバル（秒）
	constexpr int   kBreakRollMax       = 100;  // 破壊判定の乱数上限
	constexpr int   kBreakChanceGainMax = 5;    // 破壊失敗時にカウンタへ加算する上限
	constexpr float kBreakRayRange      = 2.0f; // 破壊位置検出レイの長さ

	//=========================================================
	// リングの拡大・移動
	//=========================================================
	const KdVector3 kScaleGrowthPerSecond = KdVector3(7.5f, 2.5f, 7.5f); // 1秒あたりのスケール増加量
	constexpr float kScaleGrowthPlayerFactor = 3.0f;  // プレイヤーのスケールが拡大速度へ与える倍率
	constexpr float kMaxScaleX               = 75.0f; // スケール上限 X（吸引補正を加える前）
	constexpr float kMaxScaleY               = 50.0f; // スケール上限 Y（吸引補正を加える前）
	constexpr float kMaxScaleZ               = 75.0f; // スケール上限 Z（吸引補正を加える前）

	constexpr float kFollowStrengthXZ        = 1.0f;  // XZ軸のプレイヤー追従の強さ
	constexpr float kDescendSpeedBase        = 30.0f; // Y軸の降下速度（基本値）
	constexpr float kDescendSpeedPlayerScale = 1.5f;  // 降下速度に加算するプレイヤーYスケール倍率

	//=========================================================
	// カラーアニメーション
	//=========================================================
	constexpr float kColorCycleSpeed  = 2.0f; // 色変化の速さ
	constexpr float kColorPhaseGreen  = 2.0f; // G成分の位相ずれ
	constexpr float kColorPhaseBlue   = 4.0f; // B成分の位相ずれ

	//=========================================================
	// 名前
	//=========================================================
	const char* const kSoundManagerName = "SoundManeger"; // サウンド管理オブジェクト名（綴りは既存シーンに合わせる）
	const char* const kSuckSoundName    = "Suck";         // 吸引SE名

	const char* const kVoxelPieceName  = "VoxelPiece";
	const char* const kBreakPieceName  = "BreakPiece";
	const char* const kSuckPieceName   = "SuckPiece";
	const char* const kSuckEnemyName   = "TankEnemy";
	const char* const kSuckEnemy2Name   = "FEnemy";
	const char* const kSymbolPieceName = "SymbolPiece";
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void UFORing::Awake()
{
	KdComponent::Awake();
}

void UFORing::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// サウンドマネージャーの参照取得
	auto soundObject = scene->Find(kSoundManagerName);
	if (soundObject && soundObject->GetComponent<KdSoundComponent>())
	{
		m_soundObject = soundObject;
	}

	// マップオブジェクトおよびVoxelizerの参照取得
	auto mapObject = scene->Find("Map");
	if (mapObject && mapObject->GetComponent<MapSystem>())
	{
		m_mapObject = mapObject;
		m_voxelizer = mapObject->GetComponent<KdVoxelizerComponent>();
	}

	// VoxelManagerの参照取得
	auto voxelManagerObject = scene->Find("VoxelManager");
	if (voxelManagerObject)
	{
		m_voxelManager = voxelManagerObject->GetComponent<VoxelManager>();
	}
}

void UFORing::Update()
{
	KdComponent::Update();

	UpdateLife();
	UpdateRingMove();
	UpdateColor();
}

void UFORing::LateUpdate()
{
	KdComponent::LateUpdate();

	SuckupCollisionPhase();
}

//=========================================================
// サウンド
//=========================================================
void UFORing::PlaySE(const std::string& name)
{
	if (!m_soundObject) return;

	if (auto soundComponent = m_soundObject->GetComponent<KdSoundComponent>())
	{
		// すでに鳴っている間は重ねて鳴らさない
		if (!soundComponent->IsPlaying(name))
		{
			soundComponent->Play(name);
		}
	}
}

//=========================================================
// 寿命
//=========================================================
void UFORing::UpdateLife()
{
	const float dt = KdTime::GetInstance().GetDeltaTime();
	m_lifetime -= dt;

	if (m_lifetime <= 0.0f)
	{
		if (auto owner = GetGameObject()) owner->Destroy();
	}
}

//=========================================================
// 吸引
//=========================================================
void UFORing::SuckupCollisionPhase()
{
	auto collider = m_ringCollider.GetRefComponent();
	if (!collider || !collider->HitCheck(CollisionTags::SuckObject)) return;

	for (auto& result : collider->GetResults())
	{
		auto shape = result.other.lock();
		if (!shape) continue;

		auto otherObject = shape->m_gameObject.lock();
		if (!otherObject) continue;
		auto targetObject = otherObject;
		const std::string& name = otherObject->GetName();
		if (name == kSuckPieceName||name == kSuckEnemyName||name == kSuckEnemy2Name)
		{
			if (otherObject->GetComponent<Tank>())
			{
				auto tank = otherObject->GetComponent<Tank>();
				if (!tank) continue;

				if (tank->GetHP() > 15)
				{
					// 体力が15より大きければ10ダメージ
					tank->TakeDamage(10);
					continue;
				}

				// 体力15以下ならタンクを吸収
				// このフレームで吸収する対象をタンク1体に限定
				//otherObject->Destroy();
				PlaySE(kSuckSoundName);
				
			}

			if (otherObject->GetComponent<Fighteraircraft>())
			{
				//otherObject->Destroy();

				PlaySE(kSuckSoundName);
			}


			

			// SuckPieceの場合はボクセルオブジェクトに変換

			targetObject = ConvertSuckPieceToVoxel(otherObject);
			if (!targetObject) continue;
		}
	
		if (name != kVoxelPieceName && name != kBreakPieceName && name != kSuckPieceName && name != kSymbolPieceName)
		{
			continue;
		}
		// まだ吸引コンポーネントがアタッチされていない場合のみ設定
		if (!targetObject->GetComponent<KdVoxelAttractComponent>())
		{
			if (!targetObject->GetComponent<KdExplodePieceComponent>())
			{
				auto explode = targetObject->AddComponent<KdExplodePieceComponent>();
				explode->m_velocity = { 0.0f, 0.0f, 0.0f };
				explode->m_angularVelocity = KdVector3{ KdRandom::GetFloat(-kPieceAngularVelocityRange, kPieceAngularVelocityRange) }
					* KdRandom::GetFloat(kPieceAngularFactorMin, kPieceAngularFactorMax);
				explode->m_lifeTime = KdRandom::GetFloat(kPieceLifetimeMin, kPieceLifetimeMax);
			}

			auto attract = targetObject->AddComponent<KdVoxelAttractComponent>();
			if (attract)
			{
				attract->SetTarget(m_player);
				if (m_player)
				{
					if (auto playerComponent = m_player->GetComponent<Player>())
					{
						playerComponent->SetVoxelAttract(attract);
					}
				}

				auto voxelCollider = targetObject->GetComponent<KdColliderComponent>();
				attract->SetColl(voxelCollider);

				PlaySE(kSuckSoundName);
			}
		}
	}
}

std::shared_ptr<KdGameObject> UFORing::ConvertSuckPieceToVoxel(const std::shared_ptr<KdGameObject>& suckPieceObject)
{
	if (!suckPieceObject) return nullptr;

	auto transform = suckPieceObject->GetTransform();
	if (!transform || !m_mapObject || !m_voxelizer || !m_voxelManager) return suckPieceObject;

	const KdVector3 center = transform->GetPosition();
	const float size = std::clamp(transform->GetScale().x, kVoxelSizeMin, kVoxelSizeMax);

	// KdVoxelizerComponentのカラーパレットからランダム選択してプールから生成
	const int colorIndex = KdRandom::GetInt(0, m_voxelManager->GetColorCount() - 1);
	auto voxelObject = m_voxelizer->InstantiateVoxelPiece(center, size, colorIndex);
	if (!voxelObject) return suckPieceObject;

	// 元のSuckPieceオブジェクトを破棄
	suckPieceObject->Destroy();
	return voxelObject;
}

//=========================================================
// 破壊
//=========================================================
void UFORing::BreakCollisionPhase()
{
	m_breakInterval = kBreakCheckInterval;
	auto owner = GetGameObject();
	if (!owner) return;

	auto transform = owner->GetTransform();
	if (!transform) return;

	auto collider = m_ringCollider.GetRefComponent();
	if (!collider || !collider->HitCheck(CollisionTags::BreakableObject)) return;

	for (auto& result : collider->GetResults())
	{
		// 確率的に破壊処理を行う
		if (m_breakChance < KdRandom::GetInt(0, kBreakRollMax))
		{
			m_breakChance += KdRandom::GetInt(0, kBreakChanceGainMax);
			continue;
		}
		else
		{
			m_isBreak = true;
			m_breakChance = kDefaultBreakChance;
		}

		auto otherShape = result.other.lock();
		if (!otherShape) continue;

		auto otherObject = otherShape->m_gameObject.lock();
		if (!otherObject) continue;

		auto breakable = otherObject->GetComponent<KdBreakableComponent>();
		if (!breakable) continue;

		const KdVector3 ringPosition   = transform->GetPosition();
		auto otherTransform = otherObject->GetTransform();
		if (!otherTransform) continue;
		const KdVector3 objectPosition = otherTransform->GetPosition();

		// レイキャストで正面の衝突点を検出
		KdRayInfo ray;
		ray.startPos = ringPosition;
		ray.rayDir = (objectPosition - ringPosition);
		ray.rayDir.Normalize();
		ray.range = kBreakRayRange;
		ray.collisionMask = CollisionTags::BreakableObject;

		KdRayResult rayResult = KdColliderManager::GetInstance().RayCast(ray);

		BreakHitInfo hitInfo;
		hitInfo.pObj = otherObject.get();
		hitInfo.hitPos = rayResult.isHit ? rayResult.hitPos : result.hitPos;

		breakable->BreakByRayHit(hitInfo);
	}
}

//=========================================================
// リングの移動・見た目
//=========================================================
void UFORing::UpdateRingMove()
{
	const float dt = KdTime::GetInstance().GetDeltaTime();
	auto owner = GetGameObject();
	if (!owner) return;

	auto transform = owner->GetTransform();
	if (!transform || !m_player) return;

	auto playerTransform = m_player->GetTransform();
	if (!playerTransform) return;

	const KdVector3 playerPosition = playerTransform->GetPosition();
	const KdVector3 playerScale    = playerTransform->GetScale();
	KdVector3 ringPosition         = transform->GetPosition();

	// スケール更新（上限値あり）
	KdVector3 currentScale = transform->GetScale();
	currentScale += (kScaleGrowthPerSecond + playerScale * kScaleGrowthPlayerFactor) * dt;
	currentScale.x = (std::min)(currentScale.x, kMaxScaleX + m_suckupScale.x);
	currentScale.y = (std::min)(currentScale.y, kMaxScaleY + m_suckupScale.y);
	currentScale.z = (std::min)(currentScale.z, kMaxScaleZ + m_suckupScale.z);
	transform->SetScale(currentScale);

	// XZ軸：プレイヤー位置へ補間追従
	ringPosition.x += (playerPosition.x - ringPosition.x) * kFollowStrengthXZ * dt;
	ringPosition.z += (playerPosition.z - ringPosition.z) * kFollowStrengthXZ * dt;

	// Y軸：一定速度で降下
	const float descendSpeed = kDescendSpeedBase + playerScale.y * kDescendSpeedPlayerScale;
	ringPosition.y -= descendSpeed * dt;
	if (auto map = m_mapObject ? m_mapObject->GetComponent<MapSystem>() : nullptr)
	{
		if (ringPosition.y<=map->GetBottomY())
		{
			ringPosition.y = map->GetBottomY();
		}
	}
	transform->SetPosition(ringPosition);
}

void UFORing::UpdateHitRingMove()
{
	auto owner = GetGameObject();
	if (!owner) return;

	auto transform = owner->GetTransform();
	if (!transform) return;

	const KdVector3 currentScale = transform->GetScale();

	// コリジョン形状のサイズ変更
	if (auto collider = m_ringCollider.GetRefComponent())
	{
		if (auto box = std::dynamic_pointer_cast<KdCollisionShapeBox>(collider->GetCollisionShape()))
		{
			box->m_width  = currentScale.x;
			box->m_height = currentScale.y;
			box->m_depth  = currentScale.z;
		}
	}
}

void UFORing::UpdateColor()
{
	auto owner = GetGameObject();
	if (!owner) return;

	auto renderer = owner->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	auto& materials = renderer->GetMaterials();
	if (materials.empty()) return;

	const float time = KdTime::GetInstance().GetTime();

	// RGBを位相をずらしたサイン波で変化させる（0.0〜1.0）。アルファは残り寿命でフェードアウト
	KdVector4 color;
	color.x = (sinf(time * kColorCycleSpeed) + 1.0f) * 0.5f;
	color.y = (sinf(time * kColorCycleSpeed + kColorPhaseGreen) + 1.0f) * 0.5f;
	color.z = (sinf(time * kColorCycleSpeed + kColorPhaseBlue) + 1.0f) * 0.5f;
	color.w = std::clamp(m_lifetime, 0.0f, 1.0f);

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
void UFORing::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_ringCollider.Editor_ImGui("Ring Collider");
}

void UFORing::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_ringCollider.Deserialize("m_ringCol", jsonData);
}

void UFORing::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_ringCollider.Serialize("m_ringCol", outJson);
}

void UFORing::PostDeserialize()
{
	m_ringCollider.Link();
}
