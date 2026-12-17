#pragma once

#include "Component/KdScriptComponent.h"

/// <summary>
/// ロードシーン管理コンポーネント
/// ロード画面用オブジェクトの生成および全オブジェクトの初期化完了後の破棄を制御する
/// </summary>
class LoadScene : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	LoadScene() = default;
	~LoadScene() override = default;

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
	bool IsInitComponent() const override { return true; }

private:
	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefAsset    m_loadObject;                           // ロードオブジェクトPrefab参照
	KdGameObject* m_loadObjectInstance = nullptr;         // 生成したロードオブジェクトのインスタンス
	bool          m_isLoadObjectInstantiated = false;     // 生成・破棄完了フラグ
};
