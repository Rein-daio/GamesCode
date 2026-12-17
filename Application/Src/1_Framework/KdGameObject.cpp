#include "KdGameObject.h"

#include "CoreSystem.h"
#include "KdFramework.h"

#include "Component/KdComponent.h"
#include "Component/KdTransformComponent.h"
#include "Component/KdScriptComponent.h"

#include "Editor/KdEditorData.h"
#include <unordered_map>
#include <functional>


void KdGameObject::Initialize(const std::string& name)
{
	m_name = name;

	// Transformがない場合は作成
	if (m_components.size() == 0)
	{
		AddComponent<KdTransformComponent>();
	}
}

std::shared_ptr<KdGameObject> KdGameObject::CreateFromFile(const std::string& filepath)
{
	std::ifstream ifs(filepath);
	if (!ifs)return nullptr;

	nlohmann::json serial;
	ifs >> serial;

	//---------------------------------------------------------
	// 内部参照の繋ぎ変え (GUIDリマップ)
	//---------------------------------------------------------
	std::unordered_map<std::string, std::string> guidMap;

	// シリアライズデータ内の "GameObject自身のGuid" と "各Componentの直下のGuid" のみを収集
// (Component内部のデータ、例えばAnimations配列内のGuidのようなアセット参照は対象外にする)
	std::function<void(nlohmann::json&)> collectGuids;
	collectGuids = [&](nlohmann::json& js)
		{
			if (!js.is_object()) { return; }

			// GameObject自身のGuid
			if (js.contains("Guid") && js["Guid"].is_string())
			{
				std::string oldGuid = js["Guid"];
				KdGuid newGuid;
				newGuid.NewGuid();
				guidMap[oldGuid] = newGuid.ToString();
			}

			// 直下の Components 配列 (各Componentのトップレベル Guid のみ収集。内部データには潜らない)
			if (js.contains("Components") && js["Components"].is_array())
			{
				for (auto& compJson : js["Components"])
				{
					if (!compJson.is_object()) { continue; }
					if (compJson.contains("Guid") && compJson["Guid"].is_string())
					{
						std::string oldGuid = compJson["Guid"];
						KdGuid newGuid;
						newGuid.NewGuid();
						guidMap[oldGuid] = newGuid.ToString();
					}
				}
			}

			// 子GameObjectは再帰的に同じルールで収集
			if (js.contains("Children") && js["Children"].is_array())
			{
				for (auto& childJson : js["Children"])
				{
					collectGuids(childJson);
				}
			}
		};
	collectGuids(serial);

	// ★ここが抜けている: guidMapを使って実際にJSON内の文字列を置換する
	std::function<void(nlohmann::json&)> remapGuids;
	remapGuids = [&](nlohmann::json& js)
		{
			if (js.is_object())
			{
				for (auto& [key, value] : js.items())
				{
					if (value.is_string())
					{
						auto it = guidMap.find(value.get<std::string>());
						if (it != guidMap.end())
						{
							value = it->second; // キー名を問わず一致すれば置換
						}
					}
					else if (value.is_object() || value.is_array())
					{
						remapGuids(value);
					}
				}
			}
			else if (js.is_array())
			{
				for (auto& elem : js)
				{
					remapGuids(elem);
				}
			}
		};
	remapGuids(serial);

	auto newObj = std::make_shared<KdGameObject>();
	newObj->Deserialize(serial); // ここでようやく新Guidが反映された状態で読み込まれる
	//newObj->CallPostDeserialize();  
	newObj->CallAwake();

	return newObj;
}

void KdGameObject::Collect(std::vector<KdGameObject*>& gameObjectList)
{
	// 無効時は対象外
	if (m_enable == false) return;

	// 処理対象に登録する
	gameObjectList.push_back(this);

	// 子も再帰で実行していく
	for (auto it = m_children.begin(); it != m_children.end(); )
	{
		// 削除フラグがON?
		if ((*it)->IsDestroy())
		{
			// リストから消す
			it = m_children.erase(it);
			continue;
		}

		// 登録
		(*it)->Collect(gameObjectList);

		// 次へ
		++it;
	}
}

std::shared_ptr<KdComponent> KdGameObject::AddComponent(const std::string& className, bool callAwake)
{
	// 作成
	auto component = KdClassAssembly::MakeShared<KdComponent>(className);

	if(component != nullptr)
	{
		AddComponent(component);

		if (callAwake)
		{
			if (component->CheckFuncFlag(KdComponent::FuncFlag_Awake))
			{
				component->Awake();
			}
		}
	}
	else
	{
		KdEditorData::GetInstance().m_logWindow.AddLog(u8"コンポーネントを付与することが出来ませんでした:%s %s", GetName().c_str(), className.c_str());
	}
	return component;
}

