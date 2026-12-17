#include "KdFramework.h"
#include "Player.h"
#include"Fighteraircraft.h"
#include "KdScene.h"
#include "../Effect/UFORing.h"
#include "../Effect/StarBeam.h"
#include "../UI/Gauge.h"
#include "../UI/Score.h"
#include "../System/MapSystem.h"
#include "../System/MouseController.h"
#include "../System/VoxelManager.h"
#include "../Camera/CameraZoon.h"
#include "../Camera/PlayerCamera.h"
#include"../Effect/Laser.h"
SetClassAssembly(Player, "Component/Script/Character");


//=========================================================
// ライフサイクルイベント
//=========================================================
void Player::Awake()
{
	KdComponent::Awake();
}

void Player::Start()
{
	KdComponent::Start();
	MoveStartPos();
}

void Player::Update()
{
	KdComponent::Update();

	MoveRelativeCamera();
	MoveDestroy();
	UpdateComboDecay();
	UpdateComboSound();
	UpdateCursorLock();
	UpdateShot();
	UpdateCameraMood();
	//UpdateSelfDestruct();
}

void Player::HeavyUpdate()
{
	KdComponent::HeavyUpdate();

	CollisionPhase();
	GroundCollisionPhase();
	UpdateRingPop();
	UpdateGauge();
	UpdatePassiveEnergyRegen();
	UpdateSizePop();
	UpdateVoxelAttracts();
}

void Player::LateUpdate()
{
	KdComponent::LateUpdate();
	ClampInsideMap();
}

//=========================================================
// 移動・初期位置処理
//=========================================================
void Player::MoveStartPos()
{
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto startPosObj = scene->Find("StartPos");
	if (startPosObj) m_startPos = startPosObj;
	if (m_startPos)
	{
		auto trans = GetGameObject()->GetTransform();
		if (trans)
		{
			trans->SetPosition(m_startPos->GetTransform()->GetPosition());
			trans->SetRotation(m_startPos->GetTransform()->GetRotation());
			trans->SetScale(m_startPos->GetTransform()->GetScale());
			m_baseY = trans->GetPosition().y;
		}
	}

	auto playerModelObj = scene->Find("PlayerModel");
	if (playerModelObj) m_playerModel = playerModelObj;

	auto gaugeObj = scene->Find("Gauge");
	if (gaugeObj)
	{
		m_gauge = gaugeObj;
		if (auto gaugeComp = m_gauge->GetComponent<Gauge>())
		{
			gaugeComp->SetMax(m_powerMax);
			gaugeComp->SetCurrentMax(m_powerCurrentMax);
			gaugeComp->SetValue(m_power);
			gaugeComp->SetShow();
		}
	}

	auto scoreObj = scene->Find("Num");
	if (scoreObj) m_scoreObj = scoreObj;

	// Map は GameScene が実行時に生成・差し替えするため、ここ（Awake）では保持しない。
	// 古いMapを指したまま解放されるのを防ぐため、使う時に ClampInsideMap で探し直す
	m_mapModel = nullptr;

	auto mapTargetObj = scene->Find("TargetPiece");
	if (mapTargetObj) m_mapTarget = mapTargetObj;

	auto cameraObj = scene->Find("PlayerCamera");
	if (cameraObj) m_spCamera = cameraObj;

	auto maincameraObj = scene->Find("MainCamera");
	if (maincameraObj) m_spMainCamera = maincameraObj;
	auto mgrObj = scene->Find("VoxelManager");

	if (mgrObj)
	{
		m_voxelManager =
			mgrObj->GetComponent<VoxelManager>();
	}
	if (m_playerModel && m_playerModel->GetComponent<KdModelRendererComponent>())
	{
		BuildPlayerBounds();
	}
}

