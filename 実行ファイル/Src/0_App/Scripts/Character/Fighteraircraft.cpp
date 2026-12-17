#include "KdFramework.h"
#include "Fighteraircraft.h"
#include "Misairu.h"
#include "Player.h"
#include "0_App/Scripts/UI/Score.h"
SetClassAssembly(Fighteraircraft, "Component/Script/Character");


namespace
{
	// ---- StrafingRun ----
	constexpr float kStrafeFireDistance = 120.0f; // この距離に入ったらミサイルを撃つ
	constexpr float kStrafeMinTurnDistance = 40.0f; // 通り過ぎた後、これ以上離れたらUターン開始
	constexpr float kStrafeRealignDot = 0.9f;  // プレイヤー方向との内積がこれ以上でUターン完了

	// ---- Zigzag ----
	constexpr float kZigzagFrequency = 2.5f; // 蛇行の速さ（rad/秒）
	constexpr float kZigzagLateralWeight = 0.8f; // 横方向へのずらし量（大きいほど大きく蛇行）

	// ---- Loop ----
	constexpr float kLoopTriggerDistance = 90.0f;             // この距離まで近づいたらループ開始
	constexpr float kLoopAngularSpeed = DirectX::XM_PI;    // 1秒で半周（2秒で1回転）
	constexpr float kLoopCooldownSec = 6.0f;              // ループ後、次のループまでの待ち時間

	// ---- DiveBomb ----
	constexpr float kDiveAltitude = 60.0f;  // 上昇時にプレイヤーより上に取る高さ
	constexpr float kDiveEnterAltitudeRatio = 0.9f; // この割合まで登ったら急降下開始
	constexpr float kDivePullUpDistance = 25.0f;  // この距離まで近づいたら引き起こし
	constexpr float kDivePullUpDuration = 1.2f;   // 引き起こし継続時間（秒）
	constexpr float kDiveSpeedScale = 1.6f;   // 急降下中の速度倍率
	constexpr float kClimbSideOffset = 40.0f;  // 上昇中に横へずらす距離

	// 方向ベクトルがほぼ0かどうかの判定
	constexpr float kEpsilonSq = 1e-6f;

	// 周回目標がこの距離（2）以内なら向きを変えない（ぶれ防止）
	constexpr float kOrbitDeadZoneSq = 4.0f;
}
//=========================================================
// ライフサイクルイベント
//=========================================================
void Fighteraircraft::Awake()
{
	KdComponent::Awake();
}

void Fighteraircraft::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto playerObj = scene->Find("Player");
	if (playerObj) m_playerObj = playerObj;
	// SoundManager をシーンから取得して保持
	auto soundObj = scene->Find("SoundManeger");
	if (soundObj) m_pSoundObj = soundObj;
	auto pauseObj = scene->Find("Pouse");
	if (pauseObj) m_pauseObj = pauseObj;
	auto scoreObj = scene->Find("Num");
	if (scoreObj) m_pScoreObj = scoreObj;
	GetGameObject()->SetName("FEnemy");
	if (m_randomizePattern)
	{
		m_pattern = static_cast<FlightPattern>(
			KdRandom::GetInt(0, static_cast<int>(FlightPattern::Count) - 1));
	}
	// 取得した SoundManager オブジェクトからサウンドコンポーネントを取り出して再生
	PlaySE("MoveF", true);
}

void Fighteraircraft::Update()
{
	KdComponent::Update();
	const float dt = KdTime::GetInstance().GetDeltaTime();
	if (dt <= 0.0f) return;
	// 移動音（ループ）。離脱中は止め、それ以外は鳴っていなければ鳴らす
		// 移動音（ループ）。離脱中は止め、それ以外は鳴っていなければ鳴らす
	// ポーズ中は鳴らさない（ポーズで一時停止した音は IsPlaying が false になるため、
	// 判定せずに再生すると新しい音が重なって鳴ってしまう。再開時は ResumeAll で元の音が続きを鳴らす）
	if (m_pauseObj)
	{
		if (!m_pauseObj->IsEnable())
		{
			if (m_isRetreating)
			{
				StopSE("MoveF");
			}
			else if (!IsPlayingSE("MoveF"))
			{
				PlaySE("MoveF", true);
			}
		}
	}
	UpdateColor();

	if (!m_isStealth)
	{
		TryFireMissile();
	}
	if (m_turnTime >= 0)
	{
		m_turnTime -= dt;
	}
	UpdateAIAndMovement();
}

