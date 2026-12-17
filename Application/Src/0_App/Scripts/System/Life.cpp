#include "KdFramework.h"
#include "Life.h"

SetClassAssembly(Life, "Component/Script/System");

//=========================================================
// ライフサイクルイベント
//=========================================================
void Life::Awake()
{
	KdComponent::Awake();
}

void Life::Start()
{
	KdComponent::Start();
}

void Life::Update()
{
	KdComponent::Update();
}

void Life::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Life::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_resultText.Editor_ImGui(u8"リザルトテキスト");
	m_resultPanel.Editor_ImGui(u8"リザルトパネル");
}

void Life::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_resultText.Deserialize("m_resultText", jsonData);
	m_resultPanel.Deserialize("m_resultPanel", jsonData);
}

void Life::PostDeserialize()
{
	m_resultText.Link();
	m_resultPanel.Link();
}

void Life::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_resultText.Serialize("m_resultText", outJson);
	m_resultPanel.Serialize("m_resultPanel", outJson);
}
