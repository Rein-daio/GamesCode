#include "KdEditorData.h"

void KdEditorData::LoadConfig()
{
	std::string configPath = "kdeditor.config";
	std::ifstream ifs(configPath);
	if (!ifs) return;

	nlohmann::json configJson;
	ifs >> configJson;

	KdJsonUtility::GetValue(configJson, "LastSceneGuid", &m_lastSceneGuid);
}

void KdEditorData::SaveConfig()
{
	std::string configPath = "kdeditor.config";
	std::ofstream ofs(configPath);
	if (!ofs) return;

	nlohmann::json configJson;
	configJson["LastSceneGuid"] = m_lastSceneGuid;

	ofs << configJson.dump(4);
}
static std::string FindAppDir() {
	auto path = std::filesystem::current_path();
	while (path.has_parent_path()) {
		if (std::filesystem::exists(path / "Application.vcxproj")) return path.string();
		if (std::filesystem::exists(path / "Application" / "Application.vcxproj")) return (path / "Application").string();
		path = path.parent_path();
	}
	return "";
}

void KdEditorData::ExportBuild()
{
	// プロジェクトのルートを取得
	std::string appDir = FindAppDir();
	if (appDir.empty()) {
		m_logWindow.AddLog(u8"エラー: プロジェクトディレクトリが見つかりません。");
		return;
	}

	// 出力フォルダ (ProjectRoot/Export)
	// FindAppDirは Application.vcxproj があるフォルダを返すので、その一つ上がプロジェクトルート
	std::filesystem::path exportPath = std::filesystem::path(appDir).parent_path() / "Export";

	m_logWindow.AddLog(u8"ビルドデータの書き出しを開始します: %s", exportPath.string().c_str());

	// 1. アセットのコピー
	m_logWindow.AddLog(u8"アセットをコピーしています...");
	KdAssetManager::GetInstance().CopyAssets((exportPath / "Assets/").generic_string());

	// 2. 実行ファイルのコピー
	m_logWindow.AddLog(u8"実行ファイルをコピーしています...");
	KdAssetManager::GetInstance().CopyExecutable(exportPath.generic_string());

	m_logWindow.AddLog(u8"ビルドデータの書き出しが完了しました。");

	// フォルダを開く
	ShellExecuteA(NULL, "explore", exportPath.string().c_str(), NULL, NULL, SW_SHOW);
}

#ifdef _EDITOR_MODE_
#include "../../0_App/main.h"


bool KdEditorData::OpenFileDialog(std::string& filepath, const std::string& title, const char* filters)
{
	// 現在のカレントディレクトリ保存
	auto current = std::filesystem::current_path();
	// ファイル名のみ
	auto filename = std::filesystem::path(filepath).filename();

	// 結果用
	static char fname[1000];
	strcpy_s(fname, sizeof(fname), filename.string().c_str());

	// デフォルトフォルダ
	std::string dir;
	if (filepath.size() == 0)
	{
		dir = current.string() + "\\";
	}
	else {
		auto path = std::filesystem::absolute(filepath);
		dir = path.parent_path().string() + "\\";
	}

	OPENFILENAMEA o;
	ZeroMemory(&o, sizeof(o));

	o.lStructSize = sizeof(o);									// 構造体サイズ
	o.hwndOwner = nullptr;										// 親ウィンドウのハンドル
	o.lpstrInitialDir = dir.c_str();							// 初期フォルダー
	o.lpstrFile = fname;										// 取得したファイル名を保存するバッファ
	o.nMaxFile = sizeof(fname);									// 取得したファイル名を保存するバッファサイズ
	o.lpstrFilter = filters;									// (例) "TXTファイル(*.TXT)\0*.TXT\0全てのファイル(*.*)\0*.*\0";
	o.lpstrDefExt = "";
	o.lpstrTitle = title.c_str();
	o.nFilterIndex = 1;
	if (GetOpenFileNameA(&o))
	{
		// カレントディレクトリを元に戻す
		std::filesystem::current_path(current);
		// 相対パスへ変換
		filepath = std::filesystem::relative(fname).string();
		return true;
	}
	std::filesystem::current_path(current);	// カレントディレクトリを元に戻す
	return false;
}

