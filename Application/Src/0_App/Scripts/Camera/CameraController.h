#pragma once

#include "Component/KdScriptComponent.h"

/// <summary>
/// カメラコントローラーコンポーネント
/// 指定ターゲットオブジェクトにオフセット付きで追従し、マウス操作による水平回転を行う
/// </summary>
class CameraController : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	CameraController() = default;
	~CameraController() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 公開制御・情報取得API
	//=========================================================
	/// <summary>追従対象のゲームオブジェクトを設定</summary>
	void SetTarget(const KdRefGameObject& target) { m_targetObject = target; }

	/// <summary>ターゲットからのオフセット位置を設定</summary>
	void SetOffset(const KdVector3& offset) { m_offset = offset; }

	/// <summary>現在の水平回転角（度）を取得</summary>
	float GetAngleY() const { return m_angleYDeg; }

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	//=========================================================
	// 内部処理
	//=========================================================
	/// <summary>マウス入力によるモード切り替えおよび回転量の加算</summary>
	void ProcessMouseInput();

	/// <summary>ターゲットの位置および回転を考慮してカメラ位置を更新</summary>
	void UpdateTransform();

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultOffsetX     = 0.0f;   // 追従オフセット初期値 X
	static constexpr float kDefaultOffsetY     = 1.0f;   // 追従オフセット初期値 Y
	static constexpr float kDefaultOffsetZ     = -5.0f;  // 追従オフセット初期値 Z
	static constexpr float kDefaultRotateSpeed = 0.15f;  // マウス回転感度の初期値

	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefGameObject m_targetObject;                                                    // 追従対象オブジェクト参照
	KdVector3       m_offset       = { kDefaultOffsetX, kDefaultOffsetY, kDefaultOffsetZ }; // ターゲットからのオフセット位置
	float           m_angleYDeg    = 0.0f;                                             // Y軸回転角度（度）
	float           m_rotateSpeed  = kDefaultRotateSpeed;                              // マウス回転感度
};
