#include "KdFramework.h"
#include "Gauge.h"

SetClassAssembly(Gauge, "Component/Script/UI");

//=========================================================
// ライフサイクルイベント
//=========================================================
void Gauge::Awake()
{
	KdComponent::Awake();
}

void Gauge::Start()
{
	KdComponent::Start();
	m_fillRatio = 0.0f;
}

void Gauge::Update()
{
	KdComponent::Update();
}

void Gauge::LateUpdate()
{
	KdComponent::LateUpdate();

	// ゲージが空かつ常時表示でない場合は非表示、それ以外は表示
	const bool isEnabled = (m_fillRatio > 0.0f || m_isShow);

	if (auto flameObject = m_fillFlame.GetGameObject())
	{
		flameObject->SetEnable(isEnabled);
	}
	if (auto gaugeObject = m_fillGauge.GetGameObject())
	{
		gaugeObject->SetEnable(isEnabled);
	}
}

//=========================================================
// 公開制御・情報取得API
//=========================================================
void Gauge::SetValue(float value)
{
	value = std::clamp(value, 0.0f, m_currentMaxValue);
	m_fillRatio = (m_maxValue > 0.0f) ? (value / m_maxValue) : 0.0f;
	SetPar(m_fillRatio);
}

void Gauge::SetMax(float max)
{
	m_maxValue = std::max(0.0f, max);
	m_currentMaxValue = std::clamp(m_currentMaxValue, 0.0f, m_maxValue);
	UpdateFrameScale();
	SetPar(m_fillRatio);
}

void Gauge::SetCurrentMax(float currentMax)
{
	m_currentMaxValue = std::clamp(currentMax, 0.0f, m_maxValue);
	UpdateFrameScale();
	SetPar(m_fillRatio);
}

void Gauge::SetPar(float par)
{
	m_fillRatio = std::clamp(par, 0.0f, 1.0f);

	if (auto gaugeObject = m_fillGauge.GetGameObject())
	{
		if (auto transform = gaugeObject->GetTransform())
		{
			KdVector3 scale = transform->GetLocalScale();
			scale.x = m_fillRatio;
			transform->SetScale(scale);
		}
	}
}

//=========================================================
// 内部処理
//=========================================================
void Gauge::UpdateFrameScale()
{
	if (m_maxValue <= 0.0f || m_currentMaxValue <= kFrameScaleMinCurrentMax) return;

	auto flameObject = m_fillFlame.GetGameObject();
	if (!flameObject) return;

	auto transform = flameObject->GetTransform();
	if (!transform) return;

	const float ratio = m_currentMaxValue / m_maxValue;
	KdVector3 scale = transform->GetLocalScale();

	if (m_baseFrameScaleX <= 0.0f)
	{
		m_baseFrameScaleX = scale.x;
	}

	scale.x = m_baseFrameScaleX * ratio;
	transform->SetLocalScale(scale);
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Gauge::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_fillGauge.Editor_ImGui("Fill Gauge");
	m_fillFlame.Editor_ImGui("Fill Flame");

	if (ImGui::DragFloat(u8"最大値", &m_maxValue, 1.0f, 0.0f, 9999.0f))
	{
		SetMax(m_maxValue);
	}
	if (ImGui::DragFloat(u8"現在の最大値", &m_currentMaxValue, 1.0f, 0.0f, m_maxValue))
	{
		SetCurrentMax(m_currentMaxValue);
	}
	if (ImGui::DragFloat(u8"Par", &m_fillRatio, 0.01f, 0.0f, m_maxValue))
	{
		SetValue(m_fillRatio);
	}

	ImGui::Checkbox(u8"常時表示", &m_isShow);
	ImGui::Text(u8"基準フレームサイズX: %.2f", m_baseFrameScaleX);
}

void Gauge::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_fillGauge.Deserialize("m_fillGauge", jsonData);
	m_fillFlame.Deserialize("m_fillFlame", jsonData);

	if (jsonData.contains("m_par"))        m_fillRatio       = jsonData["m_par"];
	if (jsonData.contains("m_parMax"))     m_maxValue        = jsonData["m_parMax"];
	if (jsonData.contains("m_parCurrent")) m_currentMaxValue = jsonData["m_parCurrent"];
}

void Gauge::PostDeserialize()
{
	m_fillGauge.Link();
	m_fillFlame.Link();
}

void Gauge::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_fillGauge.Serialize("m_fillGauge", outJson);
	m_fillFlame.Serialize("m_fillFlame", outJson);

	outJson["m_par"]        = m_fillRatio;
	outJson["m_parMax"]     = m_maxValue;
	outJson["m_parCurrent"] = m_currentMaxValue;
}