void Fighteraircraft::HeavyUpdate()
{
	KdComponent::HeavyUpdate();
	if (m_shot)
	{
		m_rand = KdRandom::GetInt(1, 4);
	}
	else
	{
		m_rand = KdRandom::GetInt(1, 20);
	}

	if (m_randomizePattern && m_turnTime <= 0)
	{
		m_pattern = static_cast<FlightPattern>(
			KdRandom::GetInt(0, static_cast<int>(FlightPattern::Count) - 1));
		m_turnTime = m_turnTimeMax;

		// 前のパターンの状態を持ち越さない
		m_strafePhase = StrafePhase::Approach;
		m_divePhase = DivePhase::Climb;
		m_isLooping = false;
		m_loopCooldown = 0.0f;
		m_isOrbiting = false;
	}
}

void Fighteraircraft::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// AIおよび移動処理
//=========================================================
Fighteraircraft::OrbitContext Fighteraircraft::BuildOrbitContext(
	const Math::Vector3& myPos, const Math::Vector3& playerPos) const
{
	OrbitContext ctx;
	ctx.distToPlayer = (playerPos - myPos).Length();

	auto playerScript = m_playerObj ? m_playerObj->GetComponent<Player>() : nullptr;
	if (playerScript)
	{
		ctx.isPlayerShooting = playerScript->GetKeyPressed();
		ctx.orbitHeightOffset = playerScript->GetCurrentWorldHeight() + m_orbitHeightMargin;
		ctx.orbitWideOffset = playerScript->GetCurrentWorldWide() + m_orbitWideMargin;
	}
	else
	{
		ctx.orbitHeightOffset = m_orbitHeightMargin;
		ctx.orbitWideOffset = m_orbitWideMargin;
	}

	return ctx;
}

void Fighteraircraft::UpdateOrbitState(const OrbitContext& ctx, const Math::Vector3& myPos, const Math::Vector3& playerPos)
{
	const float baseRadius = m_orbitRadius;
	const float effectiveOrbitRadius = baseRadius + ctx.orbitWideOffset;
	const float exitRange = std::max(m_orbitEnterDistance, effectiveOrbitRadius) + m_orbitExitMargin;

	if (!m_isOrbiting && ctx.distToPlayer <= m_orbitEnterDistance)
	{
		m_isOrbiting = true;

		Math::Vector3 flat = myPos - playerPos;
		if (flat.LengthSquared() > 1e-6f)
		{
			m_orbitAngle = atan2f(flat.z, flat.x);
		}
	}
	else if (m_isOrbiting && ctx.distToPlayer > exitRange)
	{
		m_isOrbiting = false;
	}
}

Math::Vector3 Fighteraircraft::CalcOrbitTargetPos(const OrbitContext& ctx, const Math::Vector3& playerPos)
{
	const float dt = KdTime::GetInstance().GetDeltaTime();

	const float orbitSpeed = ctx.isPlayerShooting ? m_orbitSpeedWhenShooting : m_orbitSpeed;
	const float baseRadius = ctx.isPlayerShooting
		? std::max(m_orbitRadiusWhenShooting, 40.0f)
		: std::max(m_orbitRadius, 60.0f);
	const float orbitRadius = baseRadius + ctx.orbitWideOffset;

	m_orbitAngle += orbitSpeed * dt;
	if (m_orbitAngle > DirectX::XM_2PI)
	{
		m_orbitAngle -= DirectX::XM_2PI;
	}

	return playerPos + Math::Vector3(
		cosf(m_orbitAngle) * orbitRadius,
		m_orbitHeight + ctx.orbitHeightOffset,
		sinf(m_orbitAngle) * orbitRadius
	);
}

Math::Vector3 Fighteraircraft::CalcPursuitTargetDir(const Math::Vector3& myPos, const Math::Vector3& playerPos) const
{
	Math::Vector3 toPlayer = playerPos - myPos;
	if (toPlayer.LengthSquared() > 1e-6f)
	{
		toPlayer.Normalize();
	}
	return toPlayer;
}

