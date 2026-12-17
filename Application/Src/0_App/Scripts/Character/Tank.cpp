#include "KdFramework.h"
#include "Tank.h"
#include "Misairu.h"
#include "0_App/Scripts/System/MapSystem.h"
#include "0_App/Scripts/UI/Score.h"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <climits>
#include <type_traits>

SetClassAssembly(Tank, "Component/Script/Character");

namespace
{
	constexpr float kMaxDt = 0.1f;               // フレーム落ち時の暴走防止

}

// フレーム落ち時の暴走防止付きの dt（各関数がこれを内部で取得する）
static float FrameDt()
{
	return std::min(KdTime::GetInstance().GetDeltaTime(), kMaxDt);
}

namespace
{
	constexpr float kLoseRangeScale = 1.2f;      // 一度捕捉したら、索敵距離の1.2倍まで追い続ける（境界のちらつき防止）
	constexpr float kFireRangeHysteresis = 1.1f; // 攻撃⇔追跡の境界ちらつき防止
	constexpr float kModelFrontSign = -1.0f;
	constexpr float kNodeUpdateThresholdDeg = 10.0f;
	constexpr float kRetreatSpeedScale = 3.0f;   // 仰角不足時の後退速度倍率
	const int GridW = 20;
	const int GridH = 20;

	float WrapAngle(float a)
	{
		while (a > KdPI)  a -= 2.0f * KdPI;
		while (a < -KdPI) a += 2.0f * KdPI;
		return a;
	}

	// 2つの回転の角度差(ラジアン)
	float AngleBetween(const Math::Quaternion& a, const Math::Quaternion& b)
	{
		return 2.0f * std::acos(std::clamp(std::abs(a.Dot(b)), 0.0f, 1.0f));
	}

	// from から to へ、最大 maxRad だけ回す（回転速度の上限つき）
	Math::Quaternion RotateTowards(const Math::Quaternion& from, const Math::Quaternion& to, float maxRad)
	{
		const float angle = AngleBetween(from, to);
		if (angle <= maxRad || angle < 1e-5f) return to;
		return Math::Quaternion::Slerp(from, to, maxRad / angle);
	}

	// +Y軸まわりの向き（正＝右旋回）
	float YawOf(const Math::Vector3& fwd)
	{
		return std::atan2(fwd.x, fwd.z);
	}
}

void Tank::Awake()
{
	KdComponent::Awake();
}

void Tank::Start()
{
	KdComponent::Start();

	m_roadGrid.resize(
		GridH,
		std::vector<RoadNode>(GridW)
	);
	// プレイヤー探索
	m_findPlayerTimer = 0.0f;
	RefreshPlayer();

	// パスが未設定なら簡易デフォルトを作る（現在位置を起点に数点）
	if (m_roadGrid.empty())
	{
		if (auto trans = GetGameObject()->GetTransform())
		{
			auto p = trans->GetPosition();

			m_roadGrid[0][0] = { p, true };
			m_roadGrid[0][1] = { p + Math::Vector3(40, 0, 0), true };
			m_roadGrid[0][2] = { p + Math::Vector3(40, 0, 40), true };
		}
	}

	// 名前設定（デバッグ用）
	GetGameObject()->SetName("TankEnemy");
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto soundObj = scene->Find("SoundManeger");
	if (soundObj)
	{
		m_pSoundObj = soundObj;
	}
	PlaySE("MoveT", true);
	RefreshPlayer();
	RefreshScore();
	RefreshModelNodes();
}

//=========================================================
// サウンド
//=========================================================
void Tank::PlaySE(const std::string& name, bool loop)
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

void Tank::StopSE(const std::string& name)
{
	if (!m_pSoundObj) return;

	if (auto sndComp = m_pSoundObj->GetComponent<KdSoundComponent>())
	{
		sndComp->Stop(name);
	}
}

bool Tank::IsPlayingSE(const std::string& name)
{
	if (!m_pSoundObj) return false;

	auto sndComp = m_pSoundObj->GetComponent<KdSoundComponent>();
	return sndComp && sndComp->IsPlaying(name);
}