bool KdEditorData::SaveFileDialog(std::string& filepath, const std::string& title, const char* filters, const std::string& defExt)
{
	// 現在のカレントディレクトリ保存
	auto current = std::filesystem::current_path();
	// ファイル名のみ
	auto filename = std::filesystem::path(filepath).filename();

	// 結果用
	static char fname[1000];
	strcpy_s(fname, sizeof(fname), filename.string().c_str());

	// デフォルトフォルダ
	std::string dir;
	if (filepath.size() == 0)
	{
		dir = current.string() + "\\";
	}
	else {
		auto path = std::filesystem::absolute(filepath);
		dir = path.parent_path().string() + "\\";
	}

	OPENFILENAMEA o;
	ZeroMemory(&o, sizeof(o));

	o.lStructSize = sizeof(o);									// 構造体サイズ
	o.hwndOwner = nullptr;										// 親ウィンドウのハンドル
	o.lpstrInitialDir = dir.c_str();						// 初期フォルダー
	o.lpstrFile = fname;										// 取得したファイル名を保存するバッファ
	o.nMaxFile = sizeof(fname);									// 取得したファイル名を保存するバッファサイズ
	o.lpstrFilter = filters;									// (例) "TXTファイル(*.TXT)\0*.TXT\0全てのファイル(*.*)\0*.*\0";
	o.lpstrDefExt = defExt.c_str();
	o.lpstrTitle = title.c_str();
	o.nFilterIndex = 1;
	o.Flags = OFN_FILEMUSTEXIST | OFN_OVERWRITEPROMPT;
	if (GetSaveFileNameA(&o))
	{
		// カレントディレクトリを元に戻す
		std::filesystem::current_path(current);
		// 相対パスへ変換
		filepath = std::filesystem::relative(fname).string();
		return true;
	}
	std::filesystem::current_path(current);	// カレントディレクトリを元に戻す
	return false;
}


// 

void KdEditorData::Initialize()
{
	m_logWindow.AddLog(u8"エディター初期化中…");

	m_cameraObject = std::make_shared<KdGameObject>();
	m_cameraObject->Initialize("EditorCamera");

	m_editorCamera = m_cameraObject->AddComponent<KdCameraComponent>();
	m_editorCamera->SetDebugDisplay(true);

	auto pos = m_cameraObject->GetTransform()->GetLocalPosition();
	pos.z = -5;
	m_cameraObject->GetTransform()->SetLocalPosition(pos);
	// 
	m_screenData = std::make_shared<KdScreenData>();
	m_screenData->Initialize();

	// 設定の読み込み
	LoadConfig();
	// ★ ここに Title.scene の自動ロードを追加 ★
	{
		std::string titleScene = "Assets/Scenes/Title.scene";
		if (std::filesystem::exists(titleScene))
		{
			KdFramework::GetInstance().GetScene()->LoadFromFile(titleScene);
			m_logWindow.AddLog(u8"Title.scene をロードしました: %s", titleScene.c_str());
			return;
		}
	}
	// 前回開いていたシーンがあれば自動ロード
	if (m_lastSceneGuid.empty() == false)
	{
		std::string scenePath = KdAssetManager::GetInstance().GetFilePathWithGuid(m_lastSceneGuid);
		if (scenePath.empty() == false && std::filesystem::exists(scenePath))
		{
			KdFramework::GetInstance().GetScene()->LoadFromFile(scenePath);
			m_logWindow.AddLog(u8"前回開いていたシーンをロードしました: %s", scenePath.c_str());
		}
		else
		{
			m_logWindow.AddLog(u8"新規シーンを立ち上げました");
		}
	}
}