void Player::MoveRelativeCamera()
{
	const auto& kb = KdInput::GetInstance().GetKeyboardState();

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	KdVector3 inputDir = KdVector3::Zero;

	// チュートリアル中は許可されるまで移動入力を受け付けない（慣性による減速は通常どおり）
	if (IsAbilityAllowed(AbilityMove))
	{
		if (kb.W) inputDir.z += 1.0f;
		if (kb.S) inputDir.z -= 1.0f;
		if (kb.A) inputDir.x -= 1.0f;
		if (kb.D) inputDir.x += 1.0f;
	}

	if (inputDir.LengthSquared() > 0.001f)
	{
		inputDir.Normalize();

		if (m_spCamera)
		{
			auto playerCam = m_spCamera->GetComponent<PlayerCamera>();
			if (playerCam)
			{
				float rotY = DirectX::XMConvertToRadians(playerCam->GetRotAngleY());
				KdMatrix camRot = KdMatrix::CreateRotationY(rotY);
				inputDir = KdVector3::TransformNormal(inputDir, camRot);
			}
		}

		// 最後に入力した方向を向きとして記憶（Playerの回転は使わない）
		m_facingDir = { inputDir.x, 0.0f, inputDir.z };
		m_facingDir.Normalize();
	}

	float dt = KdTime::GetInstance().GetDeltaTime();

	float speed = m_speed;

	speed -= (m_powerCurrentMax - 1.0f) * 1.25f;

	speed = std::max(speed, 3.0f);
	if (m_isKeyPressed)
	{
		speed *= 0.5f;
	}
	if (m_isShooting)
	{
		speed = 0.0f;
		inputDir = {};
		m_horizontalVelocity = {};
	}

	const float maxSpeed = speed;
	if (inputDir.LengthSquared() > 0.001f)
	{
		m_horizontalVelocity += inputDir * speed * dt;

		float len = m_horizontalVelocity.Length();

		if (len > maxSpeed)
		{
			m_horizontalVelocity.Normalize();
			m_horizontalVelocity *= maxSpeed;
		}
	}
	else
	{
		m_horizontalVelocity.x *= 0.98f;
		m_horizontalVelocity.z *= 0.98f;
	}

	KdVector3 pos = trans->GetPosition();
	pos.x += m_horizontalVelocity.x * dt;
	pos.z += m_horizontalVelocity.z * dt;
	trans->SetPosition(pos);


	KdVector3 moveDir =
	{
		m_horizontalVelocity.x,
		0.0f,
		m_horizontalVelocity.z
	};

	if (moveDir.LengthSquared() > 0.0001f)
	{
		moveDir.Normalize();

		/*trans->SetRotation(
			KdMath::LookRotationFromDir(moveDir)
		);*/
	}
	if (m_flashTimer >= 0)
	{
		m_flashTimer -= 0.1f;

		if (m_isFlashing)
		{
			if (auto renderer = m_playerModel->GetComponent<KdModelRendererComponent>())
			{

				//renderer->InstantiateAllMaterials();   // ★ 先に複製
				auto& mats = renderer->GetMaterials();
				if (!mats.empty())
				{
					KdVector4 color = { 0,0,0,0 };
					if (static_cast<int>(m_flashTimer * 10) % 2 == 1)
					{
						color = { 0.5f, 0.0f, 0.0f, 1.0f };
					}


					for (auto mat : mats)
					{
						if (!mat) continue;
						//mat->SetOpaque(true);
						mat->SetValue(0, "g_EmissiveColor", color);
					}
				}

			}
		}

	}
	else
	{
		if (m_isFlashing)
		{

			m_isFlashing = false;
			//m_flashTimer = m_flashDuration;
			if (auto renderer = GetGameObject()->GetComponent<KdModelRendererComponent>())
			{

				//renderer->InstantiateAllMaterials();   // ★ 先に複製
				auto& mats = renderer->GetMaterials();
				if (!mats.empty())
				{
					KdVector4 color = { 0.0f, 0.0f, 0.0f, 0.0f };

					for (auto mat : mats)
					{
						if (!mat) continue;
						//mat->SetOpaque(true);
						mat->SetValue(0, "g_EmissiveColor", color);
					}
				}

			}
		}

	}

}

void Player::MoveDestroy()
{
	// チュートリアル中は許可されるまでリング・レーザーを使えない
	if (!IsAbilityAllowed(AbilityRing)) return;

	if (m_laser != nullptr)
	{
		if (!m_laser->IsEnd())
		{
			return;
		}
		m_laser = nullptr;

	}



	auto anim = m_animationComponent.GetRefComponent();
	if (!anim) return;

	m_ringSpawnTimer += KdTime::GetInstance().GetDeltaTime();
	const auto& mouse = KdInput::GetInstance().GetMouseTracker();


	if (mouse.leftButton)
	{

		if (m_ringSpawnTimer >= m_ringSpawnInterval)
		{
			SpawnRing();
			m_ringSpawnTimer = 0.0f;
		}

		if (!m_isKeyPressed)
		{
			m_isKeyPressed = true;

			if (anim->IsPlaying("LitMove")) anim->Resume("LitMove");
			else anim->Play("LitMove", true);
		}
	}

	m_notHit = (
		mouse.leftButton ==
		DirectX::Mouse::ButtonStateTracker::RELEASED
		);

	if (m_rings.empty())
	{
		anim->Pause("LitMove");
		FireLasers();
		m_isKeyPressed = false;
	}
}

//=========================================================
// リング制御
//=========================================================
void Player::SpawnRing()
{
	if (static_cast<int>(m_rings.size()) >= m_ringSpawnMax)
	{
		return;
	}
	auto prefabAsset = m_ringPrefab.GetAsset();
	if (!prefabAsset) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto obj = scene->Instatiate(prefabAsset->guid);
	if (!obj) return;

	obj->SetSerializable(false);

	auto ring = obj->GetComponent<UFORing>();
	if (ring)
	{
		ring->SetPlayer(GetGameObject());
	}

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	KdVector3 playerPos = trans->GetPosition();
	KdVector3 playerScale = trans->GetScale();

	KdVector3 spawnPos = playerPos;
	spawnPos += -trans->GetUp();
	//spawnPos.y += (playerScale.y * 0.25f);

	auto ringTrans = obj->GetTransform();
	ringTrans->SetPosition(spawnPos);

	KdVector3 ringScale = playerScale * 0.25f;
	ringTrans->SetScale(ringScale);

	if (ring)
	{
		ring->SetSuckupScale(ringScale);
	}

	m_rings.push_back(obj);
	PlaySE("Ring");
}