Fighteraircraft::MoveCommand Fighteraircraft::BuildCommand(const OrbitContext& ctx, const Math::Vector3& myPos,
	const Math::Vector3& playerPos)
{
	switch (m_pattern)
	{
	case FlightPattern::StrafingRun: return CmdStrafingRun(myPos, playerPos);
	case FlightPattern::Zigzag:      return CmdZigzag(myPos, playerPos);
	case FlightPattern::Loop:        return CmdLoop(myPos, playerPos);
	case FlightPattern::DiveBomb:    return CmdDiveBomb(myPos, playerPos);
	case FlightPattern::Standard:
	default:                         return CmdStandard(ctx, myPos, playerPos);
	}
}
Fighteraircraft::MoveCommand Fighteraircraft::CmdStandard(const OrbitContext& ctx, const Math::Vector3& myPos,
	const Math::Vector3& playerPos)
{
	const float dt = KdTime::GetInstance().GetDeltaTime();

	MoveCommand cmd;
	auto trans = GetGameObject()->GetTransform();
	cmd.desiredDir = trans->GetForward();
	cmd.followSpeed = dt * m_orbitFollowSpeed;

	UpdateOrbitState(ctx, myPos, playerPos);

	if (ctx.isPlayerShooting || m_isOrbiting)
	{
		cmd.targetPos = CalcOrbitTargetPos(ctx, playerPos);

		Math::Vector3 toTarget = cmd.targetPos - myPos;
		// 目標のすぐ近くでは差の向きが不安定なので、今の向きのまま進む
		if (toTarget.LengthSquared() > kOrbitDeadZoneSq)
		{
			cmd.desiredDir = toTarget;
			cmd.desiredDir.Normalize();
		}

		cmd.snapToPos = true;
		cmd.followSpeed = ctx.isPlayerShooting
			? dt * m_shootingFollowSpeedFactor
			: dt * m_orbitFollowSpeed;
	}
	else
	{
		// プレイヤー直撃ではなく、安全な上空・外周進入地点を目指す
		Math::Vector3 flat = myPos - playerPos;
		flat.y = 0.0f;
		if (flat.LengthSquared() < kEpsilonSq) flat = Math::Vector3(1, 0, 0);
		flat.Normalize();

		const float approachRadius = std::max(m_orbitRadius, 60.0f) + ctx.orbitWideOffset;
		const Math::Vector3 targetApproach = playerPos + flat * approachRadius + Math::Vector3(0, m_orbitHeight + ctx.orbitHeightOffset, 0);
		Math::Vector3 toApproach = targetApproach - myPos;
		if (toApproach.LengthSquared() > kEpsilonSq)
		{
			toApproach.Normalize();
			cmd.desiredDir = toApproach;
		}
		else
		{
			cmd.desiredDir = CalcPursuitTargetDir(myPos, playerPos);
		}
	}
	return cmd;
}
// 一撃離脱：接近 → 射撃しながら通過 → Uターン → 再接近 の繰り返し
Fighteraircraft::MoveCommand Fighteraircraft::CmdStrafingRun(const Math::Vector3& myPos, const Math::Vector3& playerPos)
{
	MoveCommand cmd;
	auto trans = GetGameObject()->GetTransform();
	const Math::Vector3 forward = trans->GetForward();
	const Math::Vector3 toPlayer = CalcPursuitTargetDir(myPos, playerPos);
	const float dist = (playerPos - myPos).Length();
	const float facing = forward.Dot(toPlayer); // 1: 真正面 / -1: 真後ろ

	auto playerScript = m_playerObj ? m_playerObj->GetComponent<Player>() : nullptr;
	const float playerHeight = playerScript ? playerScript->GetCurrentWorldHeight() : 10.0f;
	const float playerWide = playerScript ? playerScript->GetCurrentWorldWide() : 10.0f;

	// 突撃を防ぐため、プレイヤー中心ではなく頭上安全通過コースを照準にする
	const float passClearanceHeight = playerHeight + m_orbitHeightMargin + 10.0f;
	const Math::Vector3 flybyTarget = playerPos + Math::Vector3(0, passClearanceHeight, 0);
	Math::Vector3 toFlyby = flybyTarget - myPos;
	if (toFlyby.LengthSquared() > kEpsilonSq) toFlyby.Normalize();

	// すれ違い移行距離（プレイヤー半径＋余裕を持った距離で突撃を回避）
	const float minPassDist = playerWide + 30.0f;

	switch (m_strafePhase)
	{
	case StrafePhase::Approach:
		cmd.desiredDir = toFlyby;
		if (dist < kStrafeFireDistance) { m_shot = true; }   // 射程に入ったら発射要求
		// 背後に回ったか、安全距離まで近づいたら通過・離脱フェーズへ切り替え
		if (facing < 0.0f || dist < minPassDist) { m_strafePhase = StrafePhase::Pass; }
		break;

	case StrafePhase::Pass:
		// 通過中は水平〜やや上昇しながら直進して安全に離脱
		cmd.desiredDir = forward + Math::Vector3(0, 0.2f, 0);
		cmd.desiredDir.Normalize();
		if (dist > kStrafeMinTurnDistance + playerWide) { m_strafePhase = StrafePhase::Turnaround; }
		break;

	case StrafePhase::Turnaround:
		// プレイヤー方向へ旋回（突撃を防ぐため上空通過ターゲットを向く）
		cmd.desiredDir = toFlyby;
		if (facing > kStrafeRealignDot) { m_strafePhase = StrafePhase::Approach; }
		break;
	}
	return cmd;
}

