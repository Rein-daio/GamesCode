#include "KdFramework.h"
#include "TutorialManager.h"
#include "0_App/Scripts/Character/Player.h"
#include "0_App/Scripts/Camera/PlayerCamera.h"
#include "0_App/Scripts/UI/Time.h"
#include "0_App/Scripts/UI/Score.h"
#include "0_App/Scripts/UI/ObjNum.h"
#include "0_App/Scripts/System/MapSystem.h"
#include "Component/KdBreakableComponent.h"
#include "Component/UI/KdTextComponent.h"

#include <algorithm>
#include <cmath>

SetClassAssembly(TutorialManager, "Component/Script/System");

namespace
{
	// シーン内のオブジェクト名
	const char* const kPlayerName = "Player";
	const char* const kCameraName = "PlayerCamera";
	const char* const kTimeName = "Timer";
	const char* const kObjNumName = "ObjNum";
	const char* const kMapName = "Map";
	const char* const kTextName = "TutorialComment";
	const char* const kPointName = "TutorialPoint";

	// マップモデル内のマーカーノード名（Blender で作成）
	const char* const kMarkerMove = "Tutorial_Step1_Move";
	const char* const kMarkerLaser = "Tutorial_Step3_Laser";
	const char* const kMarkerCollapse = "Tutorial_Step4_Collapse";
	const char* const kMarkerCombo = "Tutorial_Step5_Combo";
	const char* const kMarkerEnemy = "Tutorial_Step7_Enemy";

