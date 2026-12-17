#include "KdScene.h"

#include "KdFramework.h"

#include "Editor/KdEditorData.h"
#include "2_CoreSystem/ResourceManager/KdAssetManager.h"
#include"0_App/main.h"
#include <unordered_map>
#include <unordered_set>
#include <functional>

std::shared_ptr<KdGameObject> KdScene::Instatiate(const std::string& guid)
{
    // GUIDからPrefabのファイルパスを取得
    std::string filepath = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
    if (filepath.empty()) return nullptr;

    // Prefabを読み込む。
    // CreateFromFile内でPrefab内部のGameObject/Component GUIDは新しいGUIDに置き換えられる。
    auto newObj = KdGameObject::CreateFromFile(filepath);
    if (newObj == nullptr) return nullptr;

    // シーンのRootに追加
    newObj->SetParent(m_rootObject, false);

    // Prefabを含むシーン全体のGUIDマップを再構築
    UpdateObjectMap();

    // GUIDマップ登録後にPrefab内部のKdRefGameObjectなどの参照を解決
    // CallPostDeserialize() は子GameObjectにも再帰的に呼び出す
    newObj->CallPostDeserialize();

    return newObj;
}

KdGameObject* KdScene::Find(const std::string& objectName)
{
	std::function<KdGameObject* (KdGameObject*)> findRec = [&](KdGameObject* obj) -> KdGameObject*
		{
			if (obj == nullptr) return nullptr;

			// 破棄予約済み（Destroy() 済みで、まだツリーから外れていない）オブジェクトは見つけない
			if (obj->IsDestroy()) return nullptr;

			auto name = obj->GetName();
			if (name == objectName)
			{
				return obj;
			}
			for (auto&& child : obj->GetChildren())
			{
				auto result = findRec(child.get());
				if (result != nullptr)
				{
					return result;
				}
			}
			return nullptr;
		};

	// ★まずunloadObject側を探索する
	
	if (m_unloadObject != nullptr)
	{
		if (auto result = findRec(m_unloadObject.get()))
		{
			return result;
		}
	}
	
	// ★unloadObjectで見つからなければrootObject側も探索する
	if (m_rootObject != nullptr)
	{
		if (auto result = findRec(m_rootObject.get()))
		{
			return result;
		}
	}


	return nullptr;
}
//void KdScene::UpdateQuit()
//{
//	/*const auto& kb = KdInput::GetInstance().GetKeyboardState();
//	if (kb.F6)
//	{
//		Application::GetInstance().End();
//	}*/
//}

//void KdScene::SetTargetObjects(std::vector<std::string> target)
//{
//	std::vector<std::shared_ptr<KdGameObject>> extracted;
//
//	for (auto obj : m_collectedObjects)
//	{
//		if (!obj) continue;
//		const std::string& name = obj->GetName();
//
//		for (const auto& targetName : target)
//		{
//			if (name == targetName)
//			{
//				auto spObj = FindSharedPtr(obj); // ★ ルートから再帰的に探す
//				if (spObj)
//				{
//					extracted.push_back(spObj);
//				}
//				break;
//			}
//		}
//	}
//
//	for (auto& obj : extracted)
//	{
//		if (obj->GetName() == "root")
//		{
//			continue;
//		}
//		KdFramework::GetInstance().AddPersistentObject(obj);
//	}
//}


//std::shared_ptr<KdGameObject> KdScene::FindSharedPtr(KdGameObject* target) const
//{
//	if (!target || !m_rootObject) return nullptr;
//
//	// 再帰探索
//	std::function<std::shared_ptr<KdGameObject>(const std::shared_ptr<KdGameObject>&)> search =
//		[&](const std::shared_ptr<KdGameObject>& node) -> std::shared_ptr<KdGameObject>
//		{
//			if (node.get() == target) return node;
//
//			for (auto& child : node->GetChildren())
//			{
//				auto found = search(child);
//				if (found) return found;
//			}
//			return nullptr;
//		};
//
//	return search(m_rootObject);
//}