// 蛇行追尾：プレイヤー方向に、左右の揺れを足して進む
Fighteraircraft::MoveCommand Fighteraircraft::CmdZigzag(const Math::Vector3& myPos, const Math::Vector3& playerPos)
{
	const float dt = KdTime::GetInstance().GetDeltaTime();

	MoveCommand cmd;
	m_zigzagTime += dt;

	const Math::Vector3 toPlayer = CalcPursuitTargetDir(myPos, playerPos);
	Math::Vector3 right = Math::Vector3(0, 1, 0).Cross(toPlayer);
	if (right.LengthSquared() < kEpsilonSq) { right = Math::Vector3(1, 0, 0); }
	right.Normalize();

	cmd.desiredDir = toPlayer + right * (sinf(m_zigzagTime * kZigzagFrequency) * kZigzagLateralWeight);
	cmd.desiredDir.Normalize();
	return cmd;
}

// 宙返り：近づいたら垂直ループを1回転し、しばらくは通常の追尾に戻る
Fighteraircraft::MoveCommand Fighteraircraft::CmdLoop(const Math::Vector3& myPos, const Math::Vector3& playerPos)
{
	const float dt = KdTime::GetInstance().GetDeltaTime();

	MoveCommand cmd;
	auto trans = GetGameObject()->GetTransform();
	m_loopCooldown = std::max(0.0f, m_loopCooldown - dt);

	if (!m_isLooping)
	{
		const float dist = (playerPos - myPos).Length();
		if (dist < kLoopTriggerDistance && m_loopCooldown <= 0.0f)
		{
			m_isLooping = true;
			m_loopAngle = 0.0f;
			m_loopStartForward = trans->GetForward();
		}
		else
		{
			cmd.desiredDir = CalcPursuitTargetDir(myPos, playerPos);
			return cmd;
		}
	}

	// ループ開始時の前方向と上方向で作る「垂直の円」に沿って、向きを回していく
	m_loopAngle += kLoopAngularSpeed * dt;
	const Math::Vector3 up(0, 1, 0);
	cmd.desiredDir = m_loopStartForward * cosf(m_loopAngle) + up * sinf(m_loopAngle);
	cmd.desiredDir.Normalize();

	if (m_loopAngle >= DirectX::XM_2PI)
	{
		m_isLooping = false;
		m_loopCooldown = kLoopCooldownSec;
	}
	return cmd;
}