void KdGameObject::AddComponent(const std::shared_ptr<KdComponent>& comp)
{
	auto gObj = std::static_pointer_cast<KdGameObject>(shared_from_this());
	// 自分を持ち主としてセット
	comp->SetGameObject(gObj);
	// リストに追加
	m_components.push_back(comp);
}



void KdGameObject::SetParent(const std::shared_ptr<KdGameObject>& newParent, bool worldPositionStays, const std::shared_ptr<KdGameObject>& targetChild)
{
	// 現在のワールド行列
	KdMatrix mW = GetTransform()->GetWorldMatrix();

	// 親から脱退する前に、自分のshared_ptrを記憶
	std::shared_ptr<KdGameObject> spThis = ToSharedPtr(this);

	// 現在の親GameObjectから脱退する
	auto nowParent = GetParent();
	bool isMovingDown = false;
	if (nowParent)
	{
		// 検索
		auto it = std::find(nowParent->m_children.begin(), nowParent->m_children.end(), spThis);
		// 発見
		if (it != nowParent->m_children.end())
		{
			// 下方向への移動かチェック (同じ親の中で、移動元が移動先より前にあるか)
			if (nowParent == newParent && targetChild != nullptr)
			{
				for (auto nextIt = std::next(it); nextIt != nowParent->m_children.end(); ++nextIt)
				{
					if (*nextIt == targetChild)
					{
						isMovingDown = true;
						break;
					}
				}
			}

			// 削除
			nowParent->m_children.erase(it);
		}
	}

	// 親ポインタを変更
	m_parent = newParent;

	GetTransform()->SetChanged();

	// 新しい親の子として、自分を登録
	if (newParent)
	{
		// 挿入位置を探す
		if (targetChild)
		{
			auto it = std::find(newParent->m_children.begin(), newParent->m_children.end(), targetChild);
			if (it != newParent->m_children.end())
			{
				// 下方向への移動ならターゲットの後ろに、そうでなければターゲットの前に挿入
				if (isMovingDown)
				{
					newParent->m_children.insert(std::next(it), spThis);
				}
				else
				{
					newParent->m_children.insert(it, spThis);
				}
			}
			else
			{
				newParent->m_children.push_back(spThis);
			}
		}
		else
		{
			newParent->m_children.push_back(spThis);
		}

		// ワールド行列を維持する
		if (worldPositionStays)
		{
			GetTransform()->SetWorldMatrix(mW);
		}
	}
}

void KdGameObject::CallAwake()
{
	// 全コンポーネント
	for (auto&& comp : m_components)
	{
		// Awake呼び出し (フラグチェックを介さず仮想関数を直接呼ぶ)
		comp->Awake();
	}

	// 子
	for (auto&& child : m_children)
	{
		child->CallAwake();
	}
}

void KdGameObject::CallPostDeserialize()
{
	// 全コンポーネントの PostDeserialize
	for (auto&& comp : m_components)
	{
		// PostDeserialize呼び出し (フラグチェックを介さず仮想関数を直接呼ぶ)
		// ※Releaseビルドでのフラグ判定の不安定さを回避するため
		comp->PostDeserialize();
	}

	// 子も再帰で実行していく
	for (auto&& child : m_children)
	{
		child->CallPostDeserialize();
	}
}

void KdGameObject::Deserialize(const nlohmann::json& jsonObj)
{
	std::string strGuid;
	KdJsonUtility::GetValue(jsonObj, "Guid", &strGuid);
	m_guid.FromString(strGuid);

	KdJsonUtility::GetValue(jsonObj, "Enable", &m_enable);
	//KdJsonUtility::GetValue(jsonObj, "BackLoad", &m_isBackLoad);
	KdJsonUtility::GetValue(jsonObj, "Serializable", &m_isSerializable);
	KdJsonUtility::GetValue(jsonObj, "Name", &m_name);

	//-------------------------
	// 全コンポーネント
	//-------------------------
	m_components.clear();
	auto& compAry = jsonObj["Components"];
	for (auto&& compJson : compAry)
	{
		// クラス名からコンポーネント追加
		// Deserialize後にAwakeしたいので、ここではAwakeを呼ばない(false)
		auto comp = AddComponent(compJson["ClassName"].get<std::string>(), false);
		if (comp != nullptr)
		{
			// JSONデータから設定
			comp->Deserialize(compJson);
		}
	}

	//-------------------------
	// 全ての子
	//-------------------------
	m_children.clear();
	auto& childAry = jsonObj["Children"];
	for (auto&& childJson : childAry)
	{
		
		// 新規GameObjectを作成し、デシリアライズ
		std::shared_ptr<KdGameObject> newObj = std::make_shared<KdGameObject>();
		newObj->Deserialize(childJson);

		// 子リストへ追加
		m_children.push_back(newObj);
		// 自分を親として設定
		newObj->m_parent = ToSharedPtr(this);
	}
}

