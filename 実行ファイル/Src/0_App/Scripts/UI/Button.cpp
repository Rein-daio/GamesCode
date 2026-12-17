#include "KdFramework.h"
#include "Button.h"
#include "Component/KdSoundComponent.h"
#include "Component/UI/KdSpriteImage.h"

SetClassAssembly(Button, "Component/Script/UI");

namespace
{
	constexpr float kBlinkPeriod = 0.2f; // 決定演出中の点滅周期（秒）
	constexpr float kBlinkOnDuration = 0.1f; // 点滅周期のうち点灯している時間（秒）

	const char* const kDecideSoundName = "Push"; // 決定時に再生するSE名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Button::Awake()
{
	KdComponent::Awake();
}

void Button::Start()
{
	KdComponent::Start();
}

void Button::Update()
{
	KdComponent::Update();

	UpdateDecideTimer();

	// エディタモードでない場合のみマウス判定を更新
	if (!KdEditorData::GetInstance().m_editorMode)
	{
		UpdateMouse();
	}

	UpdateButtonVisual();
}

void Button::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 内部処理
//=========================================================
void Button::UpdateDecideTimer()
{
	if (m_state != State::Decide) return;

	// 決定演出中タイマーの減算と完了時コールバック実行
	m_decideTimer -= KdTime::GetInstance().GetDeltaTime();
	if (m_decideTimer <= 0.0f)
	{
		m_state = State::Off;
		m_decideTimer = 0.0f;
		if (m_decideFunction)
		{
			m_decideFunction();
		}
	}
}

void Button::UpdateButtonVisual()
{
	bool showOn = false;

	if (m_state == State::On)
	{
		showOn = true;
	}
	// 決定演出中は高速点滅（周期の前半のみ点灯）
	else if (m_state == State::Decide && m_decideTimer > 0.0f)
	{
		showOn = (fmodf(m_decideTimer, kBlinkPeriod) < kBlinkOnDuration);
	}

	if (auto onObject = m_onButtonObject.GetGameObject())
	{
		onObject->SetEnable(showOn);
	}
	if (auto offObject = m_offButtonObject.GetGameObject())
	{
		offObject->SetEnable(!showOn);
	}
}

void Button::UpdateMouse()
{
	auto offObject = m_offButtonObject.GetGameObject();
	if (!offObject) return;

	auto sprite = offObject->GetComponent<KdSpriteImage>();
	if (!sprite) return;

	const auto rect = sprite->GetRect();
	auto& input = KdInput::GetInstance();
	const auto& tracker = input.GetMouseTracker();
	const KdVector2 mousePosition = KdFramework::GetInstance().GetGameMousePos();

	const bool isHovered = rect.Contains(static_cast<long>(mousePosition.x), static_cast<long>(mousePosition.y));

	if (isHovered)
	{
		// 左クリックで決定
		if (tracker.leftButton == DirectX::Mouse::ButtonStateTracker::PRESSED)
		{
			m_clicked = true;
			m_state = State::Decide;
			m_decideTimer = m_decideDuration;

			if (auto sound = m_onButtonSound.GetComponent())
			{
				if (!sound->IsPlaying(kDecideSoundName))
				{
					sound->Play(kDecideSoundName, false);
				}
			}
		}
		// ホバー継続中
		else if (m_decideTimer <= 0.0f && m_state != State::Decide)
		{
			m_state = State::On;
		}
	}
	else
	{
		if (m_state != State::Decide)
		{
			m_state = State::Off;
		}
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Button::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_onButtonObject.Editor_ImGui("m_on");
	m_offButtonObject.Editor_ImGui("m_off");
	m_onButtonSound.Editor_ImGui("m_onButtonSound");
}

void Button::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_onButtonObject.Deserialize("m_on", jsonData);
	m_offButtonObject.Deserialize("m_off", jsonData);
	m_onButtonSound.Deserialize("m_onButtonSound", jsonData);
}

void Button::PostDeserialize()
{
	m_onButtonObject.Link();
	m_offButtonObject.Link();
	m_onButtonSound.Link();
}

void Button::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_onButtonObject.Serialize("m_on", outJson);
	m_offButtonObject.Serialize("m_off", outJson);
	m_onButtonSound.Serialize("m_onButtonSound", outJson);
}