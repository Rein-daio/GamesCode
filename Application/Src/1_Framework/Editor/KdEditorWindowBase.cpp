#include "KdFramework.h"
#include "KdEditorData.h"
#include "KdEditorWindowBase.h"


void KdEditorWindowBase::DrawImGui()
{
	
}

bool KdEditorWindowBase::OpenImGuiWindow()
{
	return false;
}

void KdInspectorWindow::DrawImGui()
{
	if (!m_enable) return;
	if (ImGui::Begin(m_windowName.c_str(), &m_enable))
	{
	{
		// ----------------------------------------------------
		// インスペクタ表示ターゲットの更新判定
		// ロック中、またはSpaceキー押下中は更新しない
		// ----------------------------------------------------
		if (!KdEditorData::GetInstance().m_isInspectorLocked && !ImGui::IsKeyDown(ImGuiKey_Space))
		{
			KdEditorData::GetInstance().m_inspectorTarget = KdEditorData::GetInstance().SelectObj;
		}

		// ----------------------------------------------------
		// インスペクタ・ロック設定
		// ----------------------------------------------------
		bool isLocked = KdEditorData::GetInstance().m_isInspectorLocked;
		if (isLocked) {
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f)); // ロック中は赤っぽく
		}
		ImGui::Checkbox(u8"Lock Inspector", &KdEditorData::GetInstance().m_isInspectorLocked);
		if (isLocked) {
			ImGui::PopStyleColor();
		}

		ImGui::Separator();

		auto nowSelectedObj = KdEditorData::GetInstance().m_inspectorTarget.lock();
		if (nowSelectedObj != nullptr)
		{
			nowSelectedObj->Editor_ImGui();

			ImGui::Separator();

			if (ImGui::Button(u8"コンポーネント追加"))
			{
				ImGui::OpenPopup("AddComponentPopup");
			}
			if (ImGui::BeginPopup("AddComponentPopup"))
			{
				struct ComponentNode {
					std::map<std::string, ComponentNode> subNodes;
					std::vector<std::string> names;
				};

				ComponentNode root;

				for (auto&& n : KdClassAssembly::GetAssemblies())
				{
					// "Component" または "Component/..." で始まるタグを対象にする
					if (n.second.Tag == "Component" || n.second.Tag.find("Component/") == 0)
					{
						// "Component/" 以降を分割
						std::string remaining = (n.second.Tag == "Component") ? "" : n.second.Tag.substr(10);
						
						ComponentNode* current = &root;
						if (!remaining.empty())
						{
							// "/" で分割して階層を下る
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
							current = &current->subNodes[folder];
						}
						// 最後にクラス名を追加
						current->names.push_back(n.first);
					}
				}

				// スクリプトが一つもない場合でも「新規作成」を選べるように、Scriptノードを必ず作成する
				root.subNodes["Script"];

				// 再帰的に描画するラムダ
				std::function<void(const ComponentNode&, const std::string&)> drawNode = [&](const ComponentNode& node, const std::string& nodeName)
				{
					// 直下のコンポーネントを先に描画
					for (auto& name : node.names)
					{
						if (ImGui::Selectable(name.c_str()))
						{
							nowSelectedObj->AddComponent(name);
						}
					}
					
					// Script階層にのみ新規作成を追加
					if (nodeName == "Script")
					{
						ImGui::Separator();
						if (ImGui::Selectable(u8"新規作成..."))
						{
							KdEditorData::GetInstance().m_isOpenCreateScriptPopup = true;
						}
					}

					// サブメニューを描画
					for (auto& sub : node.subNodes)
					{
						if (ImGui::BeginMenu(sub.first.c_str()))
						{
							drawNode(sub.second, sub.first);
							ImGui::EndMenu();
						}
					}
				};

				drawNode(root, "");

				ImGui::EndPopup();
			}

			if (KdEditorData::GetInstance().m_isOpenCreateScriptPopup)
			{
				ImGui::OpenPopup("Create New Script");
				KdEditorData::GetInstance().m_isOpenCreateScriptPopup = false;
			}

			if (ImGui::BeginPopupModal("Create New Script", NULL, ImGuiWindowFlags_AlwaysAutoResize))
			{
				static char buf[128] = "";
				ImGui::InputText(u8"クラス名", buf, sizeof(buf));
				if (ImGui::Button("Create", ImVec2(120, 0))) {
					if (strlen(buf) > 0)
					{
						KdEditorData::CreateNewScript(buf, nowSelectedObj);
						ImGui::CloseCurrentPopup();
						buf[0] = '\0'; // clear
					}
				}
				ImGui::SetItemDefaultFocus();
				ImGui::SameLine();
				if (ImGui::Button("Cancel", ImVec2(120, 0))) {
					ImGui::CloseCurrentPopup();
					buf[0] = '\0'; // clear
				}
				ImGui::EndPopup();
			}

		}

	}

	}
	ImGui::End();
}