// 急降下攻撃：上空へ登る → 降下して撃つ → 引き起こし → 再び上昇
Fighteraircraft::MoveCommand Fighteraircraft::CmdDiveBomb(const Math::Vector3& myPos, const Math::Vector3& playerPos)
{
	const float dt = KdTime::GetInstance().GetDeltaTime();

	MoveCommand cmd;
	const float dist = (playerPos - myPos).Length();
	auto playerScript = m_playerObj ? m_playerObj->GetComponent<Player>() : nullptr;
	const float playerHeight = playerScript ? playerScript->GetCurrentWorldHeight() : 10.0f;
	const float playerWide = playerScript ? playerScript->GetCurrentWorldWide() : 10.0f;

	// 引き起こし開始距離（プレイヤーサイズに応じて拡大し、突撃を防止）
	const float safePullUpDist = std::max(60.0f, playerWide + playerHeight + 35.0f);

	switch (m_divePhase)
	{
	case DivePhase::Climb:
	{
		// プレイヤーの上空(横にずらした位置)を目指して上昇
		Math::Vector3 away = myPos - playerPos;
		away.y = 0.0f;
		if (away.LengthSquared() < kEpsilonSq) { away = Math::Vector3(1, 0, 0); }
		away.Normalize();

		const float climbAlt = kDiveAltitude + playerHeight;
		const Math::Vector3 climbTarget = playerPos + away * (kClimbSideOffset + playerWide) + Math::Vector3(0, climbAlt, 0);
		Math::Vector3 toTarget = climbTarget - myPos;
		if (toTarget.LengthSquared() > kEpsilonSq) { toTarget.Normalize(); }
		cmd.desiredDir = toTarget;

		if (myPos.y - playerPos.y >= climbAlt * kDiveEnterAltitudeRatio)
		{
			m_divePhase = DivePhase::Dive;
		}
		break;
	}
	case DivePhase::Dive:
	{
		// 急降下目標はプレイヤー直撃ではなく、プレイヤーの上空手前
		const Math::Vector3 diveAim = playerPos + Math::Vector3(0, playerHeight + 15.0f, 0);
		Math::Vector3 toDive = diveAim - myPos;
		if (toDive.LengthSquared() > kEpsilonSq) toDive.Normalize();

		cmd.desiredDir = toDive;
		cmd.speedScale = kDiveSpeedScale;
		m_shot = true; // 急降下中は発射要求を出す
		if (dist < safePullUpDist || myPos.y <= playerPos.y + playerHeight + 10.0f)
		{
			m_divePhase = DivePhase::PullUp;
			m_pullUpTimer = kDivePullUpDuration;
		}
		break;
	}
	case DivePhase::PullUp:
	{
		// 前方＋上方に力強く機首を引き起こして急上昇離脱
		Math::Vector3 fwd = GetGameObject()->GetTransform()->GetForward();
		fwd.y = 0.0f;
		if (fwd.LengthSquared() < kEpsilonSq) { fwd = Math::Vector3(0, 0, 1); }
		fwd.Normalize();
		cmd.desiredDir = fwd + Math::Vector3(0, 1.5f, 0);
		cmd.desiredDir.Normalize();
		cmd.speedScale = kDiveSpeedScale;

		m_pullUpTimer -= dt;
		if (m_pullUpTimer <= 0.0f) { m_divePhase = DivePhase::Climb; }
		break;
	}
	}
	return cmd;
}
void Fighteraircraft::UpdateAIAndMovement()
{
	// Start 時に見つからなかった場合に備えて、探し直す
	if (!m_playerObj)
	{
		if (auto scene = KdFramework::GetInstance().GetScene())
		{
			if (auto p = scene->Find("Player")) m_playerObj = p;
		}
		if (!m_playerObj) return;
	}
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	const float dt = KdTime::GetInstance().GetDeltaTime();
	if (dt <= 0.0f) return;

	const Math::Vector3 myPos = trans->GetPosition();
	const Math::Vector3 playerPos = m_playerObj->GetTransform()->GetPosition();

	if ((m_stockNum <= 0 && !m_isRetreating) || m_isRetreatingD)
	{
		m_isRetreating = true;
	}

	if (m_isRetreating)
	{
		UpdateRetreat(myPos, playerPos);
		return;
	}

	// パターンごとの「今フレームどう動きたいか」を受け取る
	const OrbitContext ctx = BuildOrbitContext(myPos, playerPos);
	MoveCommand cmd = BuildCommand(ctx, myPos, playerPos);

	// 全パターン共通：プレイヤーへの突撃・衝突防止アシスト
	const float minSafeDist = std::max(45.0f, ctx.orbitWideOffset + 15.0f);
	if (ctx.distToPlayer < minSafeDist)
	{
		Math::Vector3 avoidDir = myPos - playerPos;
		avoidDir.y = 0.0f;
		if (avoidDir.LengthSquared() < kEpsilonSq) { avoidDir = Math::Vector3(1, 0, 0); }
		avoidDir.Normalize();

		// 外向き＋上向きへ緊急回避
		Math::Vector3 evade = avoidDir * 0.7f + Math::Vector3(0, 0.7f, 0);
		evade.Normalize();

		const float urgency = std::clamp(1.0f - (ctx.distToPlayer / minSafeDist), 0.0f, 1.0f);
		cmd.desiredDir = Math::Vector3::Lerp(cmd.desiredDir, evade, urgency * 0.85f);
		cmd.desiredDir.Normalize();
		cmd.snapToPos = false; // プレイヤー側に強制スナップされるのを防ぐ
	}

	// 向きの目標を平滑化（毎フレームの細かいぶれを消す）
	if (cmd.desiredDir.LengthSquared() > kEpsilonSq)
	{
		if (m_smoothDir.LengthSquared() < kEpsilonSq) m_smoothDir = trans->GetForward();
		const float k = 1.0f - expf(-m_dirSmooth * dt); // FPSに依存しない補間率
		m_smoothDir = Math::Vector3::Lerp(m_smoothDir, cmd.desiredDir, k);
		if (m_smoothDir.LengthSquared() > kEpsilonSq) m_smoothDir.Normalize();
		cmd.desiredDir = m_smoothDir;
	}

	// 旋回（上限角は60FPS基準。FPSが変わっても旋回速度が変わらないよう dt で補正）
	Math::Quaternion newRot = KdMath::CalcFlightRotation(
		trans->GetForward(), cmd.desiredDir, m_maxAnglePerFrame * dt * 60.0f, m_bankAmount);
	trans->SetRotation(newRot);

	// 移動
	if (cmd.snapToPos)
	{
		// dt が大きいと係数が1を超えて目標を飛び越えるので、1以下に制限する
		trans->SetPosition(Math::Vector3::Lerp(myPos, cmd.targetPos, std::clamp(cmd.followSpeed, 0.0f, 1.0f)));
	}
	else
	{
		trans->SetPosition(myPos + trans->GetForward() * (m_moveSpeed * cmd.speedScale * dt));
	}

	// プレイヤーが撃っている間は反撃する（全パターン共通）
	if (ctx.isPlayerShooting)
	{
		m_shot = true;
	}
}
void Fighteraircraft::TryFireMissile()
{
	if (m_stockNum <= 0) return;

	const float dt = KdTime::GetInstance().GetDeltaTime();

	if (m_fireCoolTime > 0.0f)
	{
		m_fireCoolTime -= dt;
		return;
	}

	if (!m_playerObj) return;

	if ((m_rand <= 2 && m_fireCoolTime <= 0.0f) || m_shot)
	{
		m_shot = false;

		auto prefabAsset = m_missilePrefab.GetAsset();
		if (!prefabAsset) return;

		auto scene = KdFramework::GetInstance().GetScene();
		if (!scene) return;

		auto obj = scene->Instatiate(prefabAsset->guid);
		if (!obj) return;

		obj->SetSerializable(false);
		obj->SetEnable(true);
		if (auto misairu = obj->GetComponent<Misairu>())
		{
			misairu->Setup(m_playerObj);
			PlaySE("ShotF");
		}

		auto trans = GetGameObject()->GetTransform();
		if (trans)
		{
			Math::Vector3 myPos = trans->GetPosition();
			Math::Vector3 myForward = trans->GetForward();

			Math::Vector3 spawnPos = myPos + myForward * 2.0f + Math::Vector3(0, -0.8f, 0);
			if (auto missileTrans = obj->GetTransform())
			{
				missileTrans->SetPosition(spawnPos);
				missileTrans->SetRotation(trans->GetRotation());
				missileTrans->SetScale({ 3.0f, 3.0f, 3.0f });
			}
		}

		m_fireCoolTime = m_fireInterval;
		m_stockNum--;
	}
}