void KdGameObject::GenerateNewGuid(bool recursive)
{
	m_guid.NewGuid();

	// 全コンポーネントのGuidを新しく生成
	for (auto&& comp : m_components)
	{
		comp->GenerateNewGuid();
	}

	if (recursive)
	{
		for (auto&& child : m_children)
		{
			child->GenerateNewGuid(true);
		}
	}
}

void KdGameObject::Serialize(nlohmann::json& outJson) const
{
	outJson["Guid"] = m_guid.ToString();
	outJson["Enable"] = m_enable;
	//outJson["BackLoad"] = m_isBackLoad;
	outJson["Serializable"] = m_isSerializable;
	outJson["Name"] = m_name;

	//-------------------------
	// 全コンポーネント
	//-------------------------
	// 全コンポーネントを入れる配列
	nlohmann::json compAry = nlohmann::json::array();
	// コンポーネントをシリアライズし、配列へ追加していく
	for (auto&& comp : m_components)
	{
		
		nlohmann::json compSerial = nlohmann::json::object();
		comp->Serialize(compSerial);

		// 配列へ追加
		compAry.push_back(compSerial);
	}

	outJson["Components"] = compAry;

	//-------------------------
	// 子を再帰実行
	//-------------------------
	// 全ての子を入れる配列
	nlohmann::json childAry = nlohmann::json::array();
	for (auto&& child : m_children)
	{
		if (!child->IsSerializable()) continue;
		nlohmann::json objSerial = nlohmann::json::object();
		child->Serialize(objSerial);

		// 配列へ追加
		childAry.push_back(objSerial);
	}

	outJson["Children"] = childAry;
}

void KdGameObject::Editor_ImGui()
{
	ImGui::Text(m_guid.ToString().c_str());

	// 有効フラグ
	ImGui::Checkbox("Enable", &m_enable);
	// バックロードフラグ
	//ImGui::Checkbox("BackLoad", &m_isBackLoad);
	//保存フラグ
	ImGui::Checkbox("Serializable", &m_isSerializable);
	
	// 名前
	ImGui::InputText("m_name", &m_name);

	//-------------------------------
	// 全コンポーネント
	//-------------------------------
	for (auto it = m_components.begin(); it != m_components.end(); )
	{
		auto& comp = *it;

		ImGui::PushID(comp.get());

		// コンポーネント名
		ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.5f, 0.2f, 0.2f, 1));
		ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.8f, 0.2f, 0.2f, 1));
		ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(1.0f, 0.2f, 0.2f, 1));

		bool bOpen = ImGui::CollapsingHeader(comp->GetClassName().c_str(), ImGuiTreeNodeFlags_DefaultOpen);

		ImGui::PopStyleColor(3);

		bool bDelete = false;

		// 最初の要素（Transform）は削除不可
		if (it != m_components.begin())
		{
			// ヘッダーを右クリックでメニュー表示
			if (ImGui::BeginPopupContextItem("ComponentMenuPopup"))
			{
				ImGui::Text(u8"メニュー");
				ImGui::Separator();

				// スクリプトコンポーネントのみファイルを開くメニューを表示
				if (dynamic_cast<KdScriptComponent*>(comp.get()))
				{
					if (ImGui::Selectable(u8"ソースファイルを開く"))
					{
						std::string className = typeid(*comp).name();
						if (className.find("class ") == 0) className.erase(0, 6);
						if (className.find("struct ") == 0) className.erase(0, 7);

						KdEditorData::OpenScriptFile(className);
					}
					ImGui::Separator();
				}

				if (ImGui::Selectable(u8"削除"))
				{
					bDelete = true;
				}
				ImGui::EndPopup();
			}
		}

		// 内容
		if (bOpen && !bDelete)
		{
			ImGui::Indent();
			comp->Editor_ImGui();
			ImGui::Unindent();
		}

		ImGui::PopID();

		if (bDelete)
		{
			it = m_components.erase(it);
		}
		else
		{
			++it;
		}
	}
}

//=========================================
// KdRefGameObject
//=========================================
bool KdRefGameObject::SetFromGuid(const std::string& guidStr)
{
	m_targetGuid.FromString(guidStr);
	return true;
}

