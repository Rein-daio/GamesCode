#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class CameraZoon;

/// <summary>
/// プレイヤーカメラ制御コンポーネント
/// プレイヤーのスケール・姿勢およびマウス操作に基づき、CameraZoonプリセットと連動して実カメラを追従制御する
/// </summary>
class PlayerCamera : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	PlayerCamera() = default;
	~PlayerCamera() override = default;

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
	/// <summary>現在の水平回転角（度）を取得</summary>
	float GetRotAngleY() const { return m_rotationAngleYDeg; }

	/// <summary>水平回転角（度）を設定</summary>
	void SetRotAngleY(float deg) { m_rotationAngleYDeg = deg; }

	/// <summary>追従対象のオブジェクトを設定</summary>
	void SetTargetObject(const KdRefGameObject& target) { m_targetObject = target; }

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
	/// <summary>マウス相対移動量による水平回転角の更新</summary>
	void ProcessMouseInput();

	/// <summary>ターゲット追従およびカメラ姿勢の合成・適用</summary>
	void UpdateCameraTransform();

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultShiftOffsetY     = 10.0f;  // 位置オフセット初期値 Y
	static constexpr float kDefaultShiftOffsetZ     = -10.0f; // 位置オフセット初期値 Z
	static constexpr float kDefaultRotationAngleXDeg = 60.0f; // 垂直回転角度の初期値（度）
	static constexpr float kDefaultSizeFollowMul    = 1.0f;   // サイズ追従感度の初期値
	static constexpr float kDefaultMinSizeFactor    = 1.0f;   // 最小サイズ係数の初期値

	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefGameObject m_targetObject;                       // 追従対象（プレイヤー等）参照
	KdGameObject*   m_mainCameraObject = nullptr;         // 実カメラ「MainCamera」オブジェクト参照
	KdVector3       m_shiftOffset = { 0.0f, kDefaultShiftOffsetY, kDefaultShiftOffsetZ }; // 計算後の適用位置オフセット

	float           m_rotationAngleYDeg = 0.0f;                     // 水平回転角度（度）
	float           m_rotationAngleXDeg = kDefaultRotationAngleXDeg; // 垂直回転角度（度）
	float           m_sizeFollowMul     = kDefaultSizeFollowMul;     // ターゲットサイズ追従感度
	float           m_minSizeFactor     = kDefaultMinSizeFactor;     // 最小サイズ係数
};