void Player::UpdateRingPop()
{
	for (size_t i = 0; i < m_rings.size(); )
	{
		const auto& obj = m_rings[i];

		if (!obj || obj->IsDestroy())
		{
			m_rings.erase(m_rings.begin() + i);
			continue;
		}
		i++;
	}
}

//=========================================================
// ゲージ・サイズ統合リソース制御
//=========================================================
void Player::UpdateGauge()
{
	if (m_gauge)
	{
		if (auto gaugeComp = m_gauge->GetComponent<Gauge>())
		{
			gaugeComp->SetCurrentMax(m_powerCurrentMax);
			gaugeComp->SetValue(m_power);
		}
	}
}

void Player::FireLasers()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	if (!m_voxelManager) return;

	std::vector<std::shared_ptr<KdVoxelAttractComponent>> readyVoxels;
	readyVoxels.reserve(m_voxelAttracts.size());

	//---------------------------------------
	// 発射可能Voxel収集
	//---------------------------------------

	for (auto& voxel : m_voxelAttracts)
	{
		if (!voxel) continue;

		// 吸引が外れた（寿命でプールへ戻され、別の破片として再利用されている可能性がある）個体は撃たない。
		// これを返却すると、再利用中の新しい破片が消えて「出てこない」ことになる
		auto go = voxel->GetGameObject();
		if (!go || go->GetComponent<KdVoxelAttractComponent>() != voxel) continue;

		if (voxel->GetReload())
		{
			readyVoxels.push_back(voxel);
		}
	}

	const int shotCount =
		static_cast<int>(readyVoxels.size());

	if (shotCount <= 0)
	{
		return;
	}

	//---------------------------------------
	// レーザー生成
	//---------------------------------------

	SpawnLaser(
		trans->GetPosition(),
		shotCount);

	//---------------------------------------
	// Poolへ返却
	//---------------------------------------

	for (auto& voxel : readyVoxels)
	{
		auto go = voxel->GetGameObject();

		if (!go)
		{
			continue;
		}

		m_voxelManager->ReleaseVoxel(go);
	}

	m_voxelAttracts.clear();
}
void Player::SpawnLaser(const KdVector3& origin, int stackCount)
{
	auto beamAsset = m_laserBeamPrefab.GetAsset();
	//auto impactAsset = m_laserImpactPrefab.GetAsset();
	if (!beamAsset) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// ---- ビーム生成 ----
	auto beamObj = scene->Instatiate(beamAsset->guid);
	if (!beamObj) return;
	beamObj->SetSerializable(false);

	auto laser = beamObj->GetComponent<Laser>();
	if (!laser) return;

	auto beamTrans = beamObj->GetTransform();
	if (!beamTrans) return;
	beamTrans->SetPosition(origin);

	// ---- 着弾エフェクト生成 ----
	laser->SetPlayer(GetGameObject());
	laser->SetStackCount(stackCount);   // ★ 溜まった数 → 持続時間に反映
	laser->Fire(origin);
	m_laser = laser;
	PlaySE("ShotL");
}
void Player::UpdateSizePop()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;
	int b = 0;
	for (float s : m_playerSizeUp)
	{
		if (s < 0)
		{
			b++;
		}
		if (s < 0)
		{
			if (auto sound = m_sound.GetRefComponent())
			{

				if (sound)
				{

					if (!sound->IsPlaying("Damage"))
					{
						sound->Play("Damage");
					}

				}
			}
			if (!m_isFlashing)
			{

				m_isFlashing = true;
				m_flashTimer = m_flashDuration;
				NotifyBreakImpact();
				
				if (auto renderer = m_playerModel->GetComponent<KdModelRendererComponent>())
				{

					//renderer->InstantiateAllMaterials();   // ★ 先に複製
					auto& mats = renderer->GetMaterials();
					if (!mats.empty())
					{
						KdVector4 color = { 0.5f, 0.0f, 0.0f, 1.0f };

						for (auto mat : mats)
						{
							if (!mat) continue;
							//mat->SetOpaque(true);
							mat->SetValue(0, "g_EmissiveColor", color);
						}
					}

				}
			}
		}
		else
		{
			if (auto score = m_scoreObj ? m_scoreObj->GetComponent<Score>() : nullptr)
			{
				auto rand = KdRandom::GetInt(10, 1000);
				int scorenum = s * rand;
				score->SetScoreNum(scorenum);
			}
		}
		m_powerCurrentMax += s;
	}

	m_powerCurrentMax = std::clamp(
		m_powerCurrentMax,
		m_minScale,
		m_maxScale);

	KdVector3 pos = trans->GetPosition();

	// 基準高さ + サイズによる持ち上げ量
	pos.y = m_baseY + ((m_powerCurrentMax - 1.0f) * 1.5f);

	trans->SetPosition(pos);
	trans->SetScale(KdVector3{ m_powerCurrentMax });

	m_playerSizeUp.clear();
}
// ポーズ画面から再開した時に、カーソルを非表示にしてマウスを固定（相対モード）へ戻す。
// 表示/非表示とカウンタの補正は MouseController 側が毎フレーム行うので、ここでは固定を指示するだけ。
void Player::UpdateCursorLock()
{
	constexpr int kPauseFindInterval = 30; // ポーズ画面を探し直す間隔（フレーム）

	if (!m_pauseObj && (m_pauseFindFrame++ % kPauseFindInterval) == 0)
	{
		if (auto scene = KdFramework::GetInstance().GetScene())
		{
			auto pauseObj = scene->Find("Pouse");
			if (pauseObj) m_pauseObj = pauseObj;
		}
	}

	const bool isPaused = m_pauseObj && m_pauseObj->IsEnable();
	if (m_wasPaused && !isPaused)
	{
		// ShowCursor は呼ばない（Mouse::SetMode が内部で切り替える。ここで重ねるとカウンタがずれる）
		MouseController::LockCursor();
	}
	m_wasPaused = isPaused;
}