void Fighteraircraft::UpdateColor()
{
	if (!m_isStealth) return;

	float dt = KdTime::GetInstance().GetDeltaTime();
	if (m_colorTime > m_colorTimeMax)
	{
		m_isStealth = false;
		return;
	}
	m_colorTime += dt;

	auto renderer = GetGameObject()->GetComponent<KdModelRendererComponent>();
	if (!renderer) return;
	renderer->InstantiateAllMaterials();   // ★ 先に複製
	auto& mats = renderer->GetMaterials();
	if (mats.empty()) return;

	KdVector4 color = { 1.0f, 1.0f, 1.0f, 1.0f };
	float ratio = (m_colorTimeMax > 0.0f) ? (m_colorTime / m_colorTimeMax) : 0.0f;
	color.w = std::clamp(ratio, 0.0f, 1.0f);

	for (auto mat : mats)
	{
		if (!mat) continue;
		mat->SetOpaque(true);
		mat->SetValue(0, "g_BaseColor", color);
	}
}

void Fighteraircraft::UpdateRetreat(const Math::Vector3& myPos, const Math::Vector3& playerPos)
{
	const float dt = KdTime::GetInstance().GetDeltaTime();

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	Math::Vector3 awayDir = myPos - playerPos;
	if (awayDir.LengthSquared() > 1e-6f)
	{
		awayDir.Normalize();
	}
	else
	{
		awayDir = trans->GetForward();
	}

	Math::Quaternion newRot = KdMath::CalcFlightRotation(
		trans->GetForward(),
		awayDir,
		m_maxAnglePerFrame * dt * 60.0f,
		m_bankAmount);
	trans->SetRotation(newRot);

	Math::Vector3 newPos = myPos + trans->GetForward() * (m_retreatSpeed * dt);
	trans->SetPosition(newPos);

	float dist = (newPos - playerPos).Length();
	if (dist >= m_retreatDistance)
	{
		StopSE("MoveF");
		if (m_isRetreatingD)
		{
			if (!IsPlayingSE("DestroyF"))
			{
				PlaySE("DestroyF");
			}
			if (m_pScoreObj)
			{
				if (auto scoreComp = m_pScoreObj->GetComponent<Score>())
				{
					scoreComp->SetScoreNum(KdRandom::GetInt(10000, 100000));
				}
			}
		}
		if (m_pScoreObj)
		{
			if (auto scoreComp = m_pScoreObj->GetComponent<Score>())
			{
				scoreComp->SetScoreNum(KdRandom::GetInt(100, 1000));
			}
		}
		GetGameObject()->Destroy();
	}
}

