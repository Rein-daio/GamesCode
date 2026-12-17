#pragma once

#include "Component/KdScriptComponent.h"
#include "Component/KdColliderComponent.h"

/// <summary>
/// 直下照射型レーザーエフェクト制御コンポーネント
/// レイ判定によって長さを動的に決定し、着弾地点にインパクトエフェクト（LaserE）を表示・制御する
/// </summary>
class Laser : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Laser() = default;
	~Laser() override = default;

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
	/// <summary>
	/// 指定座標から真下に向けてレーザーを発射
	/// </summary>
	/// <param name="origin">発射原点座標</param>
	void Fire(const KdVector3& origin);

	/// <summary>スタック数（威力・太さ等）を設定</summary>
	void SetStackCount(int count) { m_stackCount = std::max(1, count); }

	/// <summary>追従対象のプレイヤーオブジェクトを設定</summary>
	void SetPlayer(std::shared_ptr<KdGameObject> player) { m_player = player; }

	/// <summary>照射が完了（終了）したかを取得</summary>
	bool IsEnd() const { return m_isEnd; }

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
	/// <summary>真下へレイキャストを行い、衝突点とオブジェクトを検出</summary>
	bool CastRay(const KdVector3& origin, float& outDistance, std::shared_ptr<KdGameObject>& outHitObject) const;

	/// <summary>ビーム本体のトランスフォーム（位置・長さ・太さ）を適用</summary>
	void ApplyBeam(float length, float thickness);

	/// <summary>着弾点インパクトエフェクトの位置・スケール・アニメーションを制御</summary>
	void ApplyImpact(bool isHit, const KdVector3& hitPosition, float thickness);

	/// <summary>着弾地点のコライダーと接触している破壊可能オブジェクトにダメージを与える</summary>
	void ApplyHitDamage();

	/// <summary>レーザー照射終了処理（消滅）</summary>
	void Finish();

	/// <summary>シーン内のインパクトオブジェクト（LaserE）を検索</summary>
	std::shared_ptr<KdGameObject> FindOrSpawnImpactObject();

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultMaxLength   = 50.0f;  // レイが何にも当たらなかった場合の最大長の初期値
	static constexpr float kDefaultExtendSpeed = 120.0f; // ビーム伸長速度の初期値（unit/sec）
	static constexpr float kDefaultMinDuration = 0.2f;   // 最低照射継続時間の初期値（秒）
	static constexpr float kDefaultFadeTime    = 0.15f;  // フェードアウト時間の初期値（秒）
	static constexpr float kDefaultThickness   = 1.0f;   // 基本の太さの初期値
	static constexpr float kDefaultHitInterval = 1.5f;   // ダメージ判定間隔の初期値（秒）

	//=========================================================
	// メンバ変数
	//=========================================================
	// 調整パラメータ（Editor / JSONシリアライズ対応）
	float m_maxLength   = kDefaultMaxLength;   // レイが何にも当たらなかった場合の最大長
	float m_extendSpeed = kDefaultExtendSpeed; // ビームが伸長する速度 (unit/sec)
	float m_minDuration = kDefaultMinDuration; // 最低照射継続時間（秒）
	float m_fadeTime    = kDefaultFadeTime;    // 照射終了時のフェードアウト時間（秒）
	float m_thickness   = kDefaultThickness;   // 基本の太さ
	float m_hitInterval = kDefaultHitInterval; // ダメージ判定の間隔（秒）
	float m_hitTimer    = 0.0f;                // ダメージ判定の残りクールダウン（秒）

	// コリジョン設定
	using MaskType = decltype(KdRayInfo::collisionMask);
	MaskType m_collisionMask = CollisionTags::BreakableObject;

	// 外部参照
	std::shared_ptr<KdGameObject> m_player;       // 追従対象プレイヤー
	KdRefPrefab                   m_impactPrefab; // インパクトエフェクトプレハブ参照
	std::weak_ptr<KdGameObject>   m_impactObject; // シーン上のインパクトオブジェクト

	// 実行時状態
	KdVector3 m_origin        = KdVector3::Zero; // 発射原点
	float     m_currentLength = 0.0f;            // 現在伸長している長さ
	float     m_timer         = 0.0f;            // 照射タイマー
	int       m_stackCount    = 1;               // チャージ/スタック数
	bool      m_isFiring      = false;           // 照射中フラグ
	bool      m_isEnd         = false;           // 終了フラグ

	// インパクトアニメーション制御状態
	bool m_isImpactHit        = false; // 着弾アニメーション再生開始済みか
	bool m_isImpactHalfPaused = false; // 50%進行地点で一時停止中か
	bool m_isImpactResumed    = false; // フェード開始に伴いアニメーションを再開したか
};
