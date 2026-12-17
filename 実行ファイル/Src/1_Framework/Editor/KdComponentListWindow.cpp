#include "KdComponentListWindow.h"
#include "../KdFramework.h"
#include "KdEditorData.h"

KdComponentListWindow::KdComponentListWindow()
{
	m_windowName = "Component List";
	m_enable = false; // デフォルトは非表示
}

KdComponentListWindow::~KdComponentListWindow()
{
}

bool KdComponentListWindow::IsComponentVisible(const std::string& className) const
{
	auto it = m_compVisibility.find(className);
	if (it != m_compVisibility.end())
	{
		return it->second;
	}
	return true; // デフォルトは表示
}

void KdComponentListWindow::Serialize(nlohmann::json& outJson) const
{
	KdEditorWindowBase::Serialize(outJson);
	
	nlohmann::json visJson;
	for (const auto& pair : m_compVisibility)
	{
		visJson[pair.first] = pair.second;
	}
	outJson["Visibility"] = visJson;
}

void KdComponentListWindow::Deserialize(const nlohmann::json& jsonData)
{
	KdEditorWindowBase::Deserialize(jsonData);
	
	if (jsonData.contains("Visibility"))
	{
		auto& visJson = jsonData["Visibility"];
		for (auto& item : visJson.items())
		{
			m_compVisibility[item.key()] = item.value().get<bool>();
		}
	}
}

void KdComponentListWindow::DrawImGui()
{
	if (!m_enable) return;

	if (ImGui::Begin(m_windowName.c_str(), &m_enable))
	{
		ImGui::InputText(u8"検索", m_searchBuffer, sizeof(m_searchBuffer));
		std::string searchWord = m_searchBuffer;

		// 大文字小文字を区別しない検索用のラムダ
		auto toLower = [](std::string s) {
			std::transform(s.begin(), s.end(), s.begin(),
				[](unsigned char c){ return std::tolower(c); });
			return s;
		};
		std::string searchWordLower = toLower(searchWord);

		ImGui::Separator();
		ImGui::Text(u8"追加メニューに表示するコンポーネントを選択");
		ImGui::Separator();

		const auto& assemblies = KdClassAssembly::GetAssemblies();

		struct ComponentNode {
			std::map<std::string, ComponentNode> subNodes;
			std::vector<std::string> classNames;
		};
		ComponentNode root;

		bool anySelected = false;

		// ツリーの構築
		for (auto&& n : assemblies)
		{
			// "Component" または "Component/..." のみが対象
			if (n.second.Tag == "Component" || n.second.Tag.find("Component/") == 0)
			{
				std::string className = n.first;

				// マップに存在しない場合はデフォルト(true)を追加
				if (m_compVisibility.find(className) == m_compVisibility.end())
				{
					m_compVisibility[className] = true;
				}

				// 検索フィルタリング
				bool matchFound = searchWordLower.empty();
				if (!matchFound)
				{
					if (toLower(className).find(searchWordLower) != std::string::npos)
					{
						matchFound = true;
					}
				}

				if (!matchFound) continue;

				if (m_compVisibility[className])
				{
					anySelected = true;
				}

				// "Component/" 以降を分割
				std::string remaining = (n.second.Tag == "Component") ? "" : n.second.Tag.substr(10);
				ComponentNode* current = &root;
				
				if (!remaining.empty())
				{
					size_t start = 0;
					size_t end = remaining.find('/');
					while (end != std::string::npos)
					{
						std::string folder = remaining.substr(start, end - start);
						current = &current->subNodes[folder];
						start = end + 1;
						end = remaining.find('/', start);
					}
					std::string folder = remaining.substr(start);
					if (!folder.empty()) {
						current = &current->subNodes[folder];
					}
				}
				
				current->classNames.push_back(className);
			}
		}

		if (anySelected)
		{
			if (ImGui::Button(u8"全て非選択"))
			{
				for (auto& pair : m_compVisibility)
				{
					pair.second = false;
				}
			}
		}
		else
		{
			if (ImGui::Button(u8"全て選択"))
			{
				for (auto& pair : m_compVisibility)
				{
					pair.second = true;
				}
			}
		}
		ImGui::Separator();

		// ツリーの描画 (再帰ラムダ)
		std::function<void(const std::string&, const ComponentNode&)> drawNode = [&](const std::string& nodeName, const ComponentNode& node) {
			
			bool isRoot = nodeName.empty();
			bool nodeOpen = isRoot;

			if (!isRoot)
			{
				nodeOpen = ImGui::TreeNodeEx(nodeName.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
			}

			if (nodeOpen)
			{
				// サブフォルダを描画
				for (const auto& sub : node.subNodes)
				{
					drawNode(sub.first, sub.second);
				}

				// コンポーネントを描画
				for (const auto& className : node.classNames)
				{
					bool isVisible = m_compVisibility[className];
					
					// ImGuiのラベルが被らないようにクラス名を使用
					if (ImGui::Checkbox(className.c_str(), &isVisible))
					{
						m_compVisibility[className] = isVisible;
					}
				}

				if (!isRoot)
				{
					ImGui::TreePop();
				}
			}
		};

		// 描画開始
		drawNode("", root);
	}
	ImGui::End();
}