void KdEditorData::Update()
{
	// 
	if (KdInput::GetInstance().GetKeyboardTracker().pressed.F5)
	{
		m_editorMode = !m_editorMode;

		// 実行モード切替時にフルスクリーン状態も同期させる
		//Application::GetInstance().m_window.SetFullscreen(!m_editorMode);
	}

	if (KdInput::GetInstance().GetKeyboardTracker().pressed.F1)
	{
		m_showImGui = !m_showImGui;
	}

	// F6キーで強制解除
	/*if (KdInput::GetInstance().GetKeyboardTracker().IsKeyPressed(DirectX::Keyboard::Keys::F6))
	{
		KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);
		ShowCursor(true);
	}*/
	if (m_editorMode)
	{
		auto mouseTracker = KdInput::GetInstance().GetMouseTracker();
		auto mouseState = KdInput::GetInstance().GetMouseState();
		auto keyState = KdInput::GetInstance().GetKeyboardState();

		//============================
		// ビュー行列
		//============================
		POINT nowPos;
		GetCursorPos(&nowPos);

		// Shiftキーで比率を大きく
		float ratio = 1.0f;
		if (GetAsyncKeyState(VK_SHIFT) & 0x8000)
		{
			ratio = 5;
		}
		// Ctrlキーで比率を小さく
		if (GetAsyncKeyState(VK_CONTROL) & 0x8000)
		{
			ratio = 0.2f;
		}

		// カメラの現在位置
		auto pos = m_cameraObject->GetTransform()->GetPosition();

		// カメラの姿勢
		KdMatrix wCamMat = m_cameraObject->GetTransform()->GetWorldMatrix();
		wCamMat.Translation(KdVector3(0, 0, 0));

		// マウスの右ボタン
		if (mouseState.middleButton && mouseState.positionMode == DirectX::Mouse::MODE_RELATIVE)
		{
			// 回転
			// Y回転 (World軸)
			KdMatrix rotY = KdMatrix::CreateRotationY(mouseState.x * 0.15f * KdDeg2Rad);
			// X回転 (Local軸)
			KdMatrix rotX = KdMatrix::CreateRotationX(mouseState.y * 0.15f * KdDeg2Rad);

			// 回転適用: WorldY * CurrentRotation * LocalX
			wCamMat = rotX * wCamMat * rotY;
			static float moveState;
			if (keyState.F10)
			{
				if (!isSpeedShift)
				{
					isSpeedShift = true;
					if (isSpeedUp)
					{
						isSpeedUp = false;
					}
					else
					{
						isSpeedUp = true;
					}
				}
			
				
			}
			else
			{
				isSpeedShift = false;
			}
			if (!isSpeedUp)
			{
				moveState = 10.0f;
			}
			else
			{
				moveState = 0.1f;
			}
			// 移動速度
			float moveSpd = moveState * ratio;

			if (keyState.W)
			{
				pos += wCamMat.Backward() * moveSpd;
			}
			if (keyState.S)
			{
				pos -= wCamMat.Backward() * moveSpd;
			}
			if (keyState.A)
			{
				pos -= wCamMat.Right() * moveSpd;
			}
			if (keyState.D)
			{
				pos += wCamMat.Right() * moveSpd;
			}
			if (keyState.E)
			{
				pos += wCamMat.Up() * moveSpd;
			}
			if (keyState.Q)
			{
				pos -= wCamMat.Up() * moveSpd;
			}
		}



		// マウスの中ボタン
		if (mouseState.middleButton && mouseState.positionMode == DirectX::Mouse::MODE_RELATIVE)
		{
			static const float moveRatio = 0.01f;
			KdVector3 vMove = {};
			vMove += -(float)mouseState.y * wCamMat.Up() * ratio * moveRatio;
			vMove += -(float)mouseState.x * wCamMat.Right() * ratio * moveRatio;
			pos += vMove;
		}

		// カメラ更新
		wCamMat.Translation(pos);
		m_cameraObject->GetTransform()->SetWorldMatrix(wCamMat);

		// マウスの動作モード変更
		// ※開始は UpdateImGui 側でも行う（Viewport/Docking対応のため）
		if (mouseTracker.middleButton == DirectX::Mouse::ButtonStateTracker::ButtonState::PRESSED)
		{
			KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_RELATIVE);
			ShowCursor(false);
		}

		

		// 解除判定：ドラッグ操作（右・中）が終了したらABSOLUTEに戻す
		if (mouseState.positionMode == DirectX::Mouse::MODE_RELATIVE)
		{
			// ImGuiの入力を参照（Viewport分離時のフォーカス喪失対策）
			ImGuiIO& io = ImGui::GetIO();

			// 右ボタンまたは中ボタンが離された瞬間をトリガーにする
			if (io.MouseReleased[2])
			{
				// 右・中ボタンがどちらも押されていない状態なら解除
				if (!io.MouseDown[2])
				{
					KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);
					ShowCursor(true);
				}
			}
		}
	}
}

