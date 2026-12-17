#include "KdFramework.h"
#include "Pouse.h"
#include "0_App/main.h"
#include "0_App/Scripts/UI/Button.h"
#include "Load.h"

SetClassAssembly(Pouse, "Component/Script/System");

namespace
{
	const char* const kResultSceneFileName = "Result.scene"; // Resultシーンのファイル名（カーソル表示を切り替えない）
	const char* const kLoadObjectName      = "Load";         // ロード画面オブジェクト名
	const char* const kLoadingBgmName = "Load"; // ロード中BGMの登録名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Pouse::Awake()
{
	KdComponent::Awake();
}

void Pouse::Start()
{
	KdComponent::Start();

	m_isLoaded = false;
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;
	auto soundObj = scene->Find("SoundManeger");
	if (!soundObj) soundObj = scene->Find("SoundManager");
	if (soundObj) m_pSoundObj = soundObj;
	const std::string path =
		KdAssetManager::GetInstance().GetFilePathWithGuid(
			scene->GetSceneGuid());

	if (path.find(kResultSceneFileName) == std::string::npos)
	{
		// 表示/非表示は Mouse::SetMode が切り替える（ShowCursor を重ねて呼ぶとカウンタがずれる）
		KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);
	}
	SetButtonFunctions();
}

void Pouse::Update()
{
	KdComponent::Update();
	const auto& keyboard = KdInput::GetInstance().GetKeyboardState();

	if (!UpdateLoadState()) return;

	// ロード完了後、F6キーでポーズ画面を開く
	if (m_isLoaded)
	{
		if (keyboard.Escape)
		{
			if (!m_isPushingPauseKey)
			{
				m_isPushingPauseKey = true;
				auto pauseObject = m_pauseObject.GetGameObject();
				if (pauseObject)
				{
					pauseObject->SetEnable(true);
					pauseObject->StartInit();
					m_isPaused = false;
					if (m_pSoundObj)
					{
						auto sndComp = m_pSoundObj ? m_pSoundObj->GetComponent<KdSoundComponent>() : nullptr;
						if (sndComp) sndComp->PauseAll();

						if (sndComp && !sndComp->IsPlaying(kLoadingBgmName)) sndComp->Play(kLoadingBgmName, true);
						ShowCursor(true);
						KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);

					}
				}
			}
			
		}
		
	}
	
	ApplyPauseCursorState();
}

void Pouse::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 内部処理
//=========================================================
bool Pouse::UpdateLoadState()
{
	if (m_isLoaded) return true;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return true;
	if (!scene->CheckAllObjectsInitialized())
	{
		return false;
	}
	//for (auto object : scene->GetCollectedObjects())
	//{
	//	if (object->GetName() != kLoadObjectName) continue;

	//	auto load = object->GetComponent<Load>();
	//	if (!load) continue;

	//	if (!load->GetGameObject()->IsInit())
	//	{
	//		return false; // ロード中はポーズ処理を行わない
	//	}
	//	m_isLoaded = true;
	//}
	m_isLoaded = true;
	return true;
}

void Pouse::ApplyPauseCursorState()
{
	if (m_isPaused == m_wasPaused) return;

	KdInput::GetInstance().GetMouse().SetMode(
		m_isPaused ?
		DirectX::Mouse::MODE_ABSOLUTE :
		DirectX::Mouse::MODE_RELATIVE);

	m_wasPaused = m_isPaused;
}

void Pouse::SetButtonFunctions()
{
	auto exitButton = m_exitButton.GetComponent();
	if (exitButton)
	{
		exitButton->SetDecideFunction(
			[]() {
				Application::GetInstance().End();
			}
		);
	}

	auto replayButton = m_replayButton.GetComponent();
	if (replayButton)
	{
		replayButton->SetDecideFunction(
			[this]()
			{
				auto pauseObject = m_pauseObject.GetGameObject();
				if (!pauseObject) return;

				pauseObject->EndInit();
				pauseObject->SetEnable(false);
				if (m_pSoundObj)
				{
					auto sndComp = m_pSoundObj ? m_pSoundObj->GetComponent<KdSoundComponent>() : nullptr;
					if (sndComp)
					{
						sndComp->ResumeAll();
						sndComp->Stop(kLoadingBgmName);
					}
				}
				m_isPaused = false;
				m_isPushingPauseKey = false;
			}
		);
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Pouse::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_replayButton.Editor_ImGui(u8"GameReStartボタン");
	m_exitButton.Editor_ImGui(u8"Exitボタン");
	m_pauseObject.Editor_ImGui(u8"Pouse画面");
}

void Pouse::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_replayButton.Deserialize("m_replay", jsonData);
	m_exitButton.Deserialize("m_exit", jsonData);
	m_pauseObject.Deserialize("m_pouse", jsonData);
}

void Pouse::PostDeserialize()
{
	m_replayButton.Link();
	m_exitButton.Link();
	m_pauseObject.Link();
}

void Pouse::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_replayButton.Serialize("m_replay", outJson);
	m_exitButton.Serialize("m_exit", outJson);
	m_pauseObject.Serialize("m_pouse", outJson);
}
