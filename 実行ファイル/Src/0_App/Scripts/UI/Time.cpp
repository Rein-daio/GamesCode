#include "KdFramework.h"
#include "Time.h"
#include "../Character/Player.h"


SetClassAssembly(Time, "Component/Script/UI");

namespace
{
	constexpr int kSecondsPerMinute = 60;
	constexpr int kTimeTextBufferSize = 32;
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Time::Awake()
{
	KdComponent::Awake();
}

void Time::Start()
{
	KdComponent::Start();

	// 自身のTextComponentを取得
	if (auto owner = GetGameObject())
	{
		m_text = owner->GetComponent<KdTextComponent>();
	}

	// Playerオブジェクトを取得
	auto scene = KdFramework::GetInstance().GetScene();
	if (scene)
	{
		m_playerObj = scene->Find("Player");
	}

	// タイマーを初期化
	m_currentTime = m_initialTime;
	m_isTimeUp = false;

	// 自爆処理の状態を初期化
	m_isSelfDestructStarted = false;
	m_isResultTransitionReserved = false;
	m_selfDestructTimer = 0.0f;
}

//=========================================================
// 更新処理
//=========================================================
void Time::Update()
{
	KdComponent::Update();

	const float deltaTime = KdTime::GetInstance().GetDeltaTime();

	//=====================================================
	// タイムアップ後の処理
	//=====================================================
	if (m_isTimeUp)
	{
		// リザルト遷移予約済みなら何もしない
		if (m_isResultTransitionReserved)
		{
			return;
		}

		// 自爆アニメーションを一度だけ開始
		/*if (!m_isSelfDestructStarted)
		{
			m_isSelfDestructStarted = true;
			m_selfDestructTimer = 0.0f;

			bool isPlayerFound = false;

			if (m_playerObj)
			{
				if (auto player = m_playerObj->GetComponent<Player>())
				{
					player->StartSelfDestruct();
					isPlayerFound = true;
				}
			}

			
		}*/

		// 自爆開始からの経過時間
		m_selfDestructTimer += deltaTime;

		// UFOBomの再生終了を確認
		bool isAnimationEnded = false;

		/*if (m_playerObj)
		{
			if (auto model =
				m_playerObj->GetComponent<Player>()->GetPlayerModel())
			{
				if (auto anim =
					model->GetComponent<KdAnimationComponent>())
				{
					isAnimationEnded = anim->IsEnded("UFOBom");
				}
			}
		}*/

		// アニメーション終了、または10秒経過でリザルトへ移行
		if (isAnimationEnded ||
			m_selfDestructTimer >= kSelfDestructTimeout)
		{

			auto resultScene = m_resultScene.GetAsset();

			// リザルトシーンが設定されていない場合は、
			// 遷移予約を行わず、次のフレームでも再確認する
			if (!resultScene)
			{
				return;
			}

			auto scene = KdFramework::GetInstance().GetScene();
			if (!scene)
			{
				return;
			}

			// 二重予約を防止
			m_isResultTransitionReserved = true;

			KdFramework::GetInstance().SceneTransitionReservation(
				resultScene->guid.c_str());
		}

		return;
	}

	//=====================================================
	// 通常のタイマー処理
	//=====================================================
	if (m_isPaused)
	{
		return;
	}

	auto text = m_text.lock();

	// 残り時間を減算
	m_currentTime -= deltaTime;

	if (m_currentTime <= 0.0f)
	{
		m_currentTime = 0.0f;
		m_isTimeUp = true;
	}

	// MM:SS形式で表示
	const int totalSeconds = static_cast<int>(m_currentTime);
	const int minutes = totalSeconds / kSecondsPerMinute;
	const int seconds = totalSeconds % kSecondsPerMinute;

	if (text)
	{
		char buffer[kTimeTextBufferSize];

		sprintf_s(
			buffer,
			u8"Time:%02d:%02d",
			minutes,
			seconds);

		text->SetText(buffer);
	}
}

void Time::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Time::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::DragFloat(
		u8"制限時間(秒)",
		&m_initialTime,
		1.0f,
		0.0f,
		9999.0f);

	ImGui::SliderFloat(
		u8"残り時間(秒)",
		&m_currentTime,
		0.0f,
		m_initialTime);

	m_resultScene.Editor_ImGui(u8"リザルト画面");
}

void Time::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	if (jsonData.contains("remainingTime"))
	{
		m_initialTime = jsonData["remainingTime"].get<float>();
	}

	if (jsonData.contains("ResultScene"))
	{
		m_resultScene.Deserialize("ResultScene", jsonData);
	}
}

void Time::PostDeserialize()
{
	m_resultScene.Link();
}

void Time::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["remainingTime"] = m_initialTime;
	m_resultScene.Serialize("ResultScene", outJson);
}