void KdEditorData::UpdateImGui()
{
	//===========================
	// ImGui開始
	//===========================
	ImGui_ImplDX11_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();

	ImGuizmo::BeginFrame();
	if (!m_editorMode)
	{
		// ゲームモード時は全画面
		ImGuiIO& io = ImGui::GetIO();
		if (io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
		{
			m_gameViewPos = { 0, 0 };
			m_gameViewSize = io.DisplaySize;
		}
	}
	if (!m_showImGui) return;

	// ドッキングスペース(メイン画面をドックスペース化)と空きスペースの完全透明化
	ImGuiDockNodeFlags dockspace_flags = ImGuiDockNodeFlags_PassthruCentralNode;
	ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), dockspace_flags);

    // ImGui Demo ウィンドウ表示 (通常は重くフレーム低下を招くためデフォルトで無効)
	if (m_showDemoWindow) {
		ImGui::ShowDemoWindow(nullptr);
	}


	//===========================
	// システム
	//===========================
	if (ImGui::Begin("System", 0, ImGuiWindowFlags_MenuBar))
	{
		// メニュー 
		if (ImGui::BeginMenuBar()) {
			if (ImGui::BeginMenu(u8"ファイル"))
			{

				if (ImGui::MenuItem(u8"ビルド書き出し (Export Build)"))
				{
					ExportBuild();
				}
				ImGui::EndMenu();
			}

			ImGui::EndMenuBar();
		}

		ImGui::Checkbox(u8"エディターモード", &m_editorMode);
		/*
		if (m_editorMode)
		{
			ImGui::Text(u8"エディターモード");
		}
		else
		{
			ImGui::Text(u8"ゲームモード");
		}
		*/

		ImGui::LabelText("FPS", "%f", 1.0f / KdTime::GetInstance().GetDeltaTime());

		// ImGuizmo
		if (ImGui::CollapsingHeader("Gizmo", ImGuiTreeNodeFlags_DefaultOpen))
		{
			if (ImGui::RadioButton("Local", GizmoMode == ImGuizmo::LOCAL)) {
				GizmoMode = ImGuizmo::LOCAL;
			}
			ImGui::SameLine();
			if (ImGui::RadioButton("World", GizmoMode == ImGuizmo::WORLD)) {
				GizmoMode = ImGuizmo::WORLD;
			}

			if (ImGui::RadioButton(u8"移動", GizmoOperation == ImGuizmo::TRANSLATE)) {
				GizmoOperation = ImGuizmo::TRANSLATE;
			}
			ImGui::SameLine();
			if (ImGui::RadioButton(u8"回転", GizmoOperation == ImGuizmo::ROTATE)) {
				GizmoOperation = ImGuizmo::ROTATE;
			}
			ImGui::SameLine();
			if (ImGui::RadioButton(u8"拡大", GizmoOperation == ImGuizmo::SCALE)) {
				GizmoOperation = ImGuizmo::SCALE;
			}
		}
	}
	ImGui::End();

	// Inspectorウィンドウ
	//===========================
	if (ImGui::Begin("Inspector"))
	{
		// ----------------------------------------------------
		// インスペクタ表示ターゲットの更新判定
		// ロック中、またはSpaceキー押下中は更新しない
		// ----------------------------------------------------
		if (!m_isInspectorLocked && !ImGui::IsKeyDown(ImGuiKey_Space))
		{
			m_inspectorTarget = SelectObj;
		}

		// ----------------------------------------------------
		// インスペクタ・ロック設定
		// ----------------------------------------------------
		bool isLocked = m_isInspectorLocked;
		if (isLocked) {
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.4f, 0.4f, 1.0f)); // ロック中は赤っぽく
		}
		ImGui::Checkbox(u8"Lock Inspector", &m_isInspectorLocked);
		if (isLocked) {
			ImGui::PopStyleColor();
		}

		ImGui::Separator();

		auto nowSelectedObj = m_inspectorTarget.lock();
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
	ImGui::End();

	//===========================
	// Hierarchyウィンドウ
	//===========================
	KdFramework::GetInstance().GetScene()->Editor_ImGui();

	//===========================
	// ログウィンドウ
	//===========================
	m_logWindow.ImGuiUpdate("Log Window");

	//===========================
	// GameViewウィンドウ
	//===========================
	// エディターモード時は、ゲーム画面を表示
	if (KdEditorData::GetInstance().m_editorMode)
	{
		if (ImGui::Begin("Game View", 0, 0))
		{
			auto tex = KdFramework::GetInstance().m_renderingData.m_resultTex;
			ImVec2 wSize = ImGui::GetContentRegionAvail();

			// 幅が有効な場合のみ、高さやビュー情報を更新する
			if (wSize.x > 0.0f && tex)
			{
				wSize.y = wSize.x / tex->GetAspectRatio();
				ImGui::Image((ImTextureID)tex->GetSRView().Get(), { wSize.x, wSize.y });

				// 有効な値のときだけ保存（0で上書きしない）
				KdEditorData::GetInstance().m_gameViewPos = ImGui::GetItemRectMin();
				KdEditorData::GetInstance().m_gameViewSize = { wSize.x, wSize.y };
			}
		}
		ImGui::End();
	}
	//else
	//{
	//	// ゲームモード時は全画面
	//	ImGuiIO& io = ImGui::GetIO();
	//	if (io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
	//	{
	//		KdEditorData::GetInstance().m_gameViewPos = { 0, 0 };
	//		KdEditorData::GetInstance().m_gameViewSize = io.DisplaySize;
	//	}
	//	
	//}

	//===========================
	// シェーダーウィンドウ
	//===========================
	if (ImGui::Begin("Render Settings", 0, 0))
	{
		// 
		KdRenderSettings::GetInstance().Editor_ImGui();

		if (ImGui::CollapsingHeader("Shadow Map Debug"))
		{
			// 現在描画に使用されているScreenDataを取得
			auto targetScreenData = KdFramework::GetInstance().m_renderingData.m_currentScreenData;
			if (!targetScreenData) targetScreenData = m_screenData;

			if (targetScreenData)
			{
				ImGui::Text("CSM Settings");
				ImGui::SliderInt("Cascade Count", &targetScreenData->m_csmCount, 1, 3);
				ImGui::DragFloat("Split 1 (Near)", &targetScreenData->m_csmSplits[1], 0.1f, targetScreenData->m_csmSplits[0], targetScreenData->m_csmSplits[2]);
				ImGui::DragFloat("Split 2 (Mid)", &targetScreenData->m_csmSplits[2], 0.1f, targetScreenData->m_csmSplits[1], targetScreenData->m_csmSplits[3]);
				ImGui::DragFloat("Split 3 (Far)", &targetScreenData->m_csmSplits[3], 1.0f, targetScreenData->m_csmSplits[2], 2000.0f);

				ImGui::Separator();

				// KdEditorDataが持っているScreenDataを使用する
				auto shadowMap = targetScreenData->GetDirLightShadowMapTex();
				if (shadowMap)
				{
					const auto& srvArray = shadowMap->GetSRViewArray();
					float windowWidth = ImGui::GetContentRegionAvail().x;
					int count = (int)srvArray.size();
					float spacing = ImGui::GetStyle().ItemSpacing.x;
					// スペース分を引いて、個数で割る
					float imgSize = (windowWidth - spacing * (count - 1)) / count;

					for (size_t i = 0; i < srvArray.size(); ++i)
					{
						if (i > 0) ImGui::SameLine();
						ImGui::BeginGroup();
						ImGui::Text("Cascade %d", i);
						ImGui::Image((ImTextureID)srvArray[i].Get(), { imgSize, imgSize });
						ImGui::EndGroup();
					}
				}
			}
		}
		ImGui::End();
	}



	// AssetManager
	if (ImGui::Begin("Asset Manager", 0, 0))
	{
		KdAssetManager::GetInstance().Editor_ImGui();
	}
	ImGui::End();

}

