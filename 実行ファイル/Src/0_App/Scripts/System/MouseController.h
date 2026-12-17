#pragma once

#include "Component/KdComponent.h"

/// <summary>
/// マウスカーソル制御コンポーネント
/// ポーズ画面の有効/無効状態に応じたカーソル表示・非表示の切り替えを制御する
/// </summary>
class MouseController : public KdComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	MouseController() = default;
	~MouseController() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

public:
	/// <summary>マウスの固定を解除してカーソルを表示する（リザルト遷移の直前などに呼ぶ）</summary>
	static void ReleaseCursor();

	/// <summary>マウスを固定（相対モード）してカーソルを消す（ポーズから再開した時などに呼ぶ）</summary>
	static void LockCursor();

private:
	//=========================================================
	// 内部処理
	//=========================================================
	/// <summary>
	/// カーソルを出すか（ABSOLUTE）固定して消すか（RELATIVE）を毎フレーム指定する。
	/// 同じモードを何度指定しても害はなく、他のスクリプトがモードを変えても毎フレーム元に戻る
	/// </summary>
	void SetCursorState(bool isVisible);

	/// <summary>
	/// ShowCursor の内部カウンタを、今のマウスモードに合う値にそろえる。
	/// DirectXTK の Mouse は SetMode で自分でも ShowCursor を呼ぶため、アプリ側で ShowCursor を
	/// 呼ぶと二重になってカウンタがずれ、カーソルが消えない／出ないことがある。
	/// （表示=0、消す=-1 に毎フレーム補正する）
	/// </summary>
	static void SyncCursorCounter();

	/// <summary>ウィンドウ中央へカーソルを固定</summary>
	void CenterCursorInWindow();

private:
	//=========================================================
	// メンバ変数
	//=========================================================
	KdGameObject* m_pauseObject     = nullptr; // ポーズ画面オブジェクト参照キャッシュ
	bool isShow = false;
};
