#pragma once

#include "Component/KdScriptComponent.h"

/// <summary>
/// 汎用ゲージUI制御コンポーネント
/// ゲージの現在値、最大値、表示割合（0.0〜1.0）および
/// フレームサイズの可変伸縮と常時表示/自動非表示を制御する
/// </summary>
class Gauge : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Gauge() = default;
	~Gauge() override = default;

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
	/// <summary>現在値を設定（上限は現在の最大値、割合は絶対最大値基準）</summary>
	void SetValue(float value);

	/// <summary>絶対上限（天井）を設定し、フレームサイズを連動伸縮</summary>
	void SetMax(float max);

	/// <summary>現在の最大値（表示基準値）を設定</summary>
	void SetCurrentMax(float currentMax);

	/// <summary>直接ゲージ割合（0.0〜1.0）を設定</summary>
	void SetPar(float par);

	/// <summary>ゲージの常時表示フラグを設定</summary>
	void SetShow(bool show = true) { m_isShow = show; }

	float GetMax() const { return m_maxValue; }
	float GetCurrentMax() const { return m_currentMaxValue; }
	float GetPar() const { return m_fillRatio; }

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
	/// <summary>フレームサイズを現在の最大値比率に応じて伸縮更新</summary>
	void UpdateFrameScale();

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultMaxValue         = 5.0f;  // 絶対上限値の初期値
	static constexpr float kDefaultCurrentMaxValue  = 5.0f;  // 現在の最大値の初期値
	static constexpr float kDefaultBaseFrameScaleX  = 3.25f; // フレーム基準スケールXの初期値
	static constexpr float kFrameScaleMinCurrentMax = 1.0f;  // この値以下の現在最大値ではフレームを伸縮しない

	//=========================================================
	// メンバ変数
	//=========================================================
	float m_fillRatio         = 0.0f;                    // 現在のゲージ割合（0.0〜1.0）
	float m_maxValue          = kDefaultMaxValue;        // 絶対上限値（天井）
	float m_currentMaxValue   = kDefaultCurrentMaxValue; // 現在の最大値（値クランプ基準）
	float m_baseFrameScaleX   = kDefaultBaseFrameScaleX; // フレームの基準スケールX

	KdRefGameObject m_fillGauge;      // ゲージ中身オブジェクト
	KdRefGameObject m_fillFlame;      // ゲージ外枠フレームオブジェクト
	bool            m_isShow = false; // 常時表示フラグ
};