void KdScene::Deserialize(const nlohmann::json& jsonObj)
{
	//-------------------
	// GameObject
	//-------------------
	m_rootObject = std::make_shared<KdGameObject>();
	m_rootObject->Deserialize(jsonObj["RootGameObject"]);

	/*KdJsonUtility::GetValue(jsonObj, "RootGameObject", [this](nlohmann::json js)
		{
			m_rootObject->Deserialize(js);
		});*/


		// 全てのオブジェクトとコンポーネントのロードが終わった後に、一斉にAwake
	m_rootObject->CallAwake();

	// GUIDマップ構築
	UpdateObjectMap();
	m_rootObject->CallPostDeserialize();
	// 全コンポーネントの PostDeserialize (参照の解決など) を実行
	/*for (auto&& gameObj : m_collectedObjects)
	{
		for (auto&& comp : gameObj->GetComponentList())
		{
			// PostDeserialize呼び出し (フラグチェックを介さず仮想関数を直接呼ぶ)
			// ※Releaseビルドでのフラグ判定の不安定さを回避するため
			comp->PostDeserialize();
		}
	}
	*/
	//-------------------
	// RenderSettings
	//-------------------
	KdJsonUtility::GetValue(jsonObj, "RenderSettings", [this](nlohmann::json js)
		{
			KdRenderSettings::GetInstance().Deserialize(js);
		});
}

void KdScene::Serialize(nlohmann::json& outJson) const
{
	// ★ m_unloadObjectの子を一時的にrootへ移動してから保存する
	std::vector<std::shared_ptr<KdGameObject>> movedBack;
	if (m_unloadObject)
	{
		// GetChildren()はコピーせず参照を返す前提なので、先にコピーしておく
		auto children = m_unloadObject->GetChildren(); // std::list のコピー
		for (auto& child : children)
		{
			child->SetParent(m_rootObject, false);
			movedBack.push_back(child);
		}
	}

	nlohmann::json serialGameObj = nlohmann::json::object();
	m_rootObject->Serialize(serialGameObj); // ★ 今まで通りrootだけ保存。unloadの子も今はrootの子になっているので含まれる
	outJson["RootGameObject"] = serialGameObj;

	nlohmann::json serialRenderSettings = nlohmann::json::object();
	KdRenderSettings::GetInstance().Serialize(serialRenderSettings);
	outJson["RenderSettings"] = serialRenderSettings;

	// ★ 保存が終わったら、元のunloadObjectへ戻す
	for (auto& child : movedBack)
	{
		child->SetParent(m_unloadObject, false);
	}
}
bool KdScene::LoadFromFile(const std::string& filepath)
{
	Release();

	nlohmann::json serial;
	std::ifstream ifs(filepath);
	if (!ifs)return false;

	// 読み込み
	ifs >> serial;

	// デシリアライズ
	Deserialize(serial);

	// GUIDを記録
	m_sceneGuid = KdAssetManager::GetInstance().GetGuidWithFilePath(filepath);
	
	return true;
}

bool KdScene::LoadFromGuid(const std::string& guid)
{
	std::string filepath = KdAssetManager::GetInstance().
		GetFilePathWithGuid(guid);
	if (filepath.empty() == true) { return false; }
	return LoadFromFile(filepath);
}

bool KdScene::SaveToFile(const std::string& filepath)
{
	std::ofstream ofs(filepath);
	if (!ofs) return false;

	// シリアライズ
	nlohmann::json serial = nlohmann::json::object();
	Serialize(serial);

	// 文字列化
	std::string str = serial.dump();

	// ファイル書き込み
	ofs.write(str.c_str(), str.size());

	return true;
}

