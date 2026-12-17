#pragma once

#include "KdComponent.h"
#include "../KdScene.h"
#include "../KdFramework.h"
#include <typeinfo>

//=====================================================
//
// コンポーネント参照用テンプレート
//
//=====================================================

template<class T>
class KdRefComponent
{
public:
	KdRefComponent() = default;

	// 取得
	std::shared_ptr<T> GetRefComponent()
	{
		if(m_refComponent.expired() == true){return nullptr;}
		return m_refComponent.lock();
	}
	// KdRefComponent.h に追加
	void SetComponent(const std::shared_ptr<T>& comp)
	{
		m_refComponent = comp;
		if (comp)
		{
			m_targetGuid = comp->GetGuid();
		}
	}
	// シリアライズ (1行で記述可能版)
	void Serialize(const std::string& dataName, nlohmann::json& outJson) const
	{
		nlohmann::json data;
		data["TargetGuid"] = m_targetGuid.ToString();
		outJson[dataName] = data;
	}

	void Deserialize(const std::string& dataName, const nlohmann::json& jsonObj)
	{
		if (jsonObj.contains(dataName))
		{
			const nlohmann::json& data = jsonObj[dataName];
			std::string guidStr;
			KdJsonUtility::GetValue(data, "TargetGuid", &guidStr);
			m_targetGuid.FromString(guidStr);
		}
	}

	// 互換性および内部用
	void Serialize(nlohmann::json& outJson) const
	{
		outJson["TargetGuid"] = m_targetGuid.ToString();
	}

	void Deserialize(const nlohmann::json& jsonObj)
	{
		std::string guidStr;
		KdJsonUtility::GetValue(jsonObj, "TargetGuid", &guidStr);
		m_targetGuid.FromString(guidStr);
	}

	// 事後リンク
	void Link(KdScene* scene = nullptr)
	{
		if (scene == nullptr)
		{
			auto spScene = KdFramework::GetInstance().GetScene();
			if (spScene) { scene = spScene.get(); }
		}

		if (scene == nullptr) return;

		// GUIDからコンポーネントを検索
		KdComponent* target = scene->FindComponent(m_targetGuid.ToString());
		if (target)
		{
			// 型チェックとキャスト
			auto spTarget = target->shared_from_this();
			m_refComponent = std::dynamic_pointer_cast<T>(spTarget);
		}
		else
		{
			m_refComponent.reset();
		}
	}

	// 参照取得
	std::shared_ptr<T> GetComponent() { return m_refComponent.lock(); }

	// エディタUI
	void Editor_ImGui(const std::string& label = "")
	{
		ImGui::PushID(this);

		// ラベルが空なら型名を自動設定
		std::string displayLabel = label;
		if (displayLabel.empty())
		{
			displayLabel = typeid(T).name();
			// "class " や "struct " を削除して見やすくする
			if (displayLabel.find("class ") == 0) displayLabel.erase(0, 6);
			if (displayLabel.find("struct ") == 0) displayLabel.erase(0, 7);
		}
		auto target = m_refComponent.lock();
		std::string name = target ? target->GetGameObjectRaw()->GetName() + " (" + target->GetClassName() + ")" : "None";

		ImGui::Text("%s: %s", displayLabel.c_str(), name.c_str());
		ImGui::SameLine();

		if (ImGui::Button(u8"選択..."))
		{
			ImGui::OpenPopup("RefComponentPicker");
		}

		// 選択ポップアップ
		if (ImGui::BeginPopup("RefComponentPicker"))
		{
			auto scene = KdFramework::GetInstance().GetScene();

			if (scene)
			{
				auto& objects = scene->GetCollectedObjects();
				for (auto* obj : objects)
				{
					if (obj == nullptr) continue;
					
					// オブジェクト内の指定型コンポーネントを取得(存在しなければnull)
					auto comp = obj->GetComponent<T>();
					if (comp == nullptr) continue;

					// オブジェクト名やコンポーネント名が同じでもIDが被らないようにアドレスを付与
					char selectableLabel[256];
					snprintf(selectableLabel, sizeof(selectableLabel), "%s (%s)##%p", obj->GetName().c_str(), comp->GetClassName().c_str(), comp.get());

					if (ImGui::Selectable(selectableLabel))
					{
						m_refComponent = comp;
						m_targetGuid = comp->GetGuid();
					}
				}
			}
			ImGui::EndPopup();
		}

		ImGui::PopID();
	}

private:
	KdGuid                      m_targetGuid;
	std::weak_ptr<T>            m_refComponent;
};
