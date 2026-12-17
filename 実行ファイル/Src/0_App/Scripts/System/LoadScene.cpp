#include "KdFramework.h"
#include "LoadScene.h"

SetClassAssembly(LoadScene, "Component/Script/System");

//=========================================================
// ライフサイクルイベント
//=========================================================
void LoadScene::Awake()
{
	KdComponent::Awake();


}

void LoadScene::Start()
{
	KdComponent::Start();
	GetGameObject()->StartInit();
	auto prefabAsset = m_loadObject.GetAsset();
	if (prefabAsset)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		if (scene)
		{
			auto loadObject = scene->Instatiate(prefabAsset->guid);
			loadObject->SetSerializable(false);
			m_loadObjectInstance = loadObject.get();
			
		}
	}
	
}

void LoadScene::Update()
{
	KdComponent::Update();
}

void LoadScene::LateUpdate()
{
	KdComponent::LateUpdate();

	if (m_isLoadObjectInstantiated)
	{
		return;
	}

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// 全オブジェクトの初期化が完了したらロードオブジェクトを破棄
	if (scene->CheckAllObjectsInitialized())
	{
		m_isLoadObjectInstantiated = true;
		if (m_loadObjectInstance)
		{
			m_loadObjectInstance->Destroy();
			m_loadObjectInstance = nullptr;
			
		}
	}
	if (!GetGameObject()->IsInit())
	{
		GetGameObject()->EndInit();
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void LoadScene::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_loadObject.Editor_ImGui(u8"ロードセット");
}

void LoadScene::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_loadObject.Deserialize("LoadObject", jsonData);
}

void LoadScene::PostDeserialize()
{
	KdComponent::PostDeserialize();
	m_loadObject.Link();
}

void LoadScene::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_loadObject.Serialize("LoadObject", outJson);
}