void Tank::Update()
{
	KdComponent::Update();
	if (m_isDead) return;

	float dt = KdTime::GetInstance().GetDeltaTime();
	if (dt <= 0.0f) return;
	dt = std::min(dt, kMaxDt);

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	// フラッシュ更新
	if (m_isFlashing)
	{
		m_flashTimer -= dt;
		if (m_flashTimer <= 0.0f)
		{
			RestoreOriginalMaterialColors();
		}
	}

	m_fireTimer += dt;

	// 履帯距離の計算用に、このフレーム開始時の位置と向きを記録
	const Math::Vector3 startPos = trans->GetPosition();
	Math::Vector3 startForward = trans->GetForward() * kModelFrontSign;   // 車体の前方（モデルの向き）
	startForward.y = 0;

	if (startForward.LengthSquared() > 1e-6f)
	{
		startForward.Normalize();
	}

	const float startYaw = YawOf(startForward);
	UpdateState();
	UpdateRoad();
	// 状態に応じた行動（移動）
	SnapToRoad();
	switch (m_state)
	{
	case State::Patrol:
		MoveAlongPath();
		break;

	case State::Chase:
		// 道路の上を、プレイヤーに近いノードへ向かう
		if (m_playerObj)
		{
			const Math::Vector3 playerPos = m_playerObj->GetTransform()->GetPosition();
			if (m_pathIsRoad) DriveAlongRoad(playerPos, 1.0f);
			else              DriveToward(playerPos, 1.0f);
		}
		break;

	case State::Attack:
	{
		if (!m_playerObj)
		{
			break;
		}

		const auto playerPos = m_playerObj->GetTransform()->GetPosition();

		// 砲の最大仰角でも届かない距離か
		const float requiredDist = ComputeRequiredDistance();

		Math::Vector3 diff = playerPos - trans->GetPosition();
		diff.y = 0.0f;
		const float currentDist = diff.Length();

		// 後退開始は requiredDist、解除は requiredDist+余裕（境界のちらつき防止）
		const float threshold = m_isRetreating ? requiredDist + kAttackDistanceMargin : requiredDist;
		m_isRetreating = (currentDist < threshold);

		if (m_isRetreating)
		{
			// 3倍速で、道路上を撃てる位置まで下がる
			RetreatAlongRoad(playerPos, requiredDist + kAttackDistanceMargin);
			break;
		}

		if (currentDist > m_attackStopDistance)
		{
			DriveToward(playerPos, 0.4f);
		}

		break;
	}
	case State::Lost:
	{
		// 最終目撃地点に近いノードまで移動して待機（一定時間後にパトロールへ復帰）
		if (m_pathIsRoad)
		{
			DriveAlongRoad(m_lastKnownPlayerPos, 1.0f);
			break;
		}
		Math::Vector3 toLast = m_lastKnownPlayerPos - trans->GetPosition();
		toLast.y = 0.0f;
		if (toLast.LengthSquared() > m_nodeReachRadius * m_nodeReachRadius)
		{
			DriveToward(m_lastKnownPlayerPos, 1.0f);
		}
		break;
	}
	}

	// Attack 以外では後退フラグを解除
	if (m_state != State::Attack) m_isRetreating = false;

	// 砲塔・砲の更新 → 狙いが合っていれば発砲（後退中は仰角不足なので撃たない）
	UpdateTurretAndGun();
	if (m_state == State::Attack && !m_isRetreating &&
		m_fireTimer >= m_fireInterval &&
		m_aimErrorRad <= m_fireAimToleranceDeg * KdDeg2Rad)
	{
		Fire();
		m_fireTimer = 0.0f;
	}

	AccumulateTrackDistance(startPos, startYaw);
	const float moved =
		(trans->GetPosition()
			- startPos)
		.Length();
	// 移動音（ループ）。一定以上動いていれば鳴らし、止まったら止める
	if (moved > m_moveSeThreshold)
	{
		if (!IsPlayingSE("MoveT"))
		{
			PlaySE("MoveT", true);
		}
	}
	else
	{
		StopSE("MoveT");
	}
}

void Tank::LateUpdate()
{
	KdComponent::LateUpdate();
}

// プレイヤーが未取得なら一定間隔で再探索（毎フレームの文字列検索を避ける）
void Tank::RefreshPlayer()
{
	const float dt = FrameDt();

	if (m_playerObj) return;

	m_findPlayerTimer -= dt;
	if (m_findPlayerTimer > 0.0f) return;
	m_findPlayerTimer = 0.5f;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;
	auto playerObj = scene->Find("Player");
	if (playerObj) m_playerObj = playerObj;
}

// スコアが未取得なら一定間隔で再探索（毎フレームの文字列検索を避ける）
void Tank::RefreshScore()
{
	const float dt = FrameDt();

	if (m_scoreObj) return;

	m_findScoreTimer -= dt;
	if (m_findScoreTimer > 0.0f) return;
	m_findScoreTimer = 0.5f;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;
	auto scoreObj = scene->Find("Num");
	if (scoreObj) m_scoreObj = scoreObj;
}

void Tank::UpdateState()
{
	const float dt = FrameDt();

	const bool inCombat = (m_state == State::Chase || m_state == State::Attack);

	bool detected = false;
	float dist = 0.0f;
	if (m_playerObj)
	{
		// Y座標を無視して水平距離で判定する
		Math::Vector3 myPos = GetGameObject()->GetTransform()->GetPosition();
		Math::Vector3 playerPos = m_playerObj->GetTransform()->GetPosition();

		myPos.y = 0.0f;
		playerPos.y = 0.0f;

		dist = (playerPos - myPos).Length();
		m_debugDistToPlayer = dist;

		// 捕捉済みなら少し広めの距離まで追い続ける
		const float range = inCombat ? m_detectRange * kLoseRangeScale : m_detectRange;
		detected = (dist <= range);
		if (detected) m_lastKnownPlayerPos = m_playerObj->GetTransform()->GetPosition(); // 最終目撃地点はフル座標を保持
	}

	if (detected)
	{
		const float attackRange = (m_state == State::Attack) ? m_fireRange * kFireRangeHysteresis : m_fireRange;
		m_state = (dist <= attackRange) ? State::Attack : State::Chase;
		m_lostTimer = 0.0f;
		return;
	}

	if (inCombat)
	{
		// 見失った：最終目撃地点を捜索する
		m_state = State::Lost;
		m_lostTimer = 0.0f;
		return;
	}

	if (m_state == State::Lost)
	{
		m_lostTimer += dt;
		if (m_lostTimer >= m_lostDuration)
		{
			// 諦めてパトロールへ。一番近いノードから再開する
			m_state = State::Patrol;
			FindNearestGridCell();
			m_prevPointX = -1;
			m_prevPointY = -1;
		}
	}
}

// 目標へ向かって車体を旋回させ、車体の向きに沿って前進する
// - 旋回速度に上限があり、向きがズレている間は減速（その場旋回に近づく）
// - 進行方向は常に車体の前方なので、横滑りしない
void Tank::DriveToward(
	const Math::Vector3& target,
	float speedScale)
{
	const float dt = FrameDt();

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	const Math::Vector3 myPos = trans->GetPosition();

	Math::Vector3 desiredDir = target - myPos;
	desiredDir.y = 0.0f;
	if (desiredDir.LengthSquared() < 1e-6f) return;
	desiredDir.Normalize();

	// 戦闘機と同じ CalcFlightRotation で旋回する
	// +Z 軸（GetForward）を向ける先を kModelFrontSign で切り替え、モデルの前方が目標を向くようにする
	const Math::Quaternion newRot = KdMath::CalcFlightRotation(
		trans->GetForward(),
		desiredDir * kModelFrontSign,
		m_bodyTurnSpeedDeg * dt,
		0.0f);
	trans->SetRotation(newRot);

	// 進行方向は、旋回後のモデルの前方（戦闘機が GetForward() で進むのと同じ考え方）
	Math::Vector3 front = trans->GetForward() * kModelFrontSign;
	front.y = 0.0f;

	if (front.LengthSquared() < 1e-6f)
	{
		return;
	}

	front.Normalize();

	const float dot = std::clamp(front.Dot(desiredDir), -1.0f, 1.0f);
	const float angleDeg = DirectX::XMConvertToDegrees(acosf(dot));

	if (angleDeg > 5.0f)
	{
		// 向きが合うまでその場旋回
		return;
	}

	trans->SetPosition(myPos + front * (m_moveSpeed * speedScale * dt));
}

