#include "KdComponent.h"

#include "KdFramework.h"

std::shared_ptr<KdGameObject> KdComponent::GetGameObject() const
{
	if (m_pGameObject == nullptr)return nullptr;
	return m_pGameObject->ToSharedPtr<KdGameObject>(m_pGameObject);
}

void KdComponent::Editor_ImGui()
{
	// 非表示フラグが付いていたら無視
	if(m_hideInspector == true){return;}

	// 有効/無効
	ImGui::Checkbox("Enable", &m_enable);
}