void KdScene::Editor_ImGui()
{
	static bool openLoadPopup = false;
	static bool openSaveAsPopup = false;
	static char sceneNameInput[256] = "";

	// --- ショートカット判定 ---
	// Ctrl+S で保存 (名前付き保存 or 上書き保存)
	// ※InputTextなどでキー入力中ではない時、もしくはCtrl+Sは特別に許可する
	bool isSaveShortcut = ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S);
	bool canOverwrite = !m_sceneGuid.empty();
	bool doOverwrite = false;

	if (isSaveShortcut)
	{
		if (canOverwrite)
		{
			doOverwrite = true;
		}
		else
		{
			openSaveAsPopup = true;
			strncpy_s(sceneNameInput, "", sizeof(sceneNameInput));
		}
	}

	if (ImGui::Begin("Hierarchy", 0, ImGuiWindowFlags_MenuBar))
	{
		// メニュー 
		if (ImGui::BeginMenuBar()) {
			if (ImGui::BeginMenu(u8"ファイル"))
			{
				// Newメニュー
				if (ImGui::MenuItem(u8"新規シーン作成"))
				{
					CreateNew();
					KdEditorData::GetInstance().m_logWindow.AddLog(u8"新規シーンを作成しました。");
				}

				ImGui::Separator();

				// Loadメニュー 
				if (ImGui::MenuItem(u8"シーン読み込み..."))
				{
					openLoadPopup = true;
				}

				ImGui::Separator();

				// Saveメニュー 
				if (ImGui::MenuItem(u8"上書き保存", "Ctrl+S", false, canOverwrite))
				{
					doOverwrite = true;
				}

				if (ImGui::MenuItem(u8"名前を付けて保存..."))
				{
					openSaveAsPopup = true;
					strncpy_s(sceneNameInput, "", sizeof(sceneNameInput));
				}

				ImGui::EndMenu();
			}

			ImGui::EndMenuBar();
		}

		// 上書き保存の実行
		if (doOverwrite && canOverwrite)
		{
			std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(m_sceneGuid);
			if (!path.empty())
			{
				if (SaveToFile(path))
				{
					KdEditorData::GetInstance().m_logWindow.AddLog(u8"シーンを上書き保存しました: %s", path.c_str());
				}
			}
		}

		// --- ポップアップの処理 ---
		// シーン読み込みポップアップ
		if (openLoadPopup) { ImGui::OpenPopup("Load Scene Asset"); openLoadPopup = false; }
		if (ImGui::BeginPopupModal("Load Scene Asset", NULL, ImGuiWindowFlags_AlwaysAutoResize))
		{
			auto scenes = KdAssetManager::GetInstance().GetAssetsByType("Scene");
			if (scenes.empty())
			{
				ImGui::TextDisabled(u8"シーンアセットが見つかりません。");
			}

			for (auto* asset : scenes)
			{
				if (ImGui::Selectable(asset->FileName.c_str(), m_sceneGuid == asset->guid))
				{
					LoadFromFile(asset->FilePath);
					KdEditorData::GetInstance().m_logWindow.AddLog(u8"シーンをロードしました: %s", asset->FileName.c_str());

					// 前回のシーンを記憶
					KdEditorData::GetInstance().m_lastSceneGuid = asset->guid;
					KdEditorData::GetInstance().SaveConfig();

					ImGui::CloseCurrentPopup();
				}
			}

			ImGui::Separator();
			if (ImGui::Button(u8"閉じる", ImVec2(120, 0))) { ImGui::CloseCurrentPopup(); }
			ImGui::EndPopup();
		}

		// 名前を付けて保存ポップアップ
		if (openSaveAsPopup) { ImGui::OpenPopup("Save Scene As"); openSaveAsPopup = false; }
		if (ImGui::BeginPopupModal("Save Scene As", NULL, ImGuiWindowFlags_AlwaysAutoResize))
		{
			ImGui::Text(u8"ファイル名 (.scene) を入力してください:");
			ImGui::InputText("##scenename", sceneNameInput, sizeof(sceneNameInput));

			if (ImGui::Button(u8"保存", ImVec2(120, 0)))
			{
				std::string name = sceneNameInput;
				if (!name.empty())
				{
					if (name.find(".scene") == std::string::npos) name += ".scene";

					std::string filepath = "Assets/Scenes/" + name;
					// フォルダがなければ作成
					std::filesystem::create_directories("Assets/Scenes/");

					if (SaveToFile(filepath))
					{
						// アセットとして登録してGUIDを確定
						std::string guid = KdAssetManager::GetInstance().RegisterAsset(filepath);
						m_sceneGuid = guid;

						// 前回のシーンを記憶
						KdEditorData::GetInstance().m_lastSceneGuid = guid;
						KdEditorData::GetInstance().SaveConfig();

						KdEditorData::GetInstance().m_logWindow.AddLog(u8"シーンを新規保存しました: %s", filepath.c_str());
						ImGui::CloseCurrentPopup();
					}
				}
			}
			ImGui::SameLine();
			if (ImGui::Button(u8"キャンセル", ImVec2(120, 0))) { ImGui::CloseCurrentPopup(); }
			ImGui::EndPopup();
		}

		// 現在選択されているGameObject
		auto nowSelectedObj = KdEditorData::GetInstance().SelectObj.lock();

		std::function<void(std::shared_ptr<KdGameObject>)> rec = [this, nowSelectedObj, &rec](std::shared_ptr<KdGameObject> gameObj)
			{
				ImGui::PushID(gameObj.get());

				// 変更後
				ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_OpenOnArrow;

				// ルート（Root / Unload）だけは開いておく。最上位のオブジェクトが一覧で見えます
				if (gameObj == m_rootObject || gameObj == m_unloadObject)
				{
					flags |= ImGuiTreeNodeFlags_DefaultOpen;
				}
				// 選択中？
				if (nowSelectedObj == gameObj)
				{
					flags |= ImGuiTreeNodeFlags_Selected;
				}

				// 項目
				bool bOpen = ImGui::TreeNodeEx(gameObj->GetName().c_str(), flags);

				//-----------------
				// ドラッグ＆ドロップ (優先)
				//-----------------
				// ドラッグ開始 (Root以外のみドラッグ可能)
				if (gameObj != m_rootObject && ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
				{
					// ドラッグ中のデータをセット (ポインタを渡す)
					KdGameObject* pDragObj = gameObj.get();
					ImGui::SetDragDropPayload("GAMEOBJECT_NODE", &pDragObj, sizeof(KdGameObject*));

					ImGui::Text(u8"移動: %s", gameObj->GetName().c_str());

					ImGui::EndDragDropSource();
				}

				//-----------------
				// クリック時
				//-----------------
				if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
				{
					KdEditorData::GetInstance().SelectObj = gameObj;
				}
				// ドロップ受け入れ
				if (ImGui::BeginDragDropTarget())
				{
					if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("GAMEOBJECT_NODE"))
					{
						KdGameObject* pDragObj = *(KdGameObject**)payload->Data;
						if (pDragObj != nullptr && pDragObj != gameObj.get())
						{
							// ドラッグされたオブジェクトのshared_ptrを取得
							std::shared_ptr<KdGameObject> spDragObj = pDragObj->ToSharedPtr(pDragObj);

							if (spDragObj)
							{
								// 自身の親を取得し、そこに挿入
								spDragObj->SetParent(gameObj->GetParent(), false, gameObj);
							}
						}
					}
					ImGui::EndDragDropTarget();
				}

				//-----------------
				// 右クリック
				//-----------------
				if (ImGui::BeginPopupContextItem("GameObjectPopup"))
				{
					// 空のゲームオブジェクト
					if (ImGui::Selectable(u8"空のGameObject追加"))
					{
						auto newObj = std::make_shared<KdGameObject>();
						newObj->Initialize("New GameObject");

						newObj->SetParent(gameObj, false);

						// 選択
						KdEditorData::GetInstance().SelectObj = newObj;
					}

					if (ImGui::Selectable(u8"Guidをコピー"))
					{
						ImGui::SetClipboardText(gameObj->GetGuid().ToString().c_str());
					}

					ImGui::Separator();

					// Prefab保存
					if (ImGui::Selectable(u8"Prefabファイル保存"))
					{
						std::string filepath;
						if (KdEditorData::GetInstance().SaveFileDialog(filepath, "Prefab保存", "Prefabファイル\0*.prefab\0", "prefab"))
						{
							//---------------------------------------------------------
							// 1. Prefab内部の全GUIDを収集
							//    無効状態のGameObject・子も含めて収集する
							//---------------------------------------------------------
							std::unordered_set<std::string> internalGuids;
							std::function<void(KdGameObject*)> collectInternalGuids;
							collectInternalGuids = [&](KdGameObject* obj)
							{
								if (obj == nullptr) return;

								// GameObject本体のGUID
								internalGuids.insert(obj->GetGuid().ToString());

								// コンポーネントのGUID
								for (const auto& comp : obj->GetComponentList())
								{
									if (comp == nullptr) continue;
									internalGuids.insert(comp->GetGuid().ToString());
								}

								// 子GameObjectも再帰的に収集
								for (const auto& child : obj->GetChildren())
								{
									collectInternalGuids(child.get());
								}
							};
							collectInternalGuids(gameObj.get());

							//---------------------------------------------------------
							// 2. シリアライズ
							//---------------------------------------------------------
							nlohmann::json serial = nlohmann::json::object();
							gameObj->Serialize(serial);

							//---------------------------------------------------------
							// 3. 外部参照をクリーンアップ
							//    TargetGuidがinternalGuidsに含まれない場合は解除する
							//---------------------------------------------------------
							std::function<void(nlohmann::json&)> scrubExternal;
							scrubExternal = [&](nlohmann::json& js)
							{
								if (js.is_object())
								{
									if (js.contains("TargetGuid") && js["TargetGuid"].is_string())
									{
										std::string refGuid = js["TargetGuid"].get<std::string>();
										if (!refGuid.empty() && internalGuids.find(refGuid) == internalGuids.end())
										{
											// 外部参照はGUIDをPrefab内に持ち込まず、対象名を保存する。
											// 読み込み後、KdRefGameObject::Link() が名前で再解決する。
											KdGameObject* target = FindGameObject(refGuid);
											if (target != nullptr)
											{
												js["TargetName"] = target->GetName();
											}
											else if (!js.contains("TargetName"))
											{
												js["TargetName"] = "";
											}
											js["TargetGuid"] = "";
											std::string targetName = js["TargetName"].get<std::string>();

											KdEditorData::GetInstance().m_logWindow.AddLog(
												u8"Prefab外部参照を名前で保存しました: %s",
												targetName.c_str()
											);
										}
									}

									for (auto it = js.begin(); it != js.end(); ++it)
									{
										scrubExternal(*it);
									}
								}
								else if (js.is_array())
								{
									for (auto& item : js) scrubExternal(item);
								}
							};
							scrubExternal(serial);

							// 保存
							std::ofstream ofs(filepath);
							if (ofs)
							{
								ofs << serial.dump(4);
							}
						}
					}

					// Prefab読み込み (AssetManager経由)
					auto selAsset = KdAssetManager::GetInstance().GetSelectedAsset();
					bool hasSelectedPrefab = (selAsset && selAsset->Type == "Prefab");

					if (ImGui::Selectable(u8"選択しているPrefabを挿入", false, hasSelectedPrefab ? 0 : ImGuiSelectableFlags_Disabled))
					{
						if (hasSelectedPrefab)
						{
							auto newObj = KdGameObject::CreateFromFile(selAsset->FilePath);
							if (newObj)
							{
								newObj->SetParent(gameObj, false);

								// IDマップの更新と、参照の解決を実行
								UpdateObjectMap();
								newObj->CallPostDeserialize();

								// 選択
								KdEditorData::GetInstance().SelectObj = newObj;
							}
						}
					}

					ImGui::Separator();

					// 複製
					if (ImGui::Selectable(u8"複製"))
					{
						// オリジナルをシリアライズ
						nlohmann::json serial = nlohmann::json::object();
						gameObj->Serialize(serial);

						//---------------------------------------------------------
						// 内部参照の繋ぎ変え (GUIDリマップ)
						//---------------------------------------------------------
						std::unordered_map<std::string, std::string> guidMap;

						// 1. シリアライズデータ内の全ての "Guid" フィールドを走査し、新旧マップを作成
						std::function<void(nlohmann::json&)> collectGuids;
						collectGuids = [&](nlohmann::json& js) {
							if (js.is_object()) {
								if (js.contains("Guid")) {
									std::string oldGuid = js["Guid"];
									KdGuid newGuid;
									newGuid.NewGuid();
									guidMap[oldGuid] = newGuid.ToString();
								}
								for (auto it = js.begin(); it != js.end(); ++it) {
									collectGuids(*it);
								}
							}
							else if (js.is_array()) {
								for (auto& item : js) collectGuids(item);
							}
						};
						collectGuids(serial);

						// 2. JSON内の全ての文字列を調査し、マップに存在するGUID（旧）があれば新しいものに置換
						std::function<void(nlohmann::json&)> replaceGuids;
						replaceGuids = [&](nlohmann::json& js) {
							if (js.is_string()) {
								std::string val = js;
								if (guidMap.count(val)) {
									js = guidMap[val];
								}
							}
							else if (js.is_object()) {
								for (auto it = js.begin(); it != js.end(); ++it) {
									replaceGuids(*it);
								}
							}
							else if (js.is_array()) {
								for (auto& item : js) replaceGuids(item);
							}
						};
						replaceGuids(serial);

						//---------------------------------------------------------
						// 3. デシリアライズ (新しいGUIDと繋ぎ変えられた参照を持つオブジェクトが生成される)
						//---------------------------------------------------------
						auto newObj = std::make_shared<KdGameObject>();
						newObj->Deserialize(serial);

						// 追加
						newObj->SetParent(gameObj->GetParent(), false);

						// IDマップの更新と、参照の解決を実行
						UpdateObjectMap();
						newObj->CallPostDeserialize();

						// Awake実行
						newObj->CallAwake();

						// 選択
						KdEditorData::GetInstance().SelectObj = newObj;
					}

					ImGui::Separator();

					// 削除
					if (ImGui::Selectable(u8"削除"))
					{
						gameObj->Destroy();
					}

					// 

					ImGui::EndPopup();
				}

				//-----------------
				// 子
				//-----------------
				if (bOpen)
				{
					// 子
					for (auto&& child : gameObj->GetChildren())
					{
						rec(child);
					}

					ImGui::TreePop();
				}

				ImGui::PopID();
			};
		std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(GetSceneGuid());
	
		rec(m_rootObject);
		
		rec(m_unloadObject);
		
		//シーンをまたいで使うことができるオブジェクトの描画
		

	}
	ImGui::End();
	// ===============================
