#include "KdFramework.h"
#include "Title.h"
#include "0_App/main.h"
#include "0_App/Scripts/UI/Button.h"

SetClassAssembly(Title, "Component/Script/System");

namespace
{
	const char* const kTitleBgmName = "Title"; // タイトルBGM名
	const char* const kResultBgmName = "Result"; // リザルトBGM名
	const char* const kResultSceneFileName = "Result.scene"; // Resultシーンのファイル名
	constexpr float kMaxDt = 0.05f;               // フレーム落ち時の暴走防止
}
static float FrameDt()
{
	return std::min(KdTime::GetInstance().GetDeltaTime(), kMaxDt);
}
//=========================================================
// ライフサイクルイベント
//=========================================================
void Title::Awake()
{
	KdComponent::Awake();
}

void Title::Start()
{
	KdComponent::Start();

	ShowCursor(true);
	KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);
	SetButtonFunctions();
}

void Title::Update()
{
	KdComponent::Update();
	if (!isStart)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		if (!scene) return;

		const std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(scene->GetSceneGuid());

		// Result シーンなら画面中央、通常シーンならデフォルト位置に配置
		if (path.find(kResultSceneFileName) != std::string::npos)
		{
			auto sound = m_sound.GetRefComponent();
			if (sound && !sound->IsPlaying(kResultBgmName))
			{
				sound->Play(kResultBgmName, true);
			}
		}
		else
		{
			auto sound = m_sound.GetRefComponent();
			if (sound && !sound->IsPlaying(kTitleBgmName))
			{
				sound->Play(kTitleBgmName, true);
			}
		}
		isStart = true;
	}
	
	
}

void Title::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 内部処理
//=========================================================
void Title::SetButtonFunctions()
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

	// チュートリアルボタン（シーンに設定されている場合のみ）
	if (auto tutorialButton = m_tutorialButton.GetComponent())
	{
		tutorialButton->SetDecideFunction(
			[this]() {
				if (auto sound = m_sound.GetRefComponent())
				{
					sound->Stop(kTitleBgmName);
				}

				auto tutorialScene = m_tutorialScene.GetAsset();
				if (!tutorialScene) return;

				KdFramework::GetInstance().SceneTransitionReservation(tutorialScene->guid.c_str());
			}
		);
	}

	auto startButton = m_startButton.GetComponent();
	if (startButton)
	{
		startButton->SetDecideFunction(
			[this]() {
				auto scene = KdFramework::GetInstance().GetScene();
				if (!scene) return;

				const std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(scene->GetSceneGuid());

				// Result シーンなら画面中央、通常シーンならデフォルト位置に配置
				if (path.find(kResultSceneFileName) != std::string::npos)
				{
					if (auto sound = m_sound.GetRefComponent())
					{
						sound->Stop(kResultBgmName);
					}
				}
				else
				{
					if (auto sound = m_sound.GetRefComponent())
					{
						sound->Stop(kTitleBgmName);
					}
				}

				auto gameScene = m_gameScene.GetAsset();
				if (!gameScene) return;



				KdFramework::GetInstance().SceneTransitionReservation(gameScene->guid.c_str());
			}
		);
	}
}
void Title::RefreshScore()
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

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Title::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_startButton.Editor_ImGui(u8"GameStartボタン");
	m_exitButton.Editor_ImGui(u8"Exitボタン");
	m_gameScene.Editor_ImGui(u8"GameSceneボタン");
	m_tutorialButton.Editor_ImGui(u8"Tutorialボタン");
	m_tutorialScene.Editor_ImGui(u8"TutorialScene");
	m_sound.Editor_ImGui(u8"サウンド");
}

void Title::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_startButton.Deserialize("m_start", jsonData);
	m_exitButton.Deserialize("m_exit", jsonData);
	m_gameScene.Deserialize("m_gameScene", jsonData);
	m_tutorialButton.Deserialize("m_tutorial", jsonData);
	m_tutorialScene.Deserialize("m_tutorialScene", jsonData);
	m_sound.Deserialize("m_Sound", jsonData);
}

void Title::PostDeserialize()
{
	m_startButton.Link();
	m_exitButton.Link();
	m_gameScene.Link();
	m_tutorialButton.Link();
	m_tutorialScene.Link();
	m_sound.Link();
}

void Title::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_startButton.Serialize("m_start", outJson);
	m_exitButton.Serialize("m_exit", outJson);
	m_gameScene.Serialize("m_gameScene", outJson);
	m_tutorialButton.Serialize("m_tutorial", outJson);
	m_tutorialScene.Serialize("m_tutorialScene", outJson);
	m_sound.Serialize("m_Sound", outJson);
}