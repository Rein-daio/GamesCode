#pragma once

#include "Component/KdScriptComponent.h"

/// <summary>
/// スタービームエフェクト制御スクリプト
/// 吸引したボクセルを発射した際のエフェクトモデルを制御し、
/// ランダムな鮮やかな色への着色および発射完了時の自動破棄を行う
/// </summary>
class StarBeam : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	StarBeam() = default;
	~StarBeam() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 公開制御API（Player側から設定）
	//=========================================================
	/// <summary>ビームの進行方向を設定（自動正規化）</summary>
	void SetDirection(const KdVector3& direction);

	/// <summary>ビームの長さを設定</summary>
	void SetLength(float length);

	/// <summary>持続時間（安全弁タイマー）を設定</summary>
	void SetDuration(float seconds);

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
	/// <summary>モデルのマテリアルにランダムな鮮やか色（HSVベース）を適用</summary>
	void ApplyRandomMaterialColor();

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultLength   = 500.0f; // ビーム長の初期値
	static constexpr float kDefaultDuration = 3.0f;   // 最大寿命（安全弁）の初期値（秒）

	//=========================================================
	// メンバ変数
	//=========================================================
	KdVector3 m_direction = { 0.0f, 0.0f, 1.0f }; // 進行方向
	float     m_length    = kDefaultLength;       // ビーム長
	float     m_duration  = kDefaultDuration;     // 最大寿命（安全弁）
	float     m_timer     = 0.0f;                 // 残り生存時間タイマー
};
