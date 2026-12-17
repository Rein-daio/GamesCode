#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class KdGameObject;

/// <summary>
/// ミサイル制御コンポーネント
/// 対象へ向かって追尾・飛行し、命中時に爆発（Bom）を生成する弾丸スクリプト
/// ホーミングモード: 追跡(Continuous), 初回のみ向く(InitialOnce), 無し(None)
/// </summary>
class Misairu : public KdScriptComponent
{
public:
	// ホーミングモード列挙型
	enum class HomingMode
	{
		None        = 0, // 直進
		InitialOnce = 1, // 初回のみターゲットを向く（以降直進）
		Continuous  = 2  // 継続追尾
	};

	// ============================================================
	// コンストラクタ / デストラクタ
	// ============================================================
	Misairu() = default;
	~Misairu() override = default;

	// ============================================================
	// ライフサイクルイベント
	// ============================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void HeavyUpdate() override;
	void LateUpdate() override;

	// ============================================================
	// エディタ / シリアライズ
	// ============================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

	// ============================================================
	// 初期化・パラメータ設定API
	// ============================================================
	/// <summary>継続ホーミング（Continuous）としてセットアップ</summary>
	void Setup(KdGameObject* pTarget);

	/// <summary>ホーミングモード指定でセットアップ</summary>
	void Setup(KdGameObject* pTarget, HomingMode mode);

	/// <summary>直進発射セットアップ（ターゲット不要）</summary>
	void SetupStraight(const Math::Vector3& forward, float speed = 30.0f, float lifeTime = 5.0f);

private:
	// ============================================================
	// 内部処理関数
	// ============================================================
	/// <summary>爆発オブジェクトを生成して自身を破棄</summary>
	void Explode();

	/// <summary>Transformから進行方向（Forward）を初期化</summary>
	void InitForwardFromTransform();
	void UpdateSuck();
	void SpawnVoxelExplosion();

	/// <summary>SoundManager 上の効果音を鳴らす（Player::PlaySE と同じ形）</summary>
	void PlaySE(const std::string& name, bool loop = false);

private:
	// ============================================================
	// メンバ変数
	// ============================================================
	KdGameObject* m_target   = nullptr;                 // 追尾ターゲットオブジェクト
	KdGameObject* m_scoreObj = nullptr;                 // スコア表示オブジェクト参照
	KdGameObject* m_pSoundObj = nullptr;                 // SoundManager 参照を保持
	Math::Vector3 m_forward  = { 0.0f, 0.0f, 1.0f };    // 進行方向ベクトル
	float         m_speed    = 30.0f;                   // 飛行速度
	float         m_turnRatio = 0.75f;                   // 追尾旋回補間率

	float m_lifeTime    = 5.0f;                         // 生存寿命（秒）
	float m_homingTimer = 0.0f;                         // ホーミング経過タイマー

	// ホーミングモード
	HomingMode m_homingMode        = HomingMode::Continuous; // 設定上のホーミングモード
	HomingMode m_activeHomingState = HomingMode::Continuous; // 実行時の現在ホーミング状態
	bool       m_useInitialForward = false;                  // 明示的な初期forward使用フラグ

	KdRefPrefab m_bomPrefab;                            // 爆発エフェクトPrefab参照
	float       m_debugDist = 0.0f;                     // デバッグ用ターゲット距離

	// 破片飛散パラメータ
	int   m_voxelDropCount    = 10;                     // 放出ボクセル数
	float m_voxelDropRadius   = 6.0f;                   // 放出開始半径
	float m_voxelExplodePower = 8.0f;                   // 破片初速係数
};