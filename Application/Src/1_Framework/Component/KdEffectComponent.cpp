#include "KdEffectComponent.h"

#include "KdFramework.h"
#include "Editor/KdEditorData.h"
#include "2_CoreSystem/ResourceManager/KdAssetManager.h"

SetClassAssembly(KdEffectComponent, "Component");

void KdEffectComponent::Awake()
{
	if(m_polygon == nullptr)
	{
		m_polygon = std::make_shared<KdPolygon>();
		m_polygon->Initialize();
	}

	if (m_material == nullptr)
	{
		auto shader = KdShaderManager::GetInstance().GetShader("Unlit");
		if (shader) { m_material = shader->CreateMaterial(); }
	}
}

void KdEffectComponent::Update()
{
}

void KdEffectComponent::PreDraw()
{
	if (IsEnable() == false) { return; }
	if (m_isStarted == false) { return; }


	// 描画対象として登録
	KdFramework::GetInstance().m_renderingData.m_currentScreenData->m_drawList.push_back(this);
}

void KdEffectComponent::Draw(bool opaque, KdShader::PassTags passTag)
{
	if (m_polygon == nullptr) { return; } //描画するものが無いなら帰る
	if (opaque == true) { return; } // 不透明描画の時は帰る
	if (passTag == KdShader::PassTags::ShadowCaster) { return; } // 影の描画はしない


	auto& sm = KdShaderManager::GetInstance(); // シェーダー管理

	KdMatrix mW = GetGameObject()->GetTransform()->GetWorldMatrix();
	GRAPHICSDATA.m_cbPerDraw->EditCB().mW = mW;
	GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

	m_polygon->Draw(m_material.get());
}

void KdEffectComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	if (m_material)
	{
		if (ImGui::TreeNodeEx("Material", ImGuiTreeNodeFlags_DefaultOpen))
		{

			// Shaderのパラメータ設定
			m_material->Editor_ImGui();

			ImGui::TreePop();
		}
	}
}