void Tank::MoveAlongPath()
{
	if (!m_roadReady || !m_pathIsRoad || m_roadGrid.empty()) return;

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	const auto& node = m_roadGrid[m_pointY][m_pointX];

	Math::Vector3 toTarget = node.pos - trans->GetPosition();
	toTarget.y = 0.0f;

	if (toTarget.LengthSquared() < m_nodeReachRadius * m_nodeReachRadius)
	{
		const auto neighbors = GetNeighborCells(m_pointX, m_pointY);

		// 来た道には引き返さない（行き止まりのときだけ戻る）
		std::vector<std::pair<int, int>> candidates;
		for (const auto& n : neighbors)
		{
			if (!(n.first == m_prevPointX && n.second == m_prevPointY)) candidates.push_back(n);
		}
		if (candidates.empty()) candidates = neighbors;

		if (!candidates.empty())
		{
			const int idx = KdRandom::GetInt(0, static_cast<int>(candidates.size()) - 1);
			m_prevPointX = m_pointX;
			m_prevPointY = m_pointY;
			m_pointX = candidates[idx].first;
			m_pointY = candidates[idx].second;
		}
	}

	DriveToward(m_roadGrid[m_pointY][m_pointX].pos, 1.0f);
}

std::vector<std::pair<int, int>> Tank::GetNeighborCells(int x, int y) const
{
	std::vector<std::pair<int, int>> result;

	const int rows = static_cast<int>(m_roadGrid.size());
	const int cols = (rows > 0) ? static_cast<int>(m_roadGrid[0].size()) : 0;

	const int dx[4] = { 1, -1, 0, 0 };
	const int dy[4] = { 0, 0, 1, -1 };

	for (int i = 0; i < 4; i++)
	{
		const int nx = x + dx[i];
		const int ny = y + dy[i];

		if (nx < 0 || ny < 0 || nx >= cols || ny >= rows) continue;
		if (!m_roadGrid[ny][nx].road) continue;

		result.emplace_back(nx, ny);
	}

	return result;
}

void Tank::FindNearestGridCell()
{
	if (m_roadGrid.empty()) return;

	const Math::Vector3 pos = GetGameObject()->GetTransform()->GetPosition();

	const int rows = static_cast<int>(m_roadGrid.size());
	const int cols = static_cast<int>(m_roadGrid[0].size());

	float bestDist = FLT_MAX;
	for (int y = 0; y < rows; y++)
	{
		for (int x = 0; x < cols; x++)
		{
			if (!m_roadGrid[y][x].road) continue;

			Math::Vector3 diff = m_roadGrid[y][x].pos - pos;
			diff.y = 0.0f;
			const float dist = diff.LengthSquared();
			if (dist < bestDist)
			{
				bestDist = dist;
				m_pointX = x;
				m_pointY = y;
			}
		}
	}
}

// 砲塔(水平)と砲(仰角)を更新する
// - 戦闘中だけ目標を狙う。それ以外は砲塔を車体正面・砲を水平に戻す
// - 回転速度に上限があり、仰角は GunMinPitch〜GunMaxPitch(0〜60度) にクランプ
// 前提: SetRotation はワールド回転（元コードの砲塔回転と同じ扱い）
void Tank::UpdateTurretAndGun()
{
	const float dt = FrameDt();

	auto bodyTrans = GetGameObject()->GetTransform();
	if (!bodyTrans) return;
	const Math::Quaternion bodyRot = bodyTrans->GetRotation();

	// 狙う対象
	bool hasTarget = false;
	Math::Vector3 targetPos = Math::Vector3::Zero;
	if ((m_state == State::Chase || m_state == State::Attack) && m_playerObj)
	{
		targetPos = m_playerObj->GetTransform()->GetPosition();
		hasTarget = true;
	}
	else if (m_state == State::Lost)
	{
		targetPos = m_lastKnownPlayerPos;
		hasTarget = true;
	}

	// 砲塔の回転中心（ノードの位置。砲塔が回っても動かない）
	const Math::Vector3 turretPos = m_nodesReady ? ModelToWorld(m_turretNodePos) : bodyTrans->GetPosition();

	// ---- 砲塔：水平回転（ワールドの向き）----
	if (!m_virtualTurretInit)
	{
		m_virtualTurretRot = bodyRot;
		m_virtualTurretInit = true;
	}

	Math::Quaternion desired = bodyRot;
	if (hasTarget)
	{
		Math::Vector3 toTarget = targetPos - turretPos;
		toTarget.y = 0.0f; // 水平回転のみ
		if (toTarget.LengthSquared() > 1e-6f)
		{
			toTarget.Normalize();
			desired = KdMath::LookRotationFromDir(toTarget * kModelFrontSign);
		}
	}

	const Math::Quaternion turretRot = RotateTowards(
		m_virtualTurretRot, desired, m_turretTurnSpeedDeg * dt);
	m_virtualTurretRot = turretRot;
	m_aimErrorRad = hasTarget ? AngleBetween(turretRot, desired) : KdPI;

	// ---- 砲：仰角 ----
	// 砲耳の位置は、砲塔の回転にあわせて、砲塔の中心のまわりを回る
	Math::Vector3 gunPos = turretPos;
	if (m_nodesReady)
	{
		gunPos = turretPos + Math::Vector3::Transform(
			(m_pivotNodePos - m_turretNodePos) * OwnerScale(), turretRot);
	}

	float targetPitch = 0.0f;
	if (hasTarget)
	{
		const Math::Vector3 d = targetPos - gunPos;
		const float horizontal = std::sqrt(d.x * d.x + d.z * d.z);
		targetPitch = std::atan2(d.y, std::max(horizontal, 1e-3f));
	}
	// 仰角の上限・下限はラジアンに直してからクランプする（targetPitch はラジアン）
	targetPitch = std::clamp(
		targetPitch,
		DirectX::XMConvertToRadians(m_gunMinPitchDeg),
		DirectX::XMConvertToRadians(m_gunMaxPitchDeg));

	const float step = m_gunTurnSpeedDeg * dt;
	m_currentPitchRad += std::clamp(targetPitch - m_currentPitchRad, -step, step);

	const Math::Quaternion pitchQ = Math::Quaternion::CreateFromAxisAngle(
		Math::Vector3::Right, m_gunPitchSign * m_currentPitchRad);

	m_aimRot = pitchQ * turretRot;

	// ---- モデルのノードに反映 ----
	// ノードの回転は「親からの相対」。ワールドの向きから、戦車の向きを引く
	//   ワールド = 相対 * 戦車の向き   →   相対 = ワールド * (戦車の向きの逆)
	// さらに、ノードが元から持っている回転（初期の回転）に、上乗せする
	if (!m_nodesReady) return;
	if (m_turretNodeIndex < 0 && m_gunPivotNodeIndex < 0) return;

	auto renderer = GetGameObject()->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;

	Math::Quaternion invBody;
	bodyRot.Inverse(invBody);
	const Math::Quaternion turretDelta = turretRot * invBody;   // 戦車の向きから見た、砲塔の回転

	auto anim = std::make_shared<std::vector<KdTransform>>(renderer->GetAllNodeTransforms());
	const int count = static_cast<int>(anim->size());
	if (m_turretNodeIndex >= 0 && m_turretNodeIndex < count)
	{
		renderer->SetNodeRotation(m_turretNodeIndex, m_turretRestRot * turretDelta);
	}
	if (m_gunPivotNodeIndex >= 0 && m_gunPivotNodeIndex < count)
	{
		renderer->SetNodeRotation(m_gunPivotNodeIndex, m_gunRestRot * pitchQ);
	}
}