	/*constexpr float kPi = 3.14159265358979f;*/
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void TutorialManager::Awake()
{
	KdComponent::Awake();
}

void TutorialManager::Start()
{
	KdComponent::Start();

	m_isSetup = false;
	m_finished = false;
	m_stepIndex = -1;
	BuildSteps();
}

void TutorialManager::Update()
{
	KdComponent::Update();

	if (m_finished) return;
	if (!EnsureSetup()) return;

	const float dt = KdTime::GetInstance().GetDeltaTime();
	const auto& keyboard = KdInput::GetInstance().GetKeyboardState();

	// Enter / Space は押した瞬間だけ反応させる
	const bool enterPressed = keyboard.Enter && !m_prevEnter;
	const bool spacePressed = keyboard.Space && !m_prevSpace;
	m_prevEnter = keyboard.Enter;
	m_prevSpace = keyboard.Space;

	if (m_stepIndex < 0)
	{
		EnterStep(0);
		return;
	}

	Step& step = m_steps[m_stepIndex];
	m_stepTimer += dt;

	// マップのロード待ちでマーカーが取れなかった場合に備え、しばらくは取り直す
	if (!m_hasMarker && !step.markerName.empty() && m_stepTimer < kMarkerWaitTime)
	{
		m_hasMarker = FindMarker(step.markerName, m_markerPos);
	}
	DrawMarker();
	UpdatePointObject();

	if (!m_stepDone)
	{
		const bool done = step.isDone ? step.isDone(dt) : false;
		const bool timedOut = step.timeout > 0.0f && m_stepTimer >= step.timeout;

		if (done || timedOut || enterPressed) // Enter でスキップ
		{
			m_stepDone = true;
			m_stepTimer = 0.0f;
		}
	}

	if (!m_stepDone) return;

	// 達成後：確認が必要なステップは Space を待つ。それ以外は少し見せてから次へ
	if (step.needConfirm)
	{
		if (spacePressed || enterPressed) AdvanceStep();
	}
	else if (m_stepTimer >= kStepInterval)
	{
		AdvanceStep();
	}
}

void TutorialManager::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 準備
//=========================================================
bool TutorialManager::EnsureSetup()
{
	if (m_isSetup) return true;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return false;

	auto playerObj = scene->Find(kPlayerName);
	auto mapObj = scene->Find(kMapName);
	auto textObj = scene->Find(kTextName);
	if (!playerObj || !mapObj || !textObj) return false;

	m_player = playerObj->GetComponent<Player>();
	m_mapSystem = mapObj->GetComponent<MapSystem>();
	m_breakable = mapObj->GetComponent<KdBreakableComponent>();
	m_text = textObj->GetComponent<KdTextComponent>();
	m_point = scene->Find(kPointName); // 光の柱オブジェクト（無くてもチュートリアルは進む）

	if (auto camObj = scene->Find(kCameraName))  m_camera = camObj->GetComponent<PlayerCamera>();
	if (auto timeObj = scene->Find(kTimeName))   m_time = timeObj->GetComponent<Time>();
	if (auto numObj = scene->Find(kObjNumName))  m_objNum = numObj->GetComponent<ObjNum>();

	if (m_player.expired() || m_mapSystem.expired() || m_breakable.expired() || m_text.expired()) return false;

	// チュートリアル中はゲームを進行させない（制限時間・敵の自動出現・リザルト遷移）
	if (auto time = m_time.lock()) time->SetPaused(true);
	if (auto objNum = m_objNum.lock())
	{
		objNum->SetEnemySpawnEnabled(false);
		objNum->SetResultTransitionEnabled(false);
	}

	m_isSetup = true;
	UpdatePointObject(); // 最初のステップが始まるまでは隠しておく
	return true;
}

bool TutorialManager::GetPlayerPos(KdVector3& outPos) const
{
	auto player = m_player.lock();
	if (!player) return false;
	auto owner = player->GetGameObject();
	if (!owner || !owner->GetTransform()) return false;

	outPos = owner->GetTransform()->GetPosition();
	return true;
}

bool TutorialManager::FindMarker(const std::string& name, KdVector3& outPos) const
{
	auto mapSystem = m_mapSystem.lock();
	if (!mapSystem) return false;

	const auto points = mapSystem->FindPointsByNamePatternSorted(name);
	if (points.empty()) return false;

	outPos = points.front();
	return true;
}

//=========================================================
// ステップ定義
//=========================================================
void TutorialManager::BuildSteps()
{
	m_steps.clear();

	// --- 0: はじめに ---
	{
		Step s;
		s.text = u8"UFOを操作して街を壊そう！（Enterで各項目をスキップ）";
		s.timeout = 4.0f;
		s.abilities = Player::AbilityNone; // 説明中は操作させない
		m_steps.push_back(std::move(s));
	}

	// --- 1: 移動 ---
	{
		Step s;
		s.text = u8"WASDキーで移動。光る目印まで飛ぼう";
		s.markerName = kMarkerMove;
		s.abilities = Player::AbilityMove;
		s.isDone = [this](float)
			{
				KdVector3 p;
				if (!m_hasMarker) return m_stepTimer >= kMarkerWaitTime; // マーカーが無ければ飛ばす
				if (!GetPlayerPos(p)) return false;
				const float dx = p.x - m_markerPos.x;
				const float dz = p.z - m_markerPos.z;
				return dx * dx + dz * dz < kMoveReachRadius * kMoveReachRadius;
			};
		m_steps.push_back(std::move(s));
	}

	// --- 2: カメラ ---
	{
		Step s;
		s.text = u8"マウスを左右に動かしてカメラを回そう";
		s.abilities = Player::AbilityMove;
		s.onEnter = [this]()
			{
				auto cam = m_camera.lock();
				m_cameraStartDeg = cam ? cam->GetRotAngleY() : 0.0f;
			};
		s.isDone = [this](float)
			{
				auto cam = m_camera.lock();
				if (!cam) return true; // カメラが無ければこのステップは飛ばす
				return std::abs(cam->GetRotAngleY() - m_cameraStartDeg) >= kCameraTurnDeg;
			};
		m_steps.push_back(std::move(s));
	}

	// --- 3: 吸収リング → レーザー ---
	{
		Step s;
		s.text = u8"左クリック長押しで吸収光線、離すとレーザー発射！ 建物の上でやってみよう";
		s.markerName = kMarkerLaser;
		s.abilities = Player::AbilityMove | Player::AbilityRing;
		s.onEnter = [this]() { m_sawRing = false; m_sawLaser = false; };
		s.isDone = [this](float)
			{
				auto player = m_player.lock();
				if (!player) return true;
				if (player->GetRingCount() > 0) m_sawRing = true;
				if (player->GetLaser()) m_sawLaser = true;
				return m_sawRing && m_sawLaser;
			};
		m_steps.push_back(std::move(s));
	}

	// --- 4: 建物破壊 → 崩れる ---
	//{
	//	Step s;
	//	s.text = u8"塔の細い足元を壊すと、支えを失った上の部分が崩れ落ちる！";
	//	s.markerName = kMarkerCollapse;
	//	s.abilities = Player::AbilityMove | Player::AbilityRing;
	//	s.onEnter = [this]() { m_baseCount = -1; m_fallbackStart = -1; };
	//	s.isDone = [this](float)
	//		{
	//			auto breakable = m_breakable.lock();
	//			if (!breakable) return true;

	//			if (m_hasMarker)
	//			{
	//				const int alive = (int)breakable->GetAliveVoxelsInRadius(m_markerPos, kCollapseRadius).size();
	//				if (m_baseCount < 0)
	//				{
	//					if (alive > 0) m_baseCount = alive; // ボクセル生成後の最初の値を基準にする
	//					return false;
	//				}
	//				return (float)alive <= (float)m_baseCount * kCollapseRatio;
	//			}

	//			// マーカーが無いときは、全体の破壊数で判定する
	//			const int now = breakable->GetCurrentVoxelCount();
	//			if (m_fallbackStart < 0)
	//			{
	//				if (now > 0) m_fallbackStart = now;
	//				return false;
	//			}
	//			return m_fallbackStart - now >= kFallbackBreakCount;
	//		};
	//	m_steps.push_back(std::move(s));
	//}

	// --- 5: コンボ ---
	{
		Step s;
		s.text = u8"連続で壊すとコンボ！ コンボ中はスコアアップ（緑ゲージが時間）";
		s.markerName = kMarkerCombo;
		s.abilities = Player::AbilityMove | Player::AbilityRing;
		s.isDone = [this](float)
			{
				auto player = m_player.lock();
				return !player || player->GetComboCount() >= kComboGoal;
			};
		m_steps.push_back(std::move(s));
	}

	// --- 6: 爆撃 ---
	{
		Step s;
		s.text = u8"右クリックでエネルギーを消費して爆撃！（エネルギーは赤いフレーム）";
		s.abilities = Player::AbilityAll; // 爆撃を解禁
		s.onEnter = [this]()
			{
				// 爆撃を撃てるだけのエネルギーを与える（ConsumeEnergy に負の値を渡すと増える）
				if (auto player = m_player.lock()) player->ConsumeEnergy(-kGrantEnergy);
			};
		s.isDone = [this](float)
			{
				auto player = m_player.lock();
				return !player || player->GetShooting();
			};
		m_steps.push_back(std::move(s));
	}

	// --- 7: 敵 ---
	{
		Step s;
		s.text = u8"戦車が出現！ 敵と砲弾は吸収できる。戦車を壊すと破片を多く落とす";
		s.markerName = kMarkerEnemy;
		s.timeout = 60.0f;
		s.onEnter = [this]() { m_enemySpawned = false; m_enemyRetry = 0.0f; };
		s.isDone = [this](float dt)
			{
				auto objNum = m_objNum.lock();
				if (!objNum) return true;

				if (!m_enemySpawned)
				{
					m_enemyRetry -= dt;
					if (m_enemyRetry <= 0.0f)
					{
						m_enemySpawned = objNum->SpawnTutorialEnemy();
						m_enemyRetry = kEnemyRetryInterval; // マップ準備中などで失敗したら再試行
					}
					return false;
				}
				return objNum->GetAliveEnemyCount() == 0; // 倒した（吸収・破壊）
			};
		m_steps.push_back(std::move(s));
	}

	// --- 8: ポーズ・制限時間 ---
	{
		Step s;
		s.text = u8"ESCキーでポーズ。本番は制限時間内に街をすべて壊そう";
		s.timeout = 8.0f;
		m_steps.push_back(std::move(s));
	}

	// --- 9: 完了 ---
	{
		Step s;
		s.text = u8"チュートリアル完了！ Spaceキーでゲーム開始";
		s.needConfirm = true;
		s.isDone = [](float) { return true; };
		m_steps.push_back(std::move(s));
	}
}

void TutorialManager::AdvanceStep()
{
	if (m_stepIndex + 1 < (int)m_steps.size())
	{
		EnterStep(m_stepIndex + 1);
	}
	else
	{
		FinishTutorial();
	}
}

void TutorialManager::EnterStep(int index)
{
	m_stepIndex = index;
	m_stepTimer = 0.0f;
	m_stepDone = false;

	Step& step = m_steps[index];

	m_hasMarker = !step.markerName.empty() && FindMarker(step.markerName, m_markerPos);

	if (auto text = m_text.lock())
	{
		// 先頭に進行状況（最初と最後の案内は除く）を付ける
		const int last = (int)m_steps.size() - 1;
		std::string label = step.text;
		if (index > 0 && index < last)
		{
			label = "[" + std::to_string(index) + "/" + std::to_string(last - 1) + "] " + label;
		}
		text->SetText(label);
	}

	// このステップで使える操作を Player へ反映（段階的に解禁する）
	if (auto player = m_player.lock()) player->SetAllowedAbilities(step.abilities);

	if (step.onEnter) step.onEnter();
}

//=========================================================
// 目印の描画（デバッグ描画を流用：光の柱と地面の輪）
//=========================================================
void TutorialManager::DrawMarker() const
{
	if (!m_hasMarker) return;

	const KdColor color(0.2f, 1.0f, 1.0f, 1.0f);
	auto& drawer = KdDebugDrawer::GetInstance();

	// 光の柱は TutorialPoint オブジェクトで表示する。無いときだけ線で代用
	if (!m_point) drawer.AddDebugLine(m_markerPos, m_markerPos + KdVector3(0, kMarkerBeamHeight, 0), color, 0.0f, true);

	const float radius = (m_stepIndex == 1) ? kMoveReachRadius : 8.0f; // 移動ステップは到達範囲を示す
	for (int i = 0; i < kMarkerRingSegments; ++i)
	{
		const float a0 = 2.0f * KdPI * (float)i / (float)kMarkerRingSegments;
		const float a1 = 2.0f * KdPI * (float)(i + 1) / (float)kMarkerRingSegments;
		const KdVector3 p0 = m_markerPos + KdVector3(std::cos(a0) * radius, 0.5f, std::sin(a0) * radius);
		const KdVector3 p1 = m_markerPos + KdVector3(std::cos(a1) * radius, 0.5f, std::sin(a1) * radius);
		drawer.AddDebugLine(p0, p1, color, 0.0f, true);
	}
}

// TutorialPoint（光の柱）を現在のマーカー位置へ移動して表示。マーカーが無い／終了後は隠す
void TutorialManager::UpdatePointObject()
{
	if (!m_point) return;

	const bool show = m_isSetup && m_hasMarker && !m_finished;
	m_point->SetEnable(show);
	if (show && m_point->GetTransform())
	{
		m_point->GetTransform()->SetPosition(m_markerPos);
	}
}

//=========================================================
// 完了
//=========================================================
void TutorialManager::FinishTutorial()
{
	if (m_finished) return;
	m_finished = true;
	UpdatePointObject();
	if (auto player = m_player.lock()) player->SetAllowedAbilities(Player::AbilityAll);
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;
	auto scoreObj = scene->Find("Num");
	if (auto score=scoreObj->GetComponent<Score>())
	{
		score->RSetScoreNum();
	}
	auto gameScene = m_gameScene.GetAsset();
	if (!gameScene) return;

	KdFramework::GetInstance().SceneTransitionReservation(gameScene->guid.c_str());
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void TutorialManager::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_gameScene.Editor_ImGui(u8"遷移先（ゲーム本編）");

	ImGui::Text("Step : %d / %d", m_stepIndex, (int)m_steps.size() - 1);
	if (ImGui::Button(u8"次のステップへ") && m_isSetup && !m_finished)
	{
		AdvanceStep();
	}
}

void TutorialManager::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_gameScene.Deserialize("m_gameScene", jsonData);
}

void TutorialManager::PostDeserialize()
{
	KdComponent::PostDeserialize();
	m_gameScene.Link();
}

void TutorialManager::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_gameScene.Serialize("m_gameScene", outJson);
}