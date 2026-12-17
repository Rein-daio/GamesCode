#pragma once
#include "KdAssetManager.h"

//=====================================================
// アセット参照クラス (GUIDベース)
//=====================================================
class KdRefAsset
{
public:
	KdRefAsset(const std::string& typeFilter = "") : m_typeFilter(typeFilter) {}
	virtual ~KdRefAsset() {}

	// シリアライズ / デシリアライズ
	void Serialize(const std::string& dataName, nlohmann::json& outJson) const
	{
		nlohmann::json ref;
		ref["TargetAssetGuid"] = m_targetGuid;
		outJson[dataName] = ref;
	}

	void Deserialize(const std::string& dataName, const nlohmann::json& jsonObj)
	{
		if (!jsonObj.contains(dataName)) { return; }

		nlohmann::json ref = jsonObj[dataName];
		if (ref.contains("TargetAssetGuid"))
		{
			m_targetGuid = ref["TargetAssetGuid"];
		}
	}

	// 実際のポインタ（プロパティ）に繋ぎ直す
	void Link()
	{
		m_asset = KdAssetManager::GetInstance().GetAssetProperty(m_targetGuid);
	}

	// エディタUI
	void Editor_ImGui(const std::string& label = "")
	{
		ImGui::PushID(this);

		// ラベルが空なら型フィルタを表示名にする
		std::string displayLabel = label;
		if (displayLabel.empty())
		{
			displayLabel = m_typeFilter.empty() ? "Asset" : m_typeFilter;
		}

		std::string assetName = m_asset ? m_asset->FileName : "None";

		ImGui::Text("%s: %s", displayLabel.c_str(), assetName.c_str());
		ImGui::SameLine();

		if (ImGui::Button(u8"選択..."))
		{
			ImGui::OpenPopup("AssetPicker");
		}

		ImGui::SameLine();
		if (ImGui::Button(u8"選択中"))
		{
			auto* selected = KdAssetManager::GetInstance().GetSelectedAsset();
			if (selected)
			{
				// 型チェック
				if (m_typeFilter.empty() || m_typeFilter == "All" || selected->Type == m_typeFilter)
				{
					m_targetGuid = selected->guid;
					m_asset = selected;
				}
				else
				{
					// 型が違う場合はログを出すなどしても良い
				}
			}
		}

		ImGui::SameLine();
		if (ImGui::Button(u8"×"))
		{
			m_targetGuid = "";
			m_asset = nullptr;
		}

		// ツールチップでパスを表示
		if (m_asset && ImGui::IsItemHovered())
		{
			ImGui::SetTooltip("%s", m_asset->FilePath.c_str());
		}

		// アセット選択ポップアップ
		if (ImGui::BeginPopup("AssetPicker"))
		{
			std::vector<const KdAssetManager::AssetProperty*> assets = KdAssetManager::GetInstance().GetAssetsByType(m_typeFilter);

			if (assets.empty())
			{
				ImGui::TextDisabled(u8"(対象のアセットが見つかりません)");
			}
			else
			{
				for (auto* prop : assets)
				{
					ImGui::PushID(prop);
					if (ImGui::Selectable(prop->FileName.c_str()))
					{
						m_targetGuid = prop->guid;
						m_asset = prop;
					}
					if (ImGui::IsItemHovered())
					{
						ImGui::SetTooltip("%s", prop->FilePath.c_str());
					}
					ImGui::PopID();
				}
			}

			ImGui::EndPopup();
		}

		ImGui::PopID();
	}

	// アセット情報の取得
	const KdAssetManager::AssetProperty* GetAsset() const { return m_asset; }
	
	// 便利機能：ファイルパスを直接取得
	const std::string& GetFilePath() const 
	{
		static std::string empty = "";
		return m_asset ? m_asset->FilePath : empty; 
	}

protected:
	std::string m_targetGuid = "";
	std::string m_typeFilter = "";
	const KdAssetManager::AssetProperty* m_asset = nullptr;
};

//-----------------------------------------------------
// 型安全のための専用クラス群
//-----------------------------------------------------

// Prefab専用
class KdRefPrefab : public KdRefAsset
{
public:
	KdRefPrefab() : KdRefAsset("Prefab") {}
};

// Texture専用
class KdRefTexture : public KdRefAsset
{
public:
	KdRefTexture() : KdRefAsset("Texture") {}
};

// Model専用
class KdRefModel : public KdRefAsset
{
public:
	KdRefModel() : KdRefAsset("Model") {}
};

// Animation専用
class KdRefAnimation : public KdRefAsset
{
public:
	KdRefAnimation() : KdRefAsset("Animation") {}
};

// Font専用
class KdRefFont : public KdRefAsset
{
public:
	KdRefFont() : KdRefAsset("Font") {}
};

// Scene専用
class KdRefScene : public KdRefAsset
{
public:
	KdRefScene() : KdRefAsset("Scene") {}
};