void Player::PlaySE(const std::string& name)
{
	if (auto soundComp = m_sound.GetRefComponent())
	{
		// すでに鳴っている間は重ねて鳴らさない
		if (!soundComp->IsPlaying(name))
		{
			soundComp->Play(name);
		}
	}
}

// コンボが増えたら ComboUp_1〜5（コンボ数が増えるほど高い音）、
// 一定以上のコンボが途切れたら ComboBreak を鳴らす
void Player::UpdateComboSound()
{
	constexpr int   kComboSoundStep = 30;      // この数ごとに音が1段階上がる
	constexpr int   kComboSoundLevels = 5;     // ComboUp_1 〜 ComboUp_5
	constexpr int   kComboBreakMin = 30;       // これ以上のコンボが途切れた時だけ鳴らす
	constexpr float kComboSoundInterval = 0.12f; // 連続加算でも音が団子にならないよう間引く

	const float dt = KdTime::GetInstance().GetDeltaTime();
	if (m_comboSoundCooldown > 0.0f) m_comboSoundCooldown -= dt;

	if (m_comboCount > m_lastComboCount)
	{
		if (m_comboSoundCooldown <= 0.0f)
		{
			const int level = std::clamp(m_comboCount / kComboSoundStep, 0, kComboSoundLevels - 1) + 1;
			PlaySE("ComboUp_" + std::to_string(level));
			m_comboSoundCooldown = kComboSoundInterval;
		}
	}
	else if (m_comboCount == 0 && m_lastComboCount >= kComboBreakMin)
	{
		PlaySE("ComboBreak");
	}
	m_lastComboCount = m_comboCount;
}

void Player::UpdateComboDecay()
{
	if (m_power <= 0.0f) return;

	float dt = KdTime::GetInstance().GetDeltaTime();
	m_power = std::max(0.0f, m_power - m_energyDecayRate * dt);

	if (m_power <= 0.0f)
	{
		m_comboCount = 0;
	}
}

void Player::UpdatePassiveEnergyRegen()
{
	if (m_powerCurrentMax < m_minScale + m_energyCostPerShot)
	{
		m_powerCurrentMax += m_passiveRegenAmount;
	}
}

//=========================================================
// 吸引ボクセル制御
//=========================================================
void Player::SetVoxelAttract(std::shared_ptr<KdVoxelAttractComponent> voxel)
{
	if (!voxel) return;
	m_voxelAttracts.push_back(voxel);
}

void Player::UpdateVoxelAttracts()
{
	m_voxelAttracts.erase(
		std::remove_if(m_voxelAttracts.begin(), m_voxelAttracts.end(),
			[](const std::shared_ptr<KdVoxelAttractComponent>& v)
			{
				if (!v || v->IsShotEnd() || v->IsDestroy()) return true;

				// 持ち主から吸引コンポーネントが外れた（プールへ返却済み）ものは捨てる
				auto go = v->GetGameObject();
				return !go || !go->IsEnable() || go->GetComponent<KdVoxelAttractComponent>() != v;
			}
		),
		m_voxelAttracts.end()
	);
}