#include <fstream>
#include <filesystem>
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")

// プロジェクトのルートを探すヘルパー

// 保存時だけ将来のクラス名を名乗る仮置きコンポーネント
class KdPendingComponent : public KdScriptComponent {
public:
	std::string m_targetClassName;
	void Serialize(nlohmann::json& outJson) const override {
		KdScriptComponent::Serialize(outJson);
		outJson["ClassName"] = m_targetClassName; // 本来の名前を書き込む
	}
};

void KdEditorData::CreateNewScript(const std::string& scriptName, const std::shared_ptr<KdGameObject>& target)
{
	std::string appDir = FindAppDir();
	if (appDir.empty()) return; // 失敗

	// パスとファイル名の分離
	std::filesystem::path p(scriptName);
	std::string className = p.stem().string();							// クラス名 (例: aaaa)
	std::string subDir = p.parent_path().generic_string();				// サブフォルダ (例: Text)
	std::string vcxprojSubDir = p.parent_path().string();				// Windows形式のサブパス用
	if (!vcxprojSubDir.empty()) vcxprojSubDir += "\\";

	// 保存先ディレクトリの構築
	std::string scriptsBaseDir = appDir + "/Src/0_App/Scripts/";
	std::string destDir = scriptsBaseDir + subDir;
	if (!std::filesystem::exists(destDir))
	{
		std::filesystem::create_directories(destDir);
	}

	// 各種ファイルパス
	std::string tplCpp = scriptsBaseDir + "ScriptComponentTemplate.cpp";
	std::string tplH = scriptsBaseDir + "ScriptComponentTemplate.h";
	std::string outCpp = destDir + "/" + className + ".cpp";
	std::string outH = destDir + "/" + className + ".h";

	auto replaceAll = [](std::string& str, const std::string& from, const std::string& to) {
		size_t start_pos = 0;
		while ((start_pos = str.find(from, start_pos)) != std::string::npos) {
			str.replace(start_pos, from.length(), to);
			start_pos += to.length();
		}
		};

	// UI上のカテゴリ名 (フォルダ構成に連動させる)
	std::string category = "Component/Script";
	if (!subDir.empty()) {
		category += "/" + subDir;
	}

	// テンプレ読み込み & 置換 & 書き出し
	auto processFile = [&](const std::string& inPath, const std::string& outPath) {
		std::ifstream ifs(inPath, std::ios::binary);
		if (!ifs) return;
		std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
		ifs.close();

		replaceAll(content, "#InputName", className);
		replaceAll(content, "Component/Script", category);

		std::ofstream ofs(outPath, std::ios::binary);
		ofs << content;
		ofs.close();
		};

	processFile(tplCpp, outCpp);
	processFile(tplH, outH);

	// Windows形式の物理パスに統一
	std::string relativePath = "Src\\0_App\\Scripts\\" + vcxprojSubDir + className;

	// vcxprojへの注入
	std::string projPath = appDir + "/Application.vcxproj";
	std::ifstream pIfs(projPath, std::ios::binary);
	if (pIfs) {
		std::string pCont((std::istreambuf_iterator<char>(pIfs)), std::istreambuf_iterator<char>());
		pIfs.close();

		std::string extra = "\r\n  <ItemGroup>\r\n    <ClCompile Include=\"" + relativePath + ".cpp\" />\r\n  </ItemGroup>\r\n  <ItemGroup>\r\n    <ClInclude Include=\"" + relativePath + ".h\" />\r\n  </ItemGroup>\r\n";

		size_t projEnd = pCont.find("</Project>");
		if (projEnd != std::string::npos) {
			pCont.insert(projEnd, extra);

			std::ofstream pOfs(projPath, std::ios::binary);
			pOfs << pCont;
		}
	}

	// filtersへの注入
	std::string filterPath = appDir + "/Application.vcxproj.filters";
	std::ifstream fIfs(filterPath, std::ios::binary);
	if (fIfs) {
		std::string fCont((std::istreambuf_iterator<char>(fIfs)), std::istreambuf_iterator<char>());
		fIfs.close();

		// フィルタ名 (VSソリューションエクスプローラー内でのフォルダ名)
		std::string filterName = "0_App\\Scripts";
		if (!vcxprojSubDir.empty()) {
			filterName += "\\" + vcxprojSubDir;
			if (filterName.back() == '\\') filterName.pop_back();
		}

		// --- フィルタ定義そのものが存在するか確認し、なければ追加する ---
		std::string searchPat = "<Filter Include=\"" + filterName + "\">";
		if (fCont.find(searchPat) == std::string::npos)
		{
			// 最初の </ItemGroup> (通常はフィルタ定義セクションの終わり) を探す
			size_t firstGroupEnd = fCont.find("</ItemGroup>");
			if (firstGroupEnd != std::string::npos)
			{
				KdGuid guid;
				std::string filterDef = "    <Filter Include=\"" + filterName + "\">\r\n      <UniqueIdentifier>{" + guid.ToString() + "}</UniqueIdentifier>\r\n    </Filter>\r\n  ";
				fCont.insert(firstGroupEnd, filterDef);
			}
		}

		// --- ファイルの所属指定を追加 ---
		std::string extraF = "\r\n  <ItemGroup>\r\n    <ClCompile Include=\"" + relativePath + ".cpp\">\r\n      <Filter>" + filterName + "</Filter>\r\n    </ClCompile>\r\n  </ItemGroup>\r\n  <ItemGroup>\r\n    <ClInclude Include=\"" + relativePath + ".h\">\r\n      <Filter>" + filterName + "</Filter>\r\n    </ClInclude>\r\n  </ItemGroup>\r\n";

		size_t fEnd = fCont.find("</Project>");
		if (fEnd != std::string::npos) {
			fCont.insert(fEnd, extraF);
			std::ofstream fOfs(filterPath, std::ios::binary);
			fOfs << fCont;
		}
	}

	// 生成されたファイルをOSのデフォルトエディタ（VS等）で開く
	ShellExecuteA(NULL, "open", outH.c_str(), NULL, NULL, SW_SHOW);
	ShellExecuteA(NULL, "open", outCpp.c_str(), NULL, NULL, SW_SHOW);

	// 作成と同時にGameObjectに追加するための「型」のランタイム偽装登録
	if (target)
	{
		KdClassAssembly::Node node;
		node.Tag = category;
		node.CreateProc = [className]() -> void* {
			auto p = new KdPendingComponent();
			p->m_targetClassName = className;
			return p;
			};
		// 現在のメモリ上での工場に、新しいクラス名で無理やり登録（上書き）
		KdClassAssembly::GetAssemblies()[className] = node;

		// これで AddComponent が成功し、GameObjectのリストに載る。
		target->AddComponent(className);
	}
}

