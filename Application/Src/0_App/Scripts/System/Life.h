#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class KdTextComponent;

/// <summary>
/// ライフ・リザルト制御コンポーネント
/// </summary>
class Life : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Life() = default;
	~Life() override = default;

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
	KdRefComponent<KdTextComponent> m_resultText;  // リザルト表示テキスト
	KdRefGameObject                 m_resultPanel; // リザルト表示画面オブジェクト
};