// ロード状況ウィンドウ
// ===============================
	if (ImGui::Begin("Loading Status"))
	{
		auto uninit = GetUninitializedObjects();

		if (uninit.empty())
		{
			ImGui::TextColored(ImVec4(0, 1, 0, 1), u8"すべて初期化済み");
		}
		else
		{
			ImGui::TextColored(ImVec4(1, 1, 0, 1), u8"未初期化オブジェクト:");
			ImGui::Separator();

			for (auto* obj : uninit)
			{
				ImGui::BulletText("%s", obj->GetName().c_str());
			}
		}
	}
	ImGui::End();

}

KdGameObject* KdScene::FindGameObject(const std::string& guid)
{
    if (guid.empty()) return nullptr;

    // まずGUIDマップから検索
    auto it = m_objectMap.find(guid);
    if (it != m_objectMap.end() && it->second != nullptr)
    {
        return it->second;
    }

    // マップにない場合はRoot/Unloadのツリーを直接検索
    std::function<KdGameObject*(KdGameObject*)> findRec =
        [&](KdGameObject* obj) -> KdGameObject*
    {
        if (obj == nullptr) return nullptr;

        if (obj->GetGuid().ToString() == guid)
        {
            return obj;
        }

        for (const auto& child : obj->GetChildren())
        {
            if (auto* found = findRec(child.get())) return found;
        }

        return nullptr;
    };

    if (auto* found = findRec(m_rootObject.get()))
    {
        m_objectMap[guid] = found;
        return found;
    }

    if (auto* found = findRec(m_unloadObject.get()))
    {
        m_objectMap[guid] = found;
        return found;
    }

    return nullptr;
}

