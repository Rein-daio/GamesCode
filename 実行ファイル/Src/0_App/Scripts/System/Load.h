#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class KdTweenController;
class KdSoundComponent;

/// <summary>
/// ロード画面制御コンポーネント
/// シーン内全オブジェクトの初期化完了を監視し、ロードアニメーションの終了を制御する
/// </summary>
class Load : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Load() = default;
	~Load() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 公開判定API
	//=========================================================
	/// <summary>Load自身を除く全オブジェクトが初期化済みかを判定</summary>
	bool AreOtherObjectsInitialized() const;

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
	KdRefComponent<KdTweenController> m_tweenController; // ロードアニメーション制御
	KdGameObject* m_pSoundObj = nullptr; // SoundManager（Prefab内のためシーンから名前で取得する）
	int m_soundRetryFrame = 0;           // 見つかるまで30フレームごとに探し直す
	bool m_bgmStarted = false;           // ロード中BGMを鳴らしたか
};