// 砲弾は砲身の先端（MuzzleTip ノード）から、砲身の向き（m_aimRot）で発射する
void Tank::Fire()
{
	auto prefabAsset = m_shellPrefab.GetAsset();
	if (!prefabAsset) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto obj = scene->Instatiate(prefabAsset->guid);
	if (!obj) return;
	obj->SetSerializable(false);
	const Math::Vector3 aimDir =
		Math::Vector3::Transform(Math::Vector3::Forward, m_aimRot);

	Math::Vector3 spawnPos;

	if (m_nodesReady)
	{
		spawnPos = ComputeMuzzleWorld();   // 今の砲身の先
	}
	else
	{
		spawnPos =
			GetGameObject()->GetTransform()->GetPosition()
			+ aimDir * m_muzzleFallbackOffset;
	}

	if (auto trans = obj->GetTransform())
	{
		trans->SetPosition(spawnPos);
		trans->SetRotation(m_aimRot);
	}

	if (m_playerObj)
	{
		if (auto mis = obj->GetComponent<Misairu>())
		{
			mis->Setup(
				m_playerObj,
				Misairu::HomingMode::InitialOnce);
			PlaySE("ShotT");
		}
	}
}

// 左右の履帯が進んだ距離を積算する（右旋回: 左が進み右が戻る）
void Tank::AccumulateTrackDistance(const Math::Vector3& prevPos, float prevYaw)
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;
	Math::Vector3 fwd = trans->GetForward() * kModelFrontSign;   // 車体の前方
	fwd.y = 0;

	if (fwd.LengthSquared() > 1e-6f)
	{
		fwd.Normalize();
	}

	const float moved = (trans->GetPosition() - prevPos).Dot(fwd);
	const float yaw = YawOf(fwd);
	const float dYaw = WrapAngle(yaw - prevYaw);

	m_trackDistL += moved + dYaw * m_trackHalfWidth;
	m_trackDistR += moved - dYaw * m_trackHalfWidth;
}

void Tank::SpawnVoxelExplosion(int count, float radius, float explodePower)
{
	if (count <= 0) return;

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

	for (int i = 0; i < count; ++i)
	{
		// ランダムな位置オフセット
		const Math::Vector3 offset(
			KdRandom::GetFloat(-radius, radius),
			KdRandom::GetFloat(0.0f, radius * 0.8f),
			KdRandom::GetFloat(-radius, radius)
		);
		const Math::Vector3 spawnPos = basePos + offset;

		const float size = KdRandom::GetFloat(1.0f, 3.0f);
		auto randindex = KdRandom::GetInt(0, 49);
		// InstantiateVoxelPiece を使ってプールから取得・配置
		auto piece = voxelizer->InstantiateVoxelPiece(spawnPos, size, randindex);
		if (!piece) continue;
		if (m_scoreObj)
		{
			if (auto scoreComp = m_scoreObj->GetComponent<Score>())
			{
				scoreComp->SetScoreNum(KdRandom::GetInt(10000, 1000000));
			}
		}
		// 破片に爆発コンポーネントを付与して速度を与える（KdExplodePieceComponent を利用）
		if (auto explode = piece->AddComponent<KdExplodePieceComponent>())
		{
			explode->m_velocity = RandomUnitVector() * explodePower;
		}
	}
}

// 上向き寄りのランダムな単位ベクトル
Math::Vector3 Tank::RandomUnitVector() const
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