//=========================================================
// 射撃（StarBeam）制御
//=========================================================
void Player::UpdateShot()
{
	float dt = KdTime::GetInstance().GetDeltaTime();

	if (m_shotCooldown > 0.0f)
	{
		m_shotCooldown -= dt;
		return;
	}
	m_isShooting = false;

	const auto& mouseTracker = KdInput::GetInstance().GetMouseTracker();

	// チュートリアル中は許可されるまで爆撃を撃てない
	if (mouseTracker.rightButton == DirectX::Mouse::ButtonStateTracker::PRESSED && IsAbilityAllowed(AbilityBomb))
	{
		int shotCount = static_cast<int>(std::floor(m_powerCurrentMax));

		if (m_powerCurrentMax >= GetMinEnergyToShoot() && shotCount >= 1)
		{
			// Playerの回転は使わず、最後に入力した方向 + 上向きで山なりに撃つ
			KdVector3 baseDir = m_facingDir + KdVector3{ 0.0f, 1.0f, 0.0f };
			if (baseDir.LengthSquared() < 0.0001f) baseDir = { 0.0f, 1.0f, 1.0f };
			baseDir.Normalize();

			float totalAngleRad = DirectX::XMConvertToRadians(m_fanSpreadAngleDeg);
			float startAngle = -totalAngleRad * 0.5f;
			float step = (shotCount > 1) ? (totalAngleRad / static_cast<float>(shotCount - 1)) : 0.0f;

			for (int i = 0; i < shotCount; i++)
			{
				float angle = startAngle + step * i;

				KdMatrix rotY = KdMatrix::CreateRotationY(angle);
				KdVector3 dir = KdVector3::TransformNormal(baseDir, rotY);
				dir.Normalize();
				float randpower = KdRandom::GetFloat(5.0f, 10.0f);
				ShootStarBeam(dir, randpower);
			}

			ConsumeEnergy(m_energyCostPerShot);

			m_shotCooldown = m_shotCooldownMax;
			m_isShooting = true;

			PlaySE("Shot");
		}
	}



	UpdateGauge();
}

void Player::ShootStarBeam(KdVector3 direction, float power)
{
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto starBeamAsset = m_starBeamPrefab.GetAsset();
	if (!starBeamAsset) return;

	auto obj = scene->Instatiate(starBeamAsset->guid);
	if (!obj) return;

	obj->SetSerializable(false);

	auto playerTrans = GetGameObject()->GetTransform();
	if (!playerTrans) return;

	KdVector3 playerPos = playerTrans->GetPosition();
	KdVector3 playerScale = playerTrans->GetScale();
	float     playerHalfHeight = playerScale.y * 0.5f;
	float     playerHalfWide = playerScale.z * 0.5f;

	KdVector3 spawnPos = playerPos;
	spawnPos.y += playerHalfHeight;
	//spawnPos.z += playerHalfWide;

	if (auto objTrans = obj->GetTransform())
	{
		objTrans->SetPosition(spawnPos);
		objTrans->SetScale({ 1.0f, 1.0f, 1.0f });
	}

	if (auto beamComp = obj->GetComponent<StarBeam>())
	{
		beamComp->SetDirection(direction);

		if (!obj->GetComponent<KdVoxelAttractComponent>())
		{
			obj->AddComponent<KdVoxelAttractComponent>();
		}
		if (auto attract = obj->GetComponent<KdVoxelAttractComponent>())
		{
			attract->SetTarget(GetGameObject());
			attract->StartShot(direction, true, power);
			auto voxelCol = obj->GetComponent<KdColliderComponent>();
			attract->SetColl(voxelCol);
		}
	}
}

void Player::UpdateCameraMood()
{
	if (!m_spCamera) return;

	auto camComp = m_spCamera->GetComponent<CameraZoon>();
	if (!camComp) return;

	camComp->SetMode(CameraZoon::CameraMode::Normal);
}

void Player::NotifyBreakImpact()
{
	if (!m_spCamera || m_spCamera->IsDestroy()) return;

	auto camera = m_spCamera->GetComponent<CameraZoon>();
	if (!camera) return;

	camera->StartDestroyShake(1.25f, 1.22f);
}
//=========================================================
// 当たり判定処理
//=========================================================
void Player::CollisionPhase()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	auto coll = m_capsuleCol.GetRefComponent();
	if (!coll) return;

	if (!coll->HitCheck(CollisionTags::BreakableObject | CollisionTags::Character)) return;


	KdVector3 playerPos = trans->GetPosition();
	KdVector3 totalPushBack = KdVector3::Zero;

	for (auto& res : coll->GetResults())
	{

		auto otherShape = res.other.lock();
		if (!otherShape) continue;

		auto otherObj = otherShape->m_gameObject.lock();
		if (!otherObj) continue;
		if (otherObj->GetComponent<Fighteraircraft>())
		{
			otherObj->Destroy();
			if (!m_notHit)
			{
				m_playerSizeUp.push_back(-0.5f);
				if (auto score = m_scoreObj ? m_scoreObj->GetComponent<Score>() : nullptr)
				{
					auto rand = KdRandom::GetInt(100, 10000);
					score->SetScoreNum((-0.25f * rand));
				}
			}

			continue;
		}
		if (auto breakable = otherObj->GetComponent<KdBreakableComponent>())
		{
			if (!breakable->IsPositionVisible(playerPos - res.pushVector))
			{
				continue;
			}
		}

		totalPushBack += res.pushVector;
	}

	if (totalPushBack.x != 0.0f) m_velocity.x *= -1.0f;
	if (totalPushBack.y != 0.0f) m_velocity.y *= -1.0f;
	if (totalPushBack.z != 0.0f) m_velocity.z *= -1.0f;

	trans->SetPosition(trans->GetPosition() + totalPushBack);
}

