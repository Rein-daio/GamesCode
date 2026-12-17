#include "KdFramework.h"
#include "Misairu.h"
#include "../Effect/Bom.h"
#include "Player.h"
#include "../UI/Score.h"
#include "../System/VoxelManager.h"
SetClassAssembly(Misairu, "Component/Script/Character");

Math::Vector3 RandomUnitVector() 
{
	Math::Vector3 v(
		KdRandom::GetFloat(-1.0f, 1.0f),
		KdRandom::GetFloat(0.1f, 1.0f),
		KdRandom::GetFloat(-1.0f, 1.0f)
	);
	if (v.LengthSquared() < 1e-6f) return Math::Vector3(0.0f, 1.0f, 0.0f);
	v.Normalize();
	return v;
}


//=========================================================
// ライフサイクルイベント
//=========================================================
void Misairu::Awake()
{
	KdComponent::Awake();
}

void Misairu::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto soundObj = scene->Find("SoundManager");
	if (soundObj) m_pSoundObj = soundObj;

	// 外部で明示的に初期 forward を与えた場合は上書きしない
	if (!m_useInitialForward)
	{
		InitForwardFromTransform();
	}

	// 実行時の能動状態を要求モードで初期化（InitialOnce は Setup 側で既に初期向き適用している場合がある）
	m_activeHomingState = m_homingMode;
	auto scoreObj = scene->Find("Num");
	if (scoreObj) m_scoreObj = scoreObj;
}

void Misairu::Setup(KdGameObject* pTarget)
{
	// 既存互換：継続ホーミング
	Setup(pTarget, HomingMode::Continuous);
}

void Misairu::Setup(KdGameObject* pTarget, HomingMode mode)
{
	m_target = pTarget;
	m_homingMode = mode;

	if (m_homingMode == HomingMode::InitialOnce && m_target)
	{
		// 初回のみ向く => この時点で一度だけ向かせる（Setup 呼び出しは生成直後に行われる想定）
		if (auto trans = GetGameObject()->GetTransform())
		{
			Math::Vector3 desiredDir = m_target->GetTransform()->GetPosition() - trans->GetPosition();
			if (desiredDir.LengthSquared() > 1e-6f)
			{
				desiredDir.Normalize();
				m_forward = desiredDir;
				m_useInitialForward = true;
			}
		}
		// 初回向き適用後は実行時挙動は直進にする
		m_activeHomingState = HomingMode::None;
	}
	else
	{
		// Continuous / None はそのまま実行時に反映
		m_activeHomingState = m_homingMode;
		InitForwardFromTransform();
	}
}

void Misairu::SetupStraight(const Math::Vector3& forward, float speed, float lifeTime)
{
	// 直進モード：ターゲットは不要、forward を固定して飛ぶ
	m_target = nullptr;
	m_homingMode = HomingMode::None;
	m_activeHomingState = HomingMode::None;
	m_speed = speed;
	m_lifeTime = lifeTime;

	m_forward = forward;
	if (m_forward.LengthSquared() < 1e-6f)
	{
		m_forward = Math::Vector3(0.0f, 0.0f, 1.0f);
	}
	m_forward.Normalize();

	// 外部が初期 forward を設定済みであることを示す
	m_useInitialForward = true;
}

// Transform から前方向を初期化
void Misairu::InitForwardFromTransform()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	m_forward = trans->GetForward();
	if (m_forward.LengthSquared() < 1e-6f)
	{
		m_forward = Math::Vector3(0.0f, 0.0f, 1.0f);
	}
	m_forward.Normalize();
}

