#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class Player;

/// <summary>
/// チャージゲージUI制御コンポーネント
/// プレイヤーのエネルギー比率に応じてゲージフレームのXスケールを伸縮させる
/// </summary>
class Charge : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Charge() = default;
	~Charge() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultBaseScaleX = 3.0f; // ゲージフレームの基本スケールXの初期値

	//=========================================================
	// メンバ変数
	//=========================================================
	std::weak_ptr<Player> m_player;                      // 参照キャッシュ用プレイヤー
	KdRefGameObject       m_gaugeFrame;                  // スケールを変化させるゲージフレームオブジェクト
	float                 m_baseScaleX = kDefaultBaseScaleX; // ゲージフレームの基本スケールX
};