void KdHierarchyWindow::DrawImGui()
{
	if (!m_enable) return;
	if (ImGui::Begin(m_windowName.c_str(), &m_enable))
	{
		KdFramework::GetInstance().GetScene()->Editor_ImGui();
	}
	ImGui::End();
}

void KdEditorWindowBase::Serialize(nlohmann::json& outJson) const
{
	outJson["Enable"] = m_enable;
}

void KdEditorWindowBase::Deserialize(const nlohmann::json& jsonData)
{
	if (jsonData.contains("Enable"))
	{
		m_enable = jsonData["Enable"];
	}
}

void KdRenderSettingsWindow::DrawImGui()
{
	if (!m_enable) return;
	if (ImGui::Begin(m_windowName.c_str(), &m_enable))
	{
		KdRenderSettings::GetInstance().Editor_ImGui();

		if (ImGui::CollapsingHeader("Shadow Map Debug"))
		{
			auto targetScreenData = KdFramework::GetInstance().m_renderingData.m_currentScreenData;
			if (!targetScreenData) targetScreenData = KdEditorData::GetInstance().m_screenData;

			if (targetScreenData)
			{
				ImGui::Text("CSM Settings");
				ImGui::SliderInt("Cascade Count", &targetScreenData->m_csmCount, 1, 3);
				ImGui::DragFloat("Split 1 (Near)", &targetScreenData->m_csmSplits[1], 0.1f, targetScreenData->m_csmSplits[0], targetScreenData->m_csmSplits[2]);
				ImGui::DragFloat("Split 2 (Mid)", &targetScreenData->m_csmSplits[2], 0.1f, targetScreenData->m_csmSplits[1], targetScreenData->m_csmSplits[3]);
				ImGui::DragFloat("Split 3 (Far)", &targetScreenData->m_csmSplits[3], 1.0f, targetScreenData->m_csmSplits[2], 2000.0f);

				ImGui::Separator();

				auto shadowMap = targetScreenData->GetDirLightShadowMapTex();
				if (shadowMap)
				{
					const auto& srvArray = shadowMap->GetSRViewArray();
					float windowWidth = ImGui::GetContentRegionAvail().x;
					int count = (int)srvArray.size();
					float spacing = ImGui::GetStyle().ItemSpacing.x;
					float imgSize = (windowWidth - spacing * (count - 1)) / count;

					for (size_t i = 0; i < srvArray.size(); ++i)
					{
						if (i > 0) ImGui::SameLine();
						ImGui::BeginGroup();
						ImGui::Text("Cascade %d", (int)i);
						ImGui::Image((ImTextureID)srvArray[i].Get(), { imgSize, imgSize });
						ImGui::EndGroup();
					}
				}
			}
		}
	}
	ImGui::End();
}

void KdAssetManagerWindow::DrawImGui()
{
	if (!m_enable) return;
	if (ImGui::Begin(m_windowName.c_str(), &m_enable))
	{
		KdAssetManager::GetInstance().Editor_ImGui();
	}
	ImGui::End();
}

void KdLogWindowWrapper::DrawImGui()
{
	if (!m_enable) return;
	KdEditorData::GetInstance().m_logWindow.ImGuiUpdate(m_windowName.c_str(), &m_enable);
}