void Player::GroundCollisionPhase()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	auto coll = m_capsuleCol.GetRefComponent();
	if (!coll) return;

	if (!coll->HitCheck(CollisionTags::StageObject)) return;

	auto pushBack = coll->GetPushBack();

	if (pushBack.y > 0.0f)
	{
		m_velocity.y = 0.0f;
		m_isGrounded = true;
	}

	KdVector3 pos = trans->GetPosition();
	pos += pushBack;
	trans->SetPosition(pos);
}

void Player::BreakCollisionPhase()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	auto coll = m_capsuleCol.GetRefComponent();
	if (!coll) return;

	if (!coll->HitCheck(CollisionTags::BreakableObject)) return;

	KdVector3 playerPos = trans->GetPosition();
	KdVector3 totalPushBack = KdVector3::Zero;

	for (auto& res : coll->GetResults())
	{
		auto otherShape = res.other.lock();
		if (!otherShape) continue;

		auto otherObj = otherShape->m_gameObject.lock();
		if (!otherObj) continue;

		if (auto breakable = otherObj->GetComponent<KdBreakableComponent>())
		{
			if (!breakable->IsPositionVisible(playerPos - res.pushVector))
			{
				continue;
			}
		}

		totalPushBack += res.pushVector;
	}

	if (totalPushBack.x != 0.0f) m_velocity.x *= -1.0f;
	if (totalPushBack.y != 0.0f) m_velocity.y *= -1.0f;
	if (totalPushBack.z != 0.0f) m_velocity.z *= -1.0f;

	trans->SetPosition(trans->GetPosition() + totalPushBack);
}

void Player::ClampInsideMap()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	// Map が未取得なら探す（生成前は見つからないので何もしない）
	if (!m_mapModel)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		if (scene) m_mapModel = scene->Find("Map");
	}
	if (!m_mapModel) return;

	// 破棄予約された Map は使わない（次回また探し直す）
	if (m_mapModel->IsDestroy())
	{
		m_mapModel = nullptr;
		return;
	}

	KdVector3 pos = trans->GetPosition();

	auto mapT = m_mapModel->GetTransform();
	auto mapSystem = m_mapModel->GetComponent<MapSystem>();
	if (!mapT || !mapSystem) return;

	DirectX::BoundingBox mapBox = mapSystem->GetMapBounds();

	mapBox.Center.x += mapT->GetPosition().x;
	mapBox.Center.y += mapT->GetPosition().y;
	mapBox.Center.z += mapT->GetPosition().z;

	DirectX::BoundingBox playerBox = m_playerBounds;
	playerBox.Center = pos;

	float minX = mapBox.Center.x - mapBox.Extents.x - playerBox.Extents.x;
	float maxX = mapBox.Center.x + mapBox.Extents.x + playerBox.Extents.x;
	pos.x = std::clamp(pos.x, minX, maxX);

	float minZ = mapBox.Center.z - mapBox.Extents.z - playerBox.Extents.z;
	float maxZ = mapBox.Center.z + mapBox.Extents.z + playerBox.Extents.z;
	pos.z = std::clamp(pos.z, minZ, maxZ);

	trans->SetPosition(pos);
}

//=========================================================
// ユーティリティ
//=========================================================
bool Player::ShouldIgnoreNode(const std::string& name)
{
	static const std::vector<std::string> kIgnorePatterns = { "Base", "Terrain", "Ground" };
	for (auto& pattern : kIgnorePatterns)
	{
		if (name.find(pattern) != std::string::npos) return true;
	}
	return false;
}

int Player::FindNearestFace(const KdModelData::MeshData& md, const KdVector3& localHit) const
{
	float bestDist = FLT_MAX;
	int   bestFace = -1;
	for (size_t i = 0; i < md.FaceDatas.size(); i++)
	{
		const auto& f = md.FaceDatas[i];
		KdVector3 center = (
			md.Vertex.PosList[f.Idx[0]] +
			md.Vertex.PosList[f.Idx[1]] +
			md.Vertex.PosList[f.Idx[2]]
			) * (1.0f / 3.0f);

		float d = (center - localHit).LengthSquared();
		if (d < bestDist)
		{
			bestDist = d;
			bestFace = static_cast<int>(i);
		}
	}
	return bestFace;
}