KdComponent* KdScene::FindComponent(const std::string& guid)
{
    if (guid.empty()) return nullptr;

    // まずGUIDマップから検索
    auto it = m_componentMap.find(guid);
    if (it != m_componentMap.end() && it->second != nullptr)
    {
        return it->second;
    }

    // マップにない場合はRoot/Unloadのツリーを直接検索
    std::function<KdComponent*(KdGameObject*)> findRec =
        [&](KdGameObject* obj) -> KdComponent*
    {
        if (obj == nullptr) return nullptr;

        for (const auto& comp : obj->GetComponentList())
        {
            if (comp != nullptr && comp->GetGuid().ToString() == guid)
            {
                return comp.get();
            }
        }

        for (const auto& child : obj->GetChildren())
        {
            if (auto* found = findRec(child.get())) return found;
        }

        return nullptr;
    };

    if (auto* found = findRec(m_rootObject.get()))
    {
        m_componentMap[guid] = found;
        return found;
    }

    if (auto* found = findRec(m_unloadObject.get()))
    {
        m_componentMap[guid] = found;
        return found;
    }

    return nullptr;
}

void KdScene::UpdateObjectMap()
{
    m_objectMap.clear();
    m_componentMap.clear();

    // RootとUnloadをそれぞれ登録する。
    // RootがnullptrでもUnload側の登録を妨げない。
    std::function<void(KdGameObject*)> mapRec =
        [&](KdGameObject* obj)
    {
        if (obj == nullptr) return;

        // GameObjectを登録
        m_objectMap[obj->GetGuid().ToString()] = obj;

        // コンポーネントを登録
        for (const auto& comp : obj->GetComponentList())
        {
            if (comp == nullptr) continue;
            m_componentMap[comp->GetGuid().ToString()] = comp.get();
        }

        // 子GameObjectを再帰的に登録
        for (const auto& child : obj->GetChildren())
        {
            mapRec(child.get());
        }
    };

    mapRec(m_rootObject.get());
    mapRec(m_unloadObject.get());
}