void KdRefGameObject::Deserialize(const std::string& dataName, const nlohmann::json& jsonObj)
{
	if (!jsonObj.contains(dataName)) { return; }

	nlohmann::json ref = jsonObj[dataName];
	std::string guidStr;
	KdJsonUtility::GetValue(ref, "TargetGuid", &guidStr);
	m_targetGuid.FromString(guidStr);

	// Prefab外部参照用。TargetGuidが空の場合はこの名前で再検索する。
	m_targetName.clear();
	KdJsonUtility::GetValue(ref, "TargetName", &m_targetName);
}

void KdRefGameObject::Serialize(const std::string& dataName, nlohmann::json& outJson) const
{
	nlohmann::json ref;
	ref["TargetGuid"] = m_targetGuid.ToString();

	// 現在参照しているオブジェクトがあれば最新の名前を保存する。
	if (auto target = m_refGameObject.lock())
	{
		ref["TargetName"] = target->GetName();
	}
	else if (!m_targetName.empty())
	{
		ref["TargetName"] = m_targetName;
	}

	outJson[dataName] = ref;
}

void KdRefGameObject::Link(KdScene* scene)
{
	if (scene == nullptr)
	{
		auto spScene = KdFramework::GetInstance().GetScene();
		if (spScene) { scene = spScene.get(); }
	}

	if (scene == nullptr) return;

	// まずGUIDで検索する（通常のシーン内参照）。
	KdGameObject* target = scene->FindGameObject(m_targetGuid.ToString());

	// Prefab保存時に外部GUIDが消されている場合は、保存した名前で検索する。
	if (target == nullptr && !m_targetName.empty())
	{
		target = scene->Find(m_targetName);
	}

	if (target != nullptr)
	{
		m_refGameObject = target->ToSharedPtr(target);
		m_targetGuid = target->GetGuid();
		m_targetName = target->GetName();
	}
	else
	{
		m_refGameObject.reset();
	}
}

void KdRefGameObject::Editor_ImGui(const std::string& label)
{
	ImGui::PushID(this);

	auto target = m_refGameObject.lock();
	std::string name = target ? target->GetName() : "None";

	ImGui::Text("%s: ", label.c_str());
	ImGui::SameLine();

	// 名前部分の色を変えて強調
	ImGui::TextColored(ImVec4(0.5f, 0.7f, 1.0f, 1.0f), name.c_str());

	// --- ドロップターゲットの処理 ---
	if (ImGui::BeginDragDropTarget())
	{
		// ヒエラルキー等からのGAMEOBJECT_NODEを受け取る
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("GAMEOBJECT_NODE"))
		{
			KdGameObject* pDragObj = *(KdGameObject**)payload->Data;
			if (pDragObj)
			{
                m_refGameObject = pDragObj->ToSharedPtr(pDragObj);
                m_targetGuid = pDragObj->GetGuid();
                m_targetName = pDragObj->GetName();
			}
		}
		ImGui::EndDragDropTarget();
	}

	ImGui::SameLine();

	if (ImGui::Button(u8"選択..."))
	{
		ImGui::OpenPopup("RefGameObjectPicker");
	}

	// 選択ポップアップ
	if (ImGui::BeginPopup("RefGameObjectPicker"))
	{
		auto scene = KdFramework::GetInstance().GetScene();

		if (scene)
		{
			auto& objects = scene->GetCollectedObjects();
			for (auto* obj : objects)
			{
				if (obj == nullptr) continue;

				// ID衝突回避のためにポインタをIDとして使用
				ImGui::PushID(obj);

				// ラベルに親の名前を含めて判別しやすくする
				std::string displayName = obj->GetName();
				auto parent = obj->GetParent();
				if (parent)
				{
					displayName = "[" + parent->GetName() + "] / " + displayName;
				}

				if (ImGui::Selectable(displayName.c_str()))
				{
                    m_refGameObject = obj->ToSharedPtr(obj);
                    m_targetGuid = obj->GetGuid();
                    m_targetName = obj->GetName();
				}

				ImGui::PopID();
			}
		}
		ImGui::EndPopup();
	}

	ImGui::PopID();
}
std::shared_ptr<KdGameObject> KdGameObject::FindChildByName(const std::string& name)
{
	// 自分自身が一致する場合
	if (m_name == name)
	{
		// ★ 親が shared_ptr を持っている前提で this を返す
		return std::shared_ptr<KdGameObject>(this, [](KdGameObject*) {});
	}

	for (auto& c : m_children)
	{
		if (!c) continue;

		auto found = c->FindChildByName(name);
		if (found) return found;
	}

	return nullptr;
}