void Player::BuildPlayerBounds()
{
	if (!m_playerModel) return;

	auto modelComp = m_playerModel->GetComponent<KdModelRendererComponent>();
	if (!modelComp) return;

	auto model = modelComp->GetSourceModel();
	if (!model) return;

	bool first = true;

	for (uint32_t meshIdx : model->GetMeshIndices())
	{
		const auto& node = model->GetAllNodes()[meshIdx];
		if (!node.Mesh) continue;

		DirectX::BoundingBox box = node.Mesh->GetBoundingBox();

		if (first)
		{
			m_playerBounds = box;
			first = false;
		}
		else
		{
			m_playerBounds.Center.x = (m_playerBounds.Center.x + box.Center.x) * 0.5f;
			m_playerBounds.Center.y = (m_playerBounds.Center.y + box.Center.y) * 0.5f;
			m_playerBounds.Center.z = (m_playerBounds.Center.z + box.Center.z) * 0.5f;

			m_playerBounds.Extents.x = std::max(m_playerBounds.Extents.x, box.Extents.x);
			m_playerBounds.Extents.y = std::max(m_playerBounds.Extents.y, box.Extents.y);
			m_playerBounds.Extents.z = std::max(m_playerBounds.Extents.z, box.Extents.z);
		}
	}
}

//=========================================================
// 自爆・全破壊
//=========================================================
//void Player::StartSelfDestruct()
//{
//	if (m_isSelfDestructing) return;
//
//	auto anim = m_animationComponent.GetRefComponent();
//	if (!anim) return;
//
//	m_isSelfDestructing = true;
//	m_breakAllStarted = false;
//	m_selfDestructElapsed = 0.0f;
//	anim->Stop();
//	SetAllowedAbilities(AbilityNone);
//	// 自爆アニメーション終了時にリザルトへ移行する通知を行う（遷移は Time 側）
//	anim->Play("UFOBom", false);
//	
//}
//
//// 自爆アニメが一定割合を超えたら、全破壊を一度だけ開始する
//void Player::UpdateSelfDestruct()
//{
//	if (!m_isSelfDestructing || m_breakAllStarted) return;
//
//	auto anim = m_animationComponent.GetRefComponent();
//	if (!anim) return;
//
//	if (anim->GetProgressRatio("UFOBom") > m_breakAllStartRatio)
//	{
//		m_breakAllStarted = true;
//		StartBreakAllWave();
//	}
//}
//
//void Player::StartBreakAllWave()
//{
//	auto scene = KdFramework::GetInstance().GetScene();
//	if (!scene) return;
//
//	const KdVector3 origin = GetGameObject()->GetTransform()->GetPosition();
//
//	// 残り(1 - 開始割合)のアニメ時間で壊し終える。少し余裕を持たせて95%にする
//	// 実再生時間 = m_selfDestructAnimSeconds（長さ ÷ 速度。例: 200 ÷ 100 = 2.0）
//	const float seconds = std::max(m_selfDestructAnimSeconds * (1.0f - m_breakAllStartRatio) * 0.45f, 0.5f);
//
//	for (auto& obj : scene->GetCollectedObjects())
//	{
//		if (!obj) continue;
//		if (auto breakable = obj->GetComponent<KdBreakableComponent>())
//		{
//			breakable->StartBreakAllOverTime(origin, seconds);
//		}
//	}
//}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Player::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::DragFloat(u8"移動速度", &m_speed, 0.1f);
	ImGui::DragFloat(u8"上下速度", &m_ySpeed, 0.1f);
	ImGui::DragFloat(u8"段差高さ", &m_maxStepHeight, 0.01f);
	ImGui::DragFloat(u8"発射間隔(秒)", &m_shotCooldownMax, 0.1f, 0.0f, 10.0f);
	ImGui::DragFloat(u8"最大ゲージ量", &m_powerMax, 1.0f, 1.0f, 100.0f);
	ImGui::DragFloat(u8"発射消費量(固定)", &m_energyCostPerShot, 0.1f, 0.1f, 10.0f);
	ImGui::DragFloat(u8"自然減衰速度", &m_energyDecayRate, 0.05f, 0.0f, 5.0f);
	ImGui::DragFloat(u8"固定回復量(HeavyUpdate毎)", &m_passiveRegenAmount, 0.01f, 0.0f, 1.0f);
	ImGui::DragFloat(u8"最小サイズ(統合下限)", &m_minScale, 0.1f, 0.1f, 10.0f);
	ImGui::DragFloat(u8"最大サイズ(統合上限)", &m_maxScale, 0.5f, 1.0f, 50.0f);
	ImGui::DragFloat(u8"扇状展開角度(度)", &m_fanSpreadAngleDeg, 1.0f, 0.0f, 180.0f);
	ImGui::Separator();
	ImGui::DragFloat(u8"ゲージ増幅係数", &m_gaugeAmplifyFactor, 0.01f, 0.0f, 2.0f);
	ImGui::DragFloat(u8"スコア基礎係数", &m_scoreBaseFactor, 1.0f, 1.0f, 1000.0f);
	ImGui::Separator();
	ImGui::DragFloat(u8"自爆アニメ長(秒)", &m_selfDestructAnimSeconds, 0.1f, 0.1f, 20.0f);
	ImGui::DragFloat(u8"全破壊開始割合", &m_breakAllStartRatio, 0.01f, 0.0f, 1.0f);
	ImGui::Text(u8"自爆中: %s / 全破壊開始: %s", m_isSelfDestructing ? "yes" : "no", m_breakAllStarted ? "yes" : "no");
	ImGui::Separator();
	ImGui::Text(u8"統合リソース(m_powerCurrentMax): %.2f", m_powerCurrentMax);
	ImGui::Text(u8"発射可能本数: %d", static_cast<int>(std::floor(m_powerCurrentMax / 1.5f)));
	ImGui::Text(u8"引き寄せ数: %d", GetVoxelAttractsSize());
	ImGui::Text(u8"コンボ数:   %d", m_comboCount);
	ImGui::Separator();
	m_ringPrefab.Editor_ImGui(u8"リングPrefab");
	m_starBeamPrefab.Editor_ImGui(u8"StarBeam Prefab");
	m_capsuleCol.Editor_ImGui(u8"カプセルコライダー");
	m_animationComponent.Editor_ImGui(u8"アニメーション");
	m_sound.Editor_ImGui(u8"サウンド");
	m_laserBeamPrefab.Editor_ImGui(u8"レーザー");
}

