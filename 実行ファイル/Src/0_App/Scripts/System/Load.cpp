#include "KdFramework.h"
#include "Load.h"
#include "Component/KdSoundComponent.h"

SetClassAssembly(Load, "Component/Script/System");

namespace
{
	constexpr int kLoopingPhaseIndex = 1; // ロード中にループ再生しているTweenフェーズ番号（初期化完了時に終了させる）

	const char* const kLoadObjectName = "Load"; // Load自身のオブジェクト名
	const char* const kLoadingBgmName = "Load"; // ロード中BGMの登録名
	constexpr int kSoundRetryInterval = 30; // SoundManager を探し直す間隔（フレーム）
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Load::Awake()
{
	KdComponent::Awake();
}

void Load::Start()
{
	KdComponent::Start();
	GetGameObject()->StartInit();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// Load は Prefab で使うため、サウンドはシーンから名前で取得する
	// （シーンによって "SoundManeger" / "SoundManager" のどちらの綴りでも拾えるようにしている）
	auto soundObj = scene->Find("SoundManeger");
	if (!soundObj) soundObj = scene->Find("SoundManager");
	if (soundObj) m_pSoundObj = soundObj;
	auto& mouse = KdInput::GetInstance().GetMouse();
	ShowCursor(false);
	mouse.SetMode(DirectX::Mouse::MODE_RELATIVE);
}

void Load::Update()
{
	KdComponent::Update();

	// ロード中BGM：他のオブジェクトの Start（KdSoundComponent の StopAll）で止められても、
	// ロードが終わるまで鳴っていなければ鳴らし直す
	if (!m_pSoundObj && (m_soundRetryFrame++ % kSoundRetryInterval) == 0)
	{
		if (auto scene = KdFramework::GetInstance().GetScene())
		{
			auto soundObj = scene->Find("SoundManeger");
			if (!soundObj) soundObj = scene->Find("SoundManager");
			if (soundObj) m_pSoundObj = soundObj;
		}
	}
	auto sndComp = m_pSoundObj ? m_pSoundObj->GetComponent<KdSoundComponent>() : nullptr;

	// 全オブジェクト初期化済みか判定
	if (AreOtherObjectsInitialized())
	{
		if (m_bgmStarted)
		{
			if (sndComp) sndComp->Stop(kLoadingBgmName);
			m_bgmStarted = false;
		}
		if (auto tween = m_tweenController.GetComponent())
		{
			if (tween->GetCurrentFaze() == kLoopingPhaseIndex)
			{
				tween->EndFaze(tween->GetCurrentFaze());
			}

			// 終了アニメーション完了後に非アクティブ化
			if (tween->IsAllFinished())
			{
				GetGameObject()->EndInit();
				GetGameObject()->SetEnable(false);
			}
		}
		else
		{
			// 終了アニメなし → 即非アクティブ化
			GetGameObject()->EndInit();
			GetGameObject()->SetEnable(false);
		}
	}
	else
	{
		if (sndComp && !sndComp->IsPlaying(kLoadingBgmName))
		{
			sndComp->Play(kLoadingBgmName, true);
			m_bgmStarted = true;
		}

		if (auto tween = m_tweenController.GetComponent())
		{
			if (!tween->IsAllPlaying())
			{
				tween->PlayAll();
			}
		}
	}
}

void Load::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 公開判定API
//=========================================================
bool Load::AreOtherObjectsInitialized() const
{
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return false;

	for (auto object : scene->GetCollectedObjects())
	{
		// Load自身は除外
		if (object->GetName() == kLoadObjectName) continue;

		// 他のオブジェクトが未初期化ならfalse
		if (!object->IsInit())
		{
			return false;
		}
	}
	return true;
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Load::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_tweenController.Editor_ImGui(u8"ロードTween");
}

void Load::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_tweenController.Deserialize("m_tweenController", jsonData);
}

void Load::PostDeserialize()
{
	m_tweenController.Link();
}

void Load::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_tweenController.Serialize("m_tweenController", outJson);
}