void Tank::StartFlash()
{
	// 既にフラッシュ中ならタイマーだけリセット
	

	if (auto renderer = GetGameObject()->GetComponent<KdModelRendererComponent>())
	{
		// マテリアル複製は初回だけ（被弾のたびに複製しない）
		if (!m_materialsInstantiated)
		{
			renderer->InstantiateAllMaterials(); // 既存エンジンでの複製APIを想定
			m_materialsInstantiated = true;
		}
		auto& mats = renderer->GetMaterials();
		m_originalColors.clear();
		m_originalColors.reserve(mats.size());

		for (auto& mat : mats)
		{
			if (!mat)
			{
				m_originalColors.push_back({ 1,1,1,1 });
				continue;
			}
			// パスと定数バッファから現在の g_BaseColor を取得できれば保存
			if (mat->GetPass(0) && mat->GetPass(0)->m_cBuffer)
			{
				KdVector4 col;
				mat->GetPass(0)->m_cBuffer->GetValue("g_BaseColor", col);
				m_originalColors.push_back(col);
			}
			else
			{
				m_originalColors.push_back({ 1,1,1,1 });
			}
		}

		// 全マテリアルをフラッシュ色に変更
		for (auto& mat : mats)
		{
			if (!mat) continue;
			mat->SetValue(0, "g_BaseColor", m_flashColor);
		}
	}

	m_isFlashing = true;
	m_flashTimer = m_flashDuration;
}

void Tank::RestoreOriginalMaterialColors()
{
	if (auto renderer = GetGameObject()->GetComponent<KdModelRendererComponent>())
	{
		auto& mats = renderer->GetMaterials();
		for (size_t i = 0; i < mats.size() && i < m_originalColors.size(); ++i)
		{
			auto& mat = mats[i];
			if (!mat) continue;
			mat->SetValue(0, "g_BaseColor", m_originalColors[i]);
		}
	}
	m_originalColors.clear();
	m_isFlashing = false;
}

// MapSystem を探し、マップの準備ができたら 経路ノード(TankPoint) と 路面の高さ を取り込む
// マップ側の読み込みが終わるまで 1.5 秒おきに再試行する
void Tank::UpdateRoad()
{
	const float dt = FrameDt();

	if (m_roadReady) return;

	m_roadFindTimer -= dt;
	if (m_roadFindTimer > 0.0f) return;
	m_roadFindTimer = 1.5f;
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	if (!m_mapSystem)
	{
		for (auto* obj : scene->GetCollectedObjects())
		{
			if (!obj) continue;
			if (auto ms = obj->GetComponent<MapSystem>())
			{
				m_mapSystem = ms.get();
				break;
			}
		}
		if (!m_mapSystem) return;
	}
	if (!m_mapSystem->HasRoad()) return; // マップ側の準備待ち

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	// 経路：マップ上の TankPoint ノードを名前順に並べた周回ルート
	if (m_usePathFromMap)
	{
		const auto points = m_mapSystem->FindPointsByNamePatternSorted(m_pathPointPattern);
		if (points.size() < 2) return; // 点が見つからない間は、準備完了にせず、次の機会にまた試す

		// 座標が近いものどうしをまとめて、列(x)・行(z)の代表値を作る
		// 名前・並び順・格子の大きさ（11×11 など）に依存しない
		auto makeAxis = [](std::vector<float> values)
			{
				std::sort(values.begin(), values.end());
				float maxGap = 0.0f;
				for (size_t i = 1; i < values.size(); ++i)
				{
					maxGap = std::max(maxGap, values[i] - values[i - 1]);
				}
				const float tol = std::max(0.5f, maxGap * 0.25f);

				std::vector<float> centers;
				for (float v : values)
				{
					if (centers.empty() || v - centers.back() > tol) centers.push_back(v);
				}
				return centers;
			};
		auto nearestIndex = [](const std::vector<float>& centers, float v)
			{
				int best = 0;
				float bestD = FLT_MAX;
				for (int i = 0; i < static_cast<int>(centers.size()); ++i)
				{
					const float d = std::abs(centers[i] - v);
					if (d < bestD)
					{
						bestD = d;
						best = i;
					}
				}
				return best;
			};

		std::vector<float> xs, zs;
		for (const auto& p : points)
		{
			xs.push_back(p.x);
			zs.push_back(p.z);
		}
		const std::vector<float> colX = makeAxis(xs);
		const std::vector<float> rowZ = makeAxis(zs);

		m_roadGrid.assign(rowZ.size(), std::vector<RoadNode>(colX.size()));
		for (const auto& p : points)
		{
			const int cx = nearestIndex(colX, p.x);
			const int cy = nearestIndex(rowZ, p.z);
			m_roadGrid[cy][cx].pos = { p.x, p.y, p.z };
			m_roadGrid[cy][cx].road = true;
		}

		// 一番近い交差点から始め、道路の上に置く
		FindNearestGridCell();
		m_prevPointX = -1;
		m_prevPointY = -1;
		trans->SetPosition(m_roadGrid[m_pointY][m_pointX].pos);
		m_pathIsRoad = true;
	}

	m_roadReady = true;
	SnapToRoad();
}

// 高さを GroundRoad の路面に合わせる
void Tank::SnapToRoad()
{
	if (!m_roadReady || !m_mapSystem) return;
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	Math::Vector3 pos = trans->GetPosition();
	pos.y = m_mapSystem->GetRoadHeight() + m_roadHeightOffset;
	trans->SetPosition(pos);
}