void Player::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	KdJsonUtility::GetValue(jsonData, "Speed", &m_speed);
	KdJsonUtility::GetValue(jsonData, "Yspeed", &m_ySpeed);
	KdJsonUtility::GetValue(jsonData, "MaxStepHeight", &m_maxStepHeight);
	KdJsonUtility::GetValue(jsonData, "RingSpawnInterval", &m_ringSpawnInterval);
	KdJsonUtility::GetValue(jsonData, "ShotCooldownMax", &m_shotCooldownMax);
	KdJsonUtility::GetValue(jsonData, "WheelPowerMax", &m_powerMax);
	KdJsonUtility::GetValue(jsonData, "EnergyCostPerShot", &m_energyCostPerShot);
	KdJsonUtility::GetValue(jsonData, "EnergyDecayRate", &m_energyDecayRate);
	KdJsonUtility::GetValue(jsonData, "PassiveRegenAmount", &m_passiveRegenAmount);
	KdJsonUtility::GetValue(jsonData, "MinScale", &m_minScale);
	KdJsonUtility::GetValue(jsonData, "MaxScale", &m_maxScale);
	KdJsonUtility::GetValue(jsonData, "FanSpreadAngleDeg", &m_fanSpreadAngleDeg);
	KdJsonUtility::GetValue(jsonData, "GaugeAmplifyFactor", &m_gaugeAmplifyFactor);
	KdJsonUtility::GetValue(jsonData, "ScoreBaseFactor", &m_scoreBaseFactor);
	KdJsonUtility::GetValue(jsonData, "SelfDestructAnimSeconds", &m_selfDestructAnimSeconds);
	KdJsonUtility::GetValue(jsonData, "BreakAllStartRatio", &m_breakAllStartRatio);

	m_ringPrefab.Deserialize("RingPrefab", jsonData);
	m_starBeamPrefab.Deserialize("StarBeamPrefab", jsonData);
	m_capsuleCol.Deserialize("CapsulCol", jsonData);
	m_animationComponent.Deserialize("AnimationComponent", jsonData);
	m_sound.Deserialize("Sound", jsonData);
	m_laserBeamPrefab.Deserialize("m_laserBeamPrefab", jsonData);
}

void Player::PostDeserialize()
{
	m_ringPrefab.Link();
	m_starBeamPrefab.Link();
	m_capsuleCol.Link();
	m_animationComponent.Link();
	m_sound.Link();
	m_laserBeamPrefab.Link();
}

void Player::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["Speed"] = m_speed;
	outJson["Yspeed"] = m_ySpeed;
	outJson["MaxStepHeight"] = m_maxStepHeight;
	outJson["RingSpawnInterval"] = m_ringSpawnInterval;
	outJson["ShotCooldownMax"] = m_shotCooldownMax;
	outJson["WheelPowerMax"] = m_powerMax;
	outJson["EnergyCostPerShot"] = m_energyCostPerShot;
	outJson["EnergyDecayRate"] = m_energyDecayRate;
	outJson["PassiveRegenAmount"] = m_passiveRegenAmount;
	outJson["MinScale"] = m_minScale;
	outJson["MaxScale"] = m_maxScale;
	outJson["FanSpreadAngleDeg"] = m_fanSpreadAngleDeg;
	outJson["GaugeAmplifyFactor"] = m_gaugeAmplifyFactor;
	outJson["ScoreBaseFactor"] = m_scoreBaseFactor;
	outJson["SelfDestructAnimSeconds"] = m_selfDestructAnimSeconds;
	outJson["BreakAllStartRatio"] = m_breakAllStartRatio;

	m_ringPrefab.Serialize("RingPrefab", outJson);
	m_starBeamPrefab.Serialize("StarBeamPrefab", outJson);
	m_capsuleCol.Serialize("CapsulCol", outJson);
	m_animationComponent.Serialize("AnimationComponent", outJson);
	m_sound.Serialize("Sound", outJson);
	m_laserBeamPrefab.Serialize("m_laserBeamPrefab", outJson);
}