//=========================================================
// サウンド
//=========================================================
void Fighteraircraft::PlaySE(const std::string& name, bool loop)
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

void Fighteraircraft::StopSE(const std::string& name)
{
	if (!m_pSoundObj) return;

	if (auto sndComp = m_pSoundObj->GetComponent<KdSoundComponent>())
	{
		sndComp->Stop(name);
	}
}

bool Fighteraircraft::IsPlayingSE(const std::string& name)
{
	if (!m_pSoundObj) return false;

	auto sndComp = m_pSoundObj->GetComponent<KdSoundComponent>();
	return sndComp && sndComp->IsPlaying(name);
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Fighteraircraft::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::SeparatorText("Orbit (Normal)");
	ImGui::DragFloat("Orbit Enter Distance", &m_orbitEnterDistance, 5.0f, 10.0f, 500.0f);
	ImGui::DragFloat("Orbit Radius", &m_orbitRadius, 0.5f, 2.0f, 200.0f);
	ImGui::DragFloat("Orbit Speed", &m_orbitSpeed, 0.1f, 0.1f, 10.0f);
	ImGui::DragFloat("Orbit Height", &m_orbitHeight, 0.5f, -20.0f, 50.0f);
	ImGui::DragFloat("Orbit Exit Margin", &m_orbitExitMargin, 0.5f, 0.0f, 50.0f);
	ImGui::DragFloat("Orbit Follow Speed", &m_orbitFollowSpeed, 0.5f, 0.5f, 30.0f);

	ImGui::SeparatorText("Orbit (While Player Shooting)");
	ImGui::DragFloat("Orbit Speed (Shooting)", &m_orbitSpeedWhenShooting, 0.05f, 0.05f, 5.0f);
	ImGui::DragFloat("Orbit Radius (Shooting)", &m_orbitRadiusWhenShooting, 1.0f, 5.0f, 100.0f);
	ImGui::DragFloat("Follow Speed (Shooting)", &m_shootingFollowSpeedFactor, 0.5f, 0.5f, 20.0f);

	ImGui::SeparatorText("Player-relative Margin");
	ImGui::DragFloat("Orbit Height Margin", &m_orbitHeightMargin, 0.5f, 0.0f, 50.0f);
	ImGui::DragFloat("Orbit Wide Margin", &m_orbitWideMargin, 0.5f, 0.0f, 50.0f);

	ImGui::SeparatorText("Movement");
	ImGui::DragFloat("Move Speed", &m_moveSpeed, 0.5f, 1.0f, 100.0f);
	ImGui::DragFloat("Turn Time", &m_turnTime, 0.1f, 0.1f, 20.0f);
	ImGui::DragFloat("Turn TimeMax", &m_turnTimeMax, 0.1f, 0.1f, 20.0f);
	ImGui::DragFloat("Bank Amount", &m_bankAmount, 0.05f, 0.0f, 2.0f);

	ImGui::SeparatorText("Missile");
	ImGui::DragFloat("Fire Interval", &m_fireInterval, 0.1f, 0.1f, 10.0f);
	m_missilePrefab.Editor_ImGui("Missile Prefab");


	ImGui::SeparatorText("Debug");
	ImGui::Text("Is Orbiting: %s", m_isOrbiting ? "true" : "false");
	ImGui::Text("Missile Stock: %d", m_stockNum);
}