void KdEditorData::OpenScriptFile(const std::string& className)
{
	std::string appDir = FindAppDir();
	if (appDir.empty()) return;

	std::filesystem::path scriptsDir = appDir + "/Src/0_App/Scripts";
	if (!std::filesystem::exists(scriptsDir)) return;

	bool found = false;

	// 再帰的に検索して該当する名前のファイルを探す
	try
	{
		for (const auto& entry : std::filesystem::recursive_directory_iterator(scriptsDir))
		{
			if (!entry.is_regular_file()) continue;

			std::string stem = entry.path().stem().string();
			if (stem == className)
			{
				std::string ext = entry.path().extension().string();
				if (ext == ".h" || ext == ".cpp")
				{
					ShellExecuteA(NULL, "open", entry.path().string().c_str(), NULL, NULL, SW_SHOW);
					found = true;
				}
			}
		}
	}
	catch (...)
	{
		// 検索エラー
	}

	if (!found)
	{
		std::string msg = u8"スクリプトファイルが見つかりませんでした: " + className;
		KdEditorData::GetInstance().m_logWindow.AddLog(msg.c_str());
	}
}


#else
void KdEditorData::Initialize()
{
	LoadConfig();

	// 前回開いていたシーンがあれば自動ロード
	if (m_lastSceneGuid.empty() == false)
	{
		std::string scenePath = KdAssetManager::GetInstance().GetFilePathWithGuid(m_lastSceneGuid);
		if (scenePath.empty() == false && std::filesystem::exists(scenePath))
		{
			KdFramework::GetInstance().GetScene()->LoadFromFile(scenePath);
		}
	}
}
#endif