void Misairu::UpdateSuck()
{
	if (!m_target) return;

	auto player = m_target->GetComponent<Player>();
	if (!player) return;

	if (!player->GetKeyPressed()) return;

	// -------------------------
	// 座標取得
	// -------------------------
	auto playerTrans = m_target->GetTransform();
	auto myTrans = GetGameObject()->GetTransform();
	auto playerBounds = m_target->GetComponent<Player>()->GetPlayerBox();
	

	
	if (!playerTrans || !myTrans) return;

	const Math::Vector3 playerPos = playerTrans->GetPosition();
	const Math::Vector3 myPos = myTrans->GetPosition();
	// Playerより下にいるか
	if (myPos.y >= playerPos.y) return;

	// -------------------------
	// 吸い込み範囲判定
	// -------------------------
	float playerScale = playerTrans->GetScale().x;

	// m_playerBounds に元サイズが入っている想定
	float suckRange = (((playerBounds.Extents.x+ playerBounds.Extents.z)/2)*0.5f) * playerScale;

	float dist =
		Math::Vector2(
			myPos.x - playerPos.x,
			myPos.z - playerPos.z
		).Length();

	if (dist > suckRange) return;

	// -------------------------
	// スコア
	// -------------------------
	/*if (auto score = m_scoreObj->GetComponent<Score>())
	{
		score->SetScoreNum(10000);
	}*/

	// -------------------------
	// ボクセル化
	// -------------------------
	SpawnVoxelExplosion();

	// 元オブジェクト削除
	GetGameObject()->Destroy();
}


void Misairu::SpawnVoxelExplosion()
{
	if (m_voxelDropCount <= 0) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// シーン内から KdVoxelizerComponent を探す
	KdVoxelizerComponent* voxelizer = nullptr;
	for (auto* obj : scene->GetCollectedObjects())
	{
		if (!obj) continue;
		if (auto vz = obj->GetComponent<KdVoxelizerComponent>())
		{
			voxelizer = vz.get();
			break;
		}
	}
	if (!voxelizer) return;

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	const Math::Vector3 basePos = trans->GetPosition();

	for (int i = 0; i < m_voxelDropCount; ++i)
	{
		//// ランダムな位置オフセット
		const Math::Vector3 offset(
			KdRandom::GetFloat(-m_voxelDropRadius, m_voxelDropRadius),
			KdRandom::GetFloat(0.0f, m_voxelDropRadius * 0.8f),
			KdRandom::GetFloat(-m_voxelDropRadius, m_voxelDropRadius)
		);
		const Math::Vector3 spawnPos = basePos+offset;

		const float size = KdRandom::GetFloat(1.0f, 3.0f);
		auto randindex = KdRandom::GetInt(0, 49);
		// InstantiateVoxelPiece を使ってプールから取得・配置
		auto piece = voxelizer->InstantiateVoxelPiece(spawnPos, size, randindex);
		if (!piece) continue;
		if (auto scoreComp = m_scoreObj->GetComponent<Score>())
		{
			scoreComp->SetScoreNum(KdRandom::GetInt(1000, 100000));
		}
		// 破片に爆発コンポーネントを付与して速度を与える（KdExplodePieceComponent を利用）
		if (auto explode = piece->AddComponent<KdExplodePieceComponent>())
		{
			explode->m_velocity = RandomUnitVector() * m_voxelExplodePower;
		}
	}
	auto player = m_target->GetComponent<Player>();
	if (player)
	{
		player->SetSizeUp(1.0f);
	}
}

