#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class KdColliderComponent;
class KdAnimationComponent;

/// <summary>
/// 爆発エフェクト・当たり判定制御スクリプト
/// ミサイルの着弾時等に生成され、時間経過・ヒット判定に応じて消滅する
/// </summary>
class Bom : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Bom() = default;
	~Bom() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 制御・情報取得API
	//=========================================================
	/// <summary>
	/// 爆発パラメータの初期セットアップ
	/// </summary>
	/// <param name="damage">爆発の威力（ダメージ量）</param>
	void Setup(float damage);

	/// <summary>
	/// 爆発マテリアルのカラーアニメーションを更新
	/// </summary>
	void UpdateColor();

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
	/// <summary>
	/// 爆発の持続時間・ヒット判定処理を更新
	/// </summary>
	/// <param name="dt">フレーム経過時間</param>
	void UpdateExplosion(float dt);

	/// <summary>
	/// 爆発オブジェクトの拡大アニメーションを更新
	/// </summary>
	/// <param name="dt">フレーム経過時間</param>
	void UpdateScale(float dt);

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultDamage          = 1.0f; // 爆発ダメージ量の初期値
	static constexpr float kDefaultExplodeDuration = 1.0f; // 爆発持続時間の初期値（秒）

	//=========================================================
	// メンバ変数
	//=========================================================
	// 爆発威力・時間パラメータ
	float m_damage          = kDefaultDamage;          // 爆発ダメージ量
	float m_explodeTimer    = kDefaultExplodeDuration; // 当たり判定を残す残り時間（秒）
	float m_explodeTimerMax = kDefaultExplodeDuration; // 爆発持続時間の最大値（秒）
	bool  m_isHitPlayer     = false;                   // プレイヤーにヒットしたか

	// コンポーネント・オブジェクト参照
	KdRefComponent<KdColliderComponent>  m_damageArea;         // ダメージ判定用コライダー
	KdRefComponent<KdAnimationComponent> m_animationComponent; // 爆発アニメーション
	KdGameObject*                        m_scoreObject = nullptr; // スコアテキストオブジェクト
};