// 道路（格子）の上を、goalPos に一番近い交差点まで、最短の道順で進む
// - 交差点に着くたびに、ゴールまでの歩数が一番少ない隣へ進む（同じなら直進を優先）
// - ゴールの交差点に着いたら停止する（そこから射撃する）
void Tank::DriveAlongRoad(const Math::Vector3& goalPos, float speedScale)
{
	if (m_roadGrid.empty())
	{
		DriveToward(goalPos, speedScale);
		return;
	}
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	const int rows = static_cast<int>(m_roadGrid.size());
	const int cols = static_cast<int>(m_roadGrid[0].size());

	// ゴール：goalPos に一番近い道路のセル
	int gx = -1, gy = -1;
	float bestDist = FLT_MAX;
	for (int y = 0; y < rows; y++)
	{
		for (int x = 0; x < cols; x++)
		{
			if (!m_roadGrid[y][x].road) continue;
			Math::Vector3 d = m_roadGrid[y][x].pos - goalPos;
			d.y = 0.0f;
			const float sq = d.LengthSquared();
			if (sq < bestDist)
			{
				bestDist = sq;
				gx = x;
				gy = y;
			}
		}
	}
	if (gx < 0) return;

	// 今の目標のセルに着いたら、次のセルを選ぶ
	Math::Vector3 toNode = m_roadGrid[m_pointY][m_pointX].pos - trans->GetPosition();
	toNode.y = 0.0f;
	if (toNode.LengthSquared() < m_nodeReachRadius * m_nodeReachRadius)
	{
		if (m_pointX == gx && m_pointY == gy) return; // ゴールに到着：停止

		// ゴールからの歩数を、幅優先探索で全セルについて求める
		auto idx = [cols](int x, int y) { return y * cols + x; };
		std::vector<int> dist(rows * cols, -1);
		std::vector<int> queue;
		queue.reserve(rows * cols);
		dist[idx(gx, gy)] = 0;
		queue.push_back(idx(gx, gy));
		for (size_t head = 0; head < queue.size(); ++head)
		{
			const int cur = queue[head];
			for (const auto& n : GetNeighborCells(cur% cols, cur / cols))
			{
				const int ni = idx(n.first, n.second);
				if (dist[ni] < 0)
				{
					dist[ni] = dist[cur] + 1;
					queue.push_back(ni);
				}
			}
		}

		// 今の進行方向（1つ前のセル → 今のセル）
		Math::Vector3 heading = Math::Vector3::Zero;
		if (m_prevPointX >= 0 && m_prevPointY >= 0)
		{
			heading = m_roadGrid[m_pointY][m_pointX].pos - m_roadGrid[m_prevPointY][m_prevPointX].pos;
			heading.y = 0.0f;
			if (heading.LengthSquared() > 1e-6f) heading.Normalize();
		}

		int bx = m_pointX, by = m_pointY;
		int bestSteps = INT_MAX;
		float bestDot = -2.0f;
		for (const auto& n : GetNeighborCells(m_pointX, m_pointY))
		{
			const int steps = dist[idx(n.first, n.second)];
			if (steps < 0) continue;

			Math::Vector3 dir = m_roadGrid[n.second][n.first].pos - m_roadGrid[m_pointY][m_pointX].pos;
			dir.y = 0.0f;
			if (dir.LengthSquared() > 1e-6f) dir.Normalize();
			const float dot = dir.Dot(heading);

			if (steps < bestSteps || (steps == bestSteps && dot > bestDot))
			{
				bestSteps = steps;
				bestDot = dot;
				bx = n.first;
				by = n.second;
			}
		}

		m_prevPointX = m_pointX;
		m_prevPointY = m_pointY;
		m_pointX = bx;
		m_pointY = by;
	}

	DriveToward(m_roadGrid[m_pointY][m_pointX].pos, speedScale);
}

// 戦車自身のモデルから、名前が完全に一致するノードの位置（モデル座標）を返す
// （マップの FindPointsByNamePattern と同じ方法）
bool Tank::GetModelNodePos(const std::string& nodeName, Math::Vector3& outModelPos) const
{
	auto owner = GetGameObject();
	if (!owner) return false;

	auto renderer = owner->GetComponent<KdModelRendererComponent>();
	if (!renderer) return false;

	auto model = renderer->GetSourceModel();
	if (!model) return false;

	for (auto& node : model->GetAllNodes())
	{
		if (node.NodeName != nodeName) continue;

		const auto p = KdVector3::Transform(KdVector3::Zero, node.Transform.GetWorldMatrix());
		outModelPos = Math::Vector3(p.x, p.y, p.z);
		if (node.NodeName == "Turret") const_cast<Tank*>(this)->m_turretNodeIndex = node.NodeIndex;
		if (node.NodeName == "GunPivot") const_cast<Tank*>(this)->m_gunPivotNodeIndex = node.NodeIndex;

		return true;
	}
	return false;
}

// 砲塔・砲耳・砲口のノードが取れるまで、0.5秒おきに試す
void Tank::RefreshModelNodes()
{
	const float dt = FrameDt();

	if (m_nodesReady) return;

	m_nodesTimer -= dt;
	if (m_nodesTimer > 0.0f) return;
	m_nodesTimer = 0.5f;

	Math::Vector3 turret, pivot, muzzle;
	if (!GetModelNodePos("Turret", turret)) return;
	if (!GetModelNodePos("GunPivot", pivot)) return;
	if (!GetModelNodePos("MuzzleTip", muzzle)) return;

	// ノードの初期の回転を記録する（まだ回し始める前に1回だけ）
	auto renderer = GetGameObject()->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;
	const auto& rest = renderer->GetAllNodeTransforms();
	const int count = static_cast<int>(rest.size());
	if (m_turretNodeIndex < 0 || m_turretNodeIndex >= count) return;
	if (m_gunPivotNodeIndex < 0 || m_gunPivotNodeIndex >= count) return;
	m_turretRestRot = rest[m_turretNodeIndex].GetRotation();
	m_gunRestRot = rest[m_gunPivotNodeIndex].GetRotation();

	m_turretNodePos = turret;
	m_pivotNodePos = pivot;
	m_muzzleNodePos = muzzle;
	m_barrelLength = (muzzle - pivot).Length();
	m_nodesReady = true;
}

// モデル座標の点を、戦車の今のワールド座標にする（戦車が動いても回っても使える）
Math::Vector3 Tank::ModelToWorld(const Math::Vector3& modelPos) const
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return modelPos;
	return Math::Vector3::Transform(modelPos, trans->GetWorldMatrix());
}

// 戦車の拡大率（均等な拡大を前提にする）
float Tank::OwnerScale() const
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return 1.0f;
	return trans->GetScale().x;
}

