#pragma once

#include "Component/KdScriptComponent.h"

/// <summary>
/// チュートリアル・操作説明コメント表示スクリプト
/// ロード時や一定時間経過・キー入力でテキスト表示を順次切り替える
/// </summary>
class Comment : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Comment() = default;
	~Comment() override = default;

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
	static constexpr float kDefaultAutoAdvanceInterval = 10.0f; // コメント自動送りの間隔の初期値（秒）

	//=========================================================
	// メンバ変数
	//=========================================================
	std::vector<std::string>       m_comments; // 表示するコメント一覧
	std::weak_ptr<KdTextComponent> m_text;     // コメント描画用テキストコンポーネント

	int   m_commentIndex       = 0;                          // 現在表示中のコメント番号
	int   m_commentCount       = 0;                          // コメントの総数
	int   m_loopCount          = 0;                          // コメント一覧を一巡した回数
	float m_timer              = 0.0f;                       // 自動送り用タイマー（秒）
	float m_autoAdvanceInterval = kDefaultAutoAdvanceInterval; // 自動送りの間隔（秒）
	bool  m_isKeyPressed       = true;                      // 送り/戻しキーが押されたままか（連続入力防止）
};
