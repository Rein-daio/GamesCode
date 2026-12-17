#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class Player;
class KdTextComponent;

/// <summary>
/// コンボ数UI表示コンポーネント
/// プレイヤーのコンボ数を監視し、一定数以上のコンボで "N COMBO!" テキストを表示する
/// </summary>
class Combo : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Combo() = default;
	~Combo() override = default;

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
	// メンバ変数
	//=========================================================
	std::weak_ptr<KdTextComponent> m_text;   // コンボ数描画用テキストコンポーネント
	std::weak_ptr<Player>          m_player; // 監視対象プレイヤー
};
