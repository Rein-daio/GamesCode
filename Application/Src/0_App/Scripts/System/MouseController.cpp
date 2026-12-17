#include "KdFramework.h"
#include "MouseController.h"
#include "0_App/main.h"

SetClassAssembly(MouseController, "Component/Script/System");

namespace
{
	const char* const kPauseObjectName    = "Pouse";      // ポーズ画面オブジェクト名
	const char* const kGameSceneFileName  = "Game.scene"; // カーソル制御の対象となるシーンのファイル名
	const char* const kTutorialSceneFileName  = "Tutorial.scene"; // カーソル制御の対象となるシーンのファイル名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void MouseController::Awake()
{
	KdComponent::Awake();
}

void MouseController::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto pauseObject = scene->Find(kPauseObjectName);
	if (pauseObject)
	{
		m_pauseObject = pauseObject;
	}

	SetCursorState(false);
}

void MouseController::Update()
{
	KdComponent::Update();

	auto& input = KdInput::GetInstance();
	auto& mouse = input.GetMouse();
	auto& keyboardTracker = input.GetKeyboardTracker();

	// デバッグ用（F7でカーソル表示 / F8で非表示）
	if (keyboardTracker.pressed.F7)
	{
		isShow = true;
		SetCursorState(true);
	}

	if (keyboardTracker.pressed.F8)
	{
		isShow = false;
		SetCursorState(false);
	}

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	const std::string path =
		KdAssetManager::GetInstance().GetFilePathWithGuid(
			scene->GetSceneGuid());

	// Game.sceneのみ制御
	if (path.find(kGameSceneFileName) == std::string::npos&& path.find(kTutorialSceneFileName) == std::string::npos)
	{
		
			SetCursorState(true);
		
		
		return;
	}


	if (KdEditorData::GetInstance().m_editorMode)
	{
		//SetCursorState(true);
		return;
	}

	bool isPaused = false;

	if (m_pauseObject)
	{
		isPaused = m_pauseObject->IsEnable();
	}
	if (!isShow)
	{
		SetCursorState(isPaused);
	}
	// Relative時だけ中央固定
	if (mouse.GetState().positionMode == DirectX::Mouse::MODE_RELATIVE)
	{
		CenterCursorInWindow();
	}
}

void MouseController::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 内部処理
//=========================================================
void MouseController::SetCursorState(bool isVisible)
{
	// 表示/非表示（ShowCursor）はここでは呼ばない。Mouse::SetMode が内部で切り替える。
	// モードは毎フレーム指定する（同じモードなら何も起きない）
	KdInput::GetInstance().GetMouse().SetMode(
		isVisible ? DirectX::Mouse::MODE_ABSOLUTE : DirectX::Mouse::MODE_RELATIVE);

	SyncCursorCounter();
}

void MouseController::SyncCursorCounter()
{
	// 今のモード（このフレームの入力状態）に合わせた目標値: 相対=-1（非表示） / 絶対=0（表示）
	const bool isRelative =
		KdInput::GetInstance().GetMouseState().positionMode == DirectX::Mouse::MODE_RELATIVE;
	const int target = isRelative ? -1 : 0;

	// 現在値を読む（ShowCursor は変更後の値を返すので、-1してから+1して元に戻す）
	ShowCursor(false);
	int count = ShowCursor(true);

	for (int i = 0; i < 64 && count < target; ++i) count = ShowCursor(true);
	for (int i = 0; i < 64 && count > target; ++i) count = ShowCursor(false);
}

void MouseController::ReleaseCursor()
{
	KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);
	ClipCursor(nullptr); // 念のため移動範囲の制限も解く
}

void MouseController::LockCursor()
{
	KdInput::GetInstance().GetMouse().SetMode(DirectX::Mouse::MODE_RELATIVE);
}

void MouseController::CenterCursorInWindow()
{
	HWND windowHandle = Application::GetInstance().m_window.GetWndHandle();
	if (!windowHandle) return;

	RECT clientRect;
	GetClientRect(windowHandle, &clientRect);

	POINT center;
	center.x = (clientRect.right - clientRect.left) / 2;
	center.y = (clientRect.bottom - clientRect.top) / 2;

	ClientToScreen(windowHandle, &center);
	SetCursorPos(center.x, center.y);
}
