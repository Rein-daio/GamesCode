#pragma once

#include "KdFramework.h"
#include "ImGuiHelper.h"

#ifdef _EDITOR_MODE_
class KdEditorData
{
public:
	// 選択GameObject
	std::weak_ptr<KdGameObject>		SelectObj;

	uint32_t	m_ScreenW = 1920;
	uint32_t	m_screenH = 1080;

    bool		m_editorMode = false;
	bool		m_showImGui = false;
	// デモウィンドウ表示フラグ（デフォルトはオフ。重い処理のため通常は無効にする）
	bool        m_showDemoWindow = false;

	bool m_isInspectorLocked = false;

	std::weak_ptr<KdGameObject> m_inspectorTarget;

	// エディターカメラ
	std::shared_ptr<KdGameObject>			m_cameraObject;
	std::shared_ptr<KdCameraComponent>		m_editorCamera;

	// ImGuizmo
	ImGuizmo::MODE			GizmoMode = ImGuizmo::LOCAL;
	ImGuizmo::OPERATION		GizmoOperation = ImGuizmo::TRANSLATE;

	ImVec2 m_gameViewPos = { 0, 0 };
	ImVec2 m_gameViewSize = { 1920, 1080 };

	// 画面データ
	std::shared_ptr<KdScreenData> m_screenData;

	// ログウィンドウ
	ImGuiLogWindow			m_logWindow;

	// ファイルを開くダイアログボックスを表示
	static bool OpenFileDialog(std::string& filepath, const std::string& title = "ファイルを開く", const char* filters = "全てのファイル\0*.*\0");
	static bool SaveFileDialog(std::string& filepath, const std::string& title = "ファイルを保存", const char* filters = "全てのファイル\0*.*\0", const std::string& defExt = "");

	void Initialize();
	void Update();
	void UpdateImGui();
	void ExportBuild();

	// スクリプト作成
	bool m_isOpenCreateScriptPopup = false;
	static void CreateNewScript(const std::string& scriptName, const std::shared_ptr<KdGameObject>& target);
	static void OpenScriptFile(const std::string& className);

	std::string m_lastSceneGuid = "";
	void LoadConfig();
	void SaveConfig();

private:
	KdEditorData() {}
	bool isSpeedUp = false;
	bool isSpeedShift = false;
	bool isCamShift = false;
public:
	static KdEditorData& GetInstance() {
		static KdEditorData instance;
		return instance;
	}
};
#else
// 非エディタモード用のスタブ定義
class KdEditorData
{
public:
	static KdEditorData& GetInstance() { static KdEditorData instance; return instance; }
	void Initialize();
	void Update() {}
	void UpdateImGui() {}
	void SaveConfig();
	void LoadConfig();
	bool m_editorMode = false;
	bool m_showImGui = false;

	// ビルドを通すためのスタブメンバ
	std::weak_ptr<KdGameObject>		SelectObj;
	std::shared_ptr<KdGameObject>	m_cameraObject;
	std::shared_ptr<KdCameraComponent> m_editorCamera;
	ImGuizmo::MODE			GizmoMode = (ImGuizmo::MODE)0;
	ImGuizmo::OPERATION		GizmoOperation = (ImGuizmo::OPERATION)0;
	ImVec2 m_gameViewPos = { 0, 0 };
	ImVec2 m_gameViewSize = { 1920, 1080 };
	std::shared_ptr<KdScreenData> m_screenData;
	ImGuiLogWindow m_logWindow;
	uint32_t m_ScreenW = 1920;
	uint32_t m_screenH = 1080;
	std::string m_lastSceneGuid = "";
	bool m_isOpenCreateScriptPopup = false;

	static bool OpenFileDialog(std::string&, const std::string& = "", const char* = "") { return false; }
	static bool SaveFileDialog(std::string&, const std::string& = "", const char* = "", const std::string& = "") { return false; }
	static void CreateNewScript(const std::string&, const std::shared_ptr<KdGameObject>&) {}
	static void OpenScriptFile(const std::string&) {}
	void ExportBuild();
};
#endif