// 砲口の今のワールド位置：砲塔の中心 → 砲耳 → 砲口 の順に、今の向きでたどる
Math::Vector3 Tank::ComputeMuzzleWorld() const
{
	const float s = OwnerScale();
	const Math::Vector3 turretPos = ModelToWorld(m_turretNodePos);

	// 砲耳は、砲塔の回転にあわせて、砲塔の中心のまわりを回る
	const Math::Vector3 pivotPos = turretPos +
		Math::Vector3::Transform((m_pivotNodePos - m_turretNodePos) * s, m_virtualTurretRot);

	// 砲口は、砲身の向き（仰角込み）にあわせて、砲耳のまわりを回る
	return pivotPos +
		Math::Vector3::Transform((m_muzzleNodePos - m_pivotNodePos) * s, m_aimRot);
}

bool Tank::CanAimTarget() const
{
	if (!m_playerObj) return false;

	const Math::Vector3 muzzle = ComputeMuzzleWorld();
	const Math::Vector3 target = m_playerObj->GetTransform()->GetPosition();
	const Math::Vector3 d = target - muzzle;

	const float horizontal = std::sqrt(d.x * d.x + d.z * d.z);
	const float pitch = DirectX::XMConvertToDegrees(
		std::atan2(d.y, std::max(horizontal, 0.001f)));

	return pitch >= m_gunMinPitchDeg && pitch <= m_gunMaxPitchDeg;
}

// 砲の最大仰角でプレイヤーを狙える最短の水平距離
// （プレイヤーが砲口より高いほど、遠くまで離れないと撃てない）
float Tank::ComputeRequiredDistance() const
{
	if (!m_playerObj) return 0.0f;
	if (!m_nodesReady) return 0.0f; // 砲口位置が未確定の間は判定しない

	const Math::Vector3 muzzle = ComputeMuzzleWorld();
	const Math::Vector3 target = m_playerObj->GetTransform()->GetPosition();

	const float height = target.y - muzzle.y;

	// 目標が砲口より低い（俯角が必要）場合は、下限仰角(0度)で撃てるので近距離でも問題ない
	if (height <= 0.0f) return 0.0f;

	const float maxPitchRad = DirectX::XMConvertToRadians(m_gunMaxPitchDeg);
	const float t = std::tan(maxPitchRad);
	if (t < 1e-4f) return 0.0f;

	return height / t;
}

// 道路（格子）上のセルのうち、threatPos から safeDist 以上離れた「自分に一番近い」セルを
// ゴールにして、DriveAlongRoad で3倍速で向かう。
// 該当セルが無ければ、脅威から最も遠いセルへ向かう。
// 道路外へは一切出ない（道路が無ければ動かない）。
void Tank::RetreatAlongRoad(const Math::Vector3& threatPos, float safeDist)
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	if (!m_pathIsRoad || m_roadGrid.empty())
	{
		return; // 道路が無いなら下がらない（道路外へ出さない）
	}

	const Math::Vector3 myPos = trans->GetPosition();

	bool found = false;
	Math::Vector3 bestPos = myPos;
	float bestMoveSq = FLT_MAX;

	Math::Vector3 farthestPos = myPos;
	float farthestDist = -1.0f;

	for (const auto& row : m_roadGrid)
	{
		for (const auto& cell : row)
		{
			if (!cell.road) continue;

			Math::Vector3 fromThreat = cell.pos - threatPos;
			fromThreat.y = 0.0f;
			const float d = fromThreat.Length();

			if (d > farthestDist)
			{
				farthestDist = d;
				farthestPos = cell.pos;
			}

			if (d >= safeDist)
			{
				Math::Vector3 fromMe = cell.pos - myPos;
				fromMe.y = 0.0f;
				const float moveSq = fromMe.LengthSquared();
				if (moveSq < bestMoveSq)
				{
					bestMoveSq = moveSq;
					bestPos = cell.pos;
					found = true;
				}
			}
		}
	}

	DriveAlongRoad(found ? bestPos : farthestPos, kRetreatSpeedScale);
}

void Tank::TakeDamage(int dmg)
{
	// 死亡後の追加ヒット（同フレームの複数着弾など）で爆発・破棄が二重に走らないようにする
	if (m_isDead || dmg <= 0) return;
	if (m_isFlashing)
	{
		//m_flashTimer = m_flashDuration;
		return;
	}
	m_hp -= dmg;

	if (m_hp <= 0)
	{
		m_isDead = true;

		// 死亡時：大量のボクセルを放出してから破壊
		SpawnVoxelExplosion(m_voxelDropCount, m_voxelDropRadius, m_voxelExplodePower);
		StopSE("MoveT");
		if (!IsPlayingSE("DestroyT"))
		{
			PlaySE("DestroyT");
		}
		// 破壊演出・ドロップ等はここで追加可能
		GetGameObject()->Destroy();
		return;
	}

	// 被弾フラッシュ
	StartFlash();
}