void Misairu::Update()
{
	KdComponent::Update();

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	const float dt = KdTime::GetInstance().GetDeltaTime();

	// -------------------------
	// 寿命タイマー
	// -------------------------
	if (!KdEditorData::GetInstance().m_editorMode)
	{
		m_lifeTime -= dt;
	}

	if (m_lifeTime <= 0.0f)
	{
		Explode();
		return;
	}

	// -------------------------
	// ホーミング処理
	// -------------------------
	m_homingTimer += dt;

	if (m_activeHomingState == HomingMode::Continuous &&
		m_homingTimer >= 0.25f)
	{
		m_homingTimer = 0.0f;

		if (m_target)
		{
			Math::Vector3 desiredDir =
				m_target->GetTransform()->GetPosition() -
				trans->GetPosition();

			if (desiredDir.LengthSquared() > 1e-6f)
			{
				desiredDir.Normalize();

				m_forward =
					Math::Vector3::Lerp(
						m_forward,
						desiredDir,
						m_turnRatio);

				m_forward.Normalize();
			}
		}
	}

	// -------------------------
	// 前進移動
	// -------------------------
	Math::Vector3 newPos =
		trans->GetPosition() +
		m_forward * (m_speed * dt);

	trans->SetPosition(newPos);

	// -------------------------
	// 回転
	// -------------------------
	trans->SetRotation(
		KdMath::LookRotationFromDir(m_forward));

	// -------------------------
	// ターゲット判定
	// -------------------------
	if (m_target)
	{
		auto playerTrans = m_target->GetTransform();
		auto player = m_target->GetComponent<Player>();

		if (!playerTrans || !player) return;

		auto playerBounds = player->GetPlayerBox();

		const Math::Vector3 playerPos =
			playerTrans->GetPosition();

		const float playerScale =
			playerTrans->GetScale().y;

		// モデル半分の高さ × スケール
		const float hitOffsetY =
			playerBounds.Extents.y * playerScale;

		// 爆破判定位置
		Math::Vector3 targetPos = playerPos;
		targetPos.y += hitOffsetY*1.25f;

		// 吸い込み範囲
		float suckRange =
			((playerBounds.Extents.x +
				playerBounds.Extents.z) * 0.75f) *
			0.75f *
			playerScale;

		UpdateSuck();

		constexpr float hitDistSq = 7.5f * 7.5f;

		m_debugDist =
			(targetPos - newPos).Length();

		if ((targetPos - newPos).LengthSquared() < hitDistSq)
		{
			Explode();
			return;
		}
	}
}
void Misairu::HeavyUpdate()
{
	KdComponent::HeavyUpdate();
}

void Misairu::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 爆発処理
//=========================================================
void Misairu::Explode()
{
	auto prefabAsset = m_bomPrefab.GetAsset();
	if (prefabAsset)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		if (scene)
		{
			auto obj = scene->Instatiate(prefabAsset->guid);
			if (obj)
			{
				obj->SetSerializable(false);

				if (auto trans = GetGameObject()->GetTransform())
				{
					if (auto bomTrans = obj->GetTransform())
					{
						bomTrans->SetPosition(trans->GetPosition());
					}
				}
			}
		}
	}

	PlaySE("Bom");

	GetGameObject()->Destroy();
}

//=========================================================
// サウンド
//=========================================================
void Misairu::PlaySE(const std::string& name, bool loop)
{
	if (!m_pSoundObj) return;

	if (auto sndComp = m_pSoundObj->GetComponent<KdSoundComponent>())
	{
		// すでに鳴っている間は重ねて鳴らさない
		if (!sndComp->IsPlaying(name))
		{
			sndComp->Play(name, loop);
		}
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Misairu::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Text("Distance to Target: %.2f", m_debugDist);

	// HomingMode 表示/選択
	const char* items[] = { "None", "InitialOnce", "Continuous" };
	int mode = static_cast<int>(m_homingMode);
	if (ImGui::Combo("Homing Mode", &mode, items, IM_ARRAYSIZE(items)))
	{
		m_homingMode = static_cast<HomingMode>(mode);
		// 実行時状態は要求モードを反映（エディタで切り替えた場合の即時反映）
		m_activeHomingState = m_homingMode;
	}

	ImGui::DragFloat("Speed", &m_speed, 0.1f, 0.0f, 1000.0f);
	ImGui::DragFloat("LifeTime", &m_lifeTime, 0.1f, 0.0f, 60.0f);

	m_bomPrefab.Editor_ImGui("Bom Prefab");
}

void Misairu::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	if (jsonData.contains("BomPrefab")) m_bomPrefab.Deserialize("BomPrefab", jsonData);
	if (jsonData.contains("Speed")) m_speed = jsonData["Speed"];
	if (jsonData.contains("LifeTime")) m_lifeTime = jsonData["LifeTime"];
	if (jsonData.contains("HomingMode")) m_homingMode = static_cast<HomingMode>(jsonData["HomingMode"].get<int>());
	// m_activeHomingState は実行時初期化（Start）で設定する
}

void Misairu::PostDeserialize()
{
	m_bomPrefab.Link();
}

void Misairu::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	m_bomPrefab.Serialize("BomPrefab", outJson);
	outJson["Speed"] = m_speed;
	outJson["LifeTime"] = m_lifeTime;
	outJson["HomingMode"] = static_cast<int>(m_homingMode);
}