void Fighteraircraft::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	if (jsonData.contains("Misairu")) m_missilePrefab.Deserialize("Misairu", jsonData);
	auto read = [&](const char* key, auto& dst) {
		if (jsonData.contains(key)) dst = jsonData[key].get<std::remove_reference_t<decltype(dst)>>();
		};
	read("OrbitEnterDistance", m_orbitEnterDistance);
	read("OrbitRadius", m_orbitRadius);
	read("OrbitSpeed", m_orbitSpeed);
	read("OrbitHeight", m_orbitHeight);
	read("OrbitExitMargin", m_orbitExitMargin);
	read("OrbitFollowSpeed", m_orbitFollowSpeed);
	read("OrbitSpeedShooting", m_orbitSpeedWhenShooting);
	read("OrbitRadiusShooting", m_orbitRadiusWhenShooting);
	read("FollowSpeedShooting", m_shootingFollowSpeedFactor);
	read("OrbitHeightMargin", m_orbitHeightMargin);
	read("OrbitWideMargin", m_orbitWideMargin);
	read("MoveSpeed", m_moveSpeed);
	read("TurnTimeMax", m_turnTimeMax);
	read("BankAmount", m_bankAmount);
	read("FireInterval", m_fireInterval);
	read("RandomizePattern", m_randomizePattern);
}

void Fighteraircraft::PostDeserialize()
{
	m_missilePrefab.Link();

}

void Fighteraircraft::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_missilePrefab.Serialize("Misairu", outJson);
	// Serialize（同じキーで）
	outJson["OrbitEnterDistance"] = m_orbitEnterDistance;
	outJson["OrbitRadius"] = m_orbitRadius;
	outJson["OrbitSpeed"] = m_orbitSpeed;
	outJson["OrbitHeight"] = m_orbitHeight;
	outJson["OrbitExitMargin"] = m_orbitExitMargin;
	outJson["OrbitFollowSpeed"] = m_orbitFollowSpeed;
	outJson["OrbitSpeedShooting"] = m_orbitSpeedWhenShooting;
	outJson["OrbitRadiusShooting"] = m_orbitRadiusWhenShooting;
	outJson["FollowSpeedShooting"] = m_shootingFollowSpeedFactor;
	outJson["OrbitHeightMargin"] = m_orbitHeightMargin;
	outJson["OrbitWideMargin"] = m_orbitWideMargin;
	outJson["MoveSpeed"] = m_moveSpeed;
	outJson["TurnTimeMax"] = m_turnTimeMax;
	outJson["BankAmount"] = m_bankAmount;
	outJson["FireInterval"] = m_fireInterval;
	outJson["RandomizePattern"] = m_randomizePattern;
}