void Tank::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	static const char* kStateNames[] = { "Patrol", "Chase", "Attack", "Lost" };
	ImGui::Text("State: %s", kStateNames[static_cast<int>(m_state)]);
	ImGui::Text("Retreating: %s", m_isRetreating ? "TRUE" : "FALSE");

	ImGui::DragFloat("MoveSpeed", &m_moveSpeed, 0.1f, 0.0f, 200.0f);
	ImGui::DragFloat(u8"車体旋回速度(度/秒)", &m_bodyTurnSpeedDeg, 1.0f, 1.0f, 720.0f);
	ImGui::DragFloat("NodeReachRadius", &m_nodeReachRadius, 0.1f, 0.1f, 100.0f);
	ImGui::DragInt("HP", &m_hp, 1.0f, 0, 10000);

	ImGui::Separator();
	ImGui::Text(u8"索敵・攻撃");
	ImGui::DragFloat("DetectRange", &m_detectRange, 10.0f, 0.0f, 10000.0f);
	ImGui::DragFloat("FireRange", &m_fireRange, 10.0f, 0.0f, 2000.0f);
	ImGui::DragFloat(u8"攻撃時の停止距離", &m_attackStopDistance, 10.0f, 0.0f, 2000.0f);
	ImGui::DragFloat("FireInterval", &m_fireInterval, 0.1f, 0.1f, 60.0f);
	ImGui::DragFloat(u8"発砲許容角(度)", &m_fireAimToleranceDeg, 0.5f, 0.5f, 90.0f);
	ImGui::DragFloat(u8"見失い捜索時間", &m_lostDuration, 0.1f, 0.0f, 60.0f);
	m_shellPrefab.Editor_ImGui("Shell Prefab");

	ImGui::Separator();
	ImGui::Text(u8"砲塔・砲");

	ImGui::Separator();
	ImGui::Text(u8"死亡時ボクセル放出");
	ImGui::DragInt(u8"放出数", &m_voxelDropCount, 1.0f, 0, 2000);
	ImGui::DragFloat(u8"放出半径", &m_voxelDropRadius, 0.1f, 0.0f, 100.0f);
	ImGui::DragFloat(u8"爆発力", &m_voxelExplodePower, 0.1f, 0.0f, 200.0f);

	ImGui::Separator();
	ImGui::Text(u8"被弾フラッシュ");
	ImGui::DragFloat(u8"フラッシュ時間", &m_flashDuration, 0.01f, 0.01f, 5.0f);
	ImGui::ColorEdit4(u8"フラッシュ色", &m_flashColor.x);

	ImGui::Separator();
	ImGui::Text(u8"履帯");
	ImGui::DragFloat(u8"履帯中心までの距離", &m_trackHalfWidth, 0.01f, 0.1f, 20.0f);
	ImGui::Text("Track Dist L/R: %.2f / %.2f", m_trackDistL, m_trackDistR);

	ImGui::Text(u8"巡回ポイント");
	ImGui::Text("Point : %d %d", m_pointX, m_pointY);
	ImGui::Text("Prev  : %d %d", m_prevPointX, m_prevPointY);
	ImGui::Text("RoadReady : %s", m_roadReady ? "TRUE" : "FALSE");
	ImGui::Text("PathRoad : %s", m_pathIsRoad ? "TRUE" : "FALSE");

	// グリッドが空・範囲外のときの落ちを防ぐ
	if (m_pointY >= 0 && m_pointY < static_cast<int>(m_roadGrid.size()) &&
		m_pointX >= 0 && m_pointX < static_cast<int>(m_roadGrid[m_pointY].size()))
	{
		ImGui::Text(
			"Pos   : %.2f %.2f %.2f",
			m_roadGrid[m_pointY][m_pointX].pos.x,
			m_roadGrid[m_pointY][m_pointX].pos.y,
			m_roadGrid[m_pointY][m_pointX].pos.z);
	}
	ImGui::Separator();

	ImGui::Text("NodesReady : %s", m_nodesReady ? "TRUE" : "FALSE");
	ImGui::Text("TurretIdx : %d", m_turretNodeIndex);
	ImGui::Text("GunIdx : %d", m_gunPivotNodeIndex);
}

void Tank::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	// キーがあるものだけ読む（旧データとの互換性を保つ）
	auto read = [&](const char* key, auto& dst)
		{
			if (!jsonData.contains(key)) return;
			dst = jsonData[key].get<std::remove_reference_t<decltype(dst)>>();
		};

	read("MoveSpeed", m_moveSpeed);
	read("DetectRange", m_detectRange);
	read("FireRange", m_fireRange);
	read("FireInterval", m_fireInterval);
	read("HP", m_hp);
	read("NodeReachRadius", m_nodeReachRadius);

	// 車体・砲塔・砲
	read("BodyTurnSpeedDeg", m_bodyTurnSpeedDeg);

	// 攻撃
	read("AttackStopDistance", m_attackStopDistance);
	read("FireAimToleranceDeg", m_fireAimToleranceDeg);
	read("LostDuration", m_lostDuration);

	// Voxel drop params
	read("VoxelDropCount", m_voxelDropCount);
	read("VoxelDropRadius", m_voxelDropRadius);
	read("VoxelExplodePower", m_voxelExplodePower);

	// Flash params
	read("FlashDuration", m_flashDuration);
	if (jsonData.contains("FlashColor"))
	{
		const auto& c = jsonData["FlashColor"];
		if (c.is_array() && c.size() >= 4)
		{
			m_flashColor = { c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c[3].get<float>() };
		}
	}

	// 履帯
	read("TrackHalfWidth", m_trackHalfWidth);

	m_shellPrefab.Deserialize("ShellPrefab", jsonData);
}

void Tank::PostDeserialize()
{
	m_shellPrefab.Link();
}

void Tank::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	outJson["MoveSpeed"] = m_moveSpeed;
	outJson["DetectRange"] = m_detectRange;
	outJson["FireRange"] = m_fireRange;
	outJson["FireInterval"] = m_fireInterval;
	outJson["HP"] = m_hp;
	outJson["NodeReachRadius"] = m_nodeReachRadius;

	// 車体・砲塔・砲
	outJson["BodyTurnSpeedDeg"] = m_bodyTurnSpeedDeg;

	// 攻撃
	outJson["AttackStopDistance"] = m_attackStopDistance;
	outJson["FireAimToleranceDeg"] = m_fireAimToleranceDeg;
	outJson["LostDuration"] = m_lostDuration;

	// Voxel drop params
	outJson["VoxelDropCount"] = m_voxelDropCount;
	outJson["VoxelDropRadius"] = m_voxelDropRadius;
	outJson["VoxelExplodePower"] = m_voxelExplodePower;

	// Flash params
	outJson["FlashDuration"] = m_flashDuration;
	outJson["FlashColor"] = { m_flashColor.x, m_flashColor.y, m_flashColor.z, m_flashColor.w };

	// 履帯
	outJson["TrackHalfWidth"] = m_trackHalfWidth;

	m_shellPrefab.Serialize("ShellPrefab", outJson);
}