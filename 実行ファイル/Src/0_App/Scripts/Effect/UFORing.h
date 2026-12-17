#pragma once

#include "Component/KdScriptComponent.h"

// 前方宣言
class Player;
class VoxelManager;
class KdVoxelizerComponent;
class KdColliderComponent;

/// <summary>
/// UFOリングエフェクトコンポーネント
/// プレイヤーの足元に追従・降下し、周囲のボクセルや破片を吸引・破壊するエフェクト
/// </summary>
class UFORing : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	UFORing() = default;
	~UFORing() override = default;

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
	/// <summary>追従対象のプレイヤーオブジェクトを設定</summary>
	void SetPlayer(std::shared_ptr<KdGameObject> player) { m_player = player; }

	/// <summary>リングの残り生存時間を取得</summary>
	float GetLifetime() const { return m_lifetime; }

	/// <summary>吸引時のスケール加算値を設定</summary>
	void SetSuckupScale(const KdVector3& scale) { m_suckupScale = scale; }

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
	/// <summary>生存時間タイマーの更新と寿命時の自動破棄</summary>
	void UpdateLife();

	/// <summary>吸引対象オブジェクト（ボクセル・破片等）との当たり判定と吸引コンポーネント付与</summary>
	void SuckupCollisionPhase();

	/// <summary>破壊可能オブジェクトとの接触判定と破壊処理</summary>
	void BreakCollisionPhase();

	/// <summary>リングの追従移動・拡大スケール更新</summary>
	void UpdateRingMove();

	/// <summary>コリジョン形状のサイズ更新</summary>
	void UpdateHitRingMove();

	/// <summary>マテリアルカラーのアニメーション更新</summary>
	void UpdateColor();

	/// <summary>SoundManager 上の効果音を鳴らす（Player::PlaySE と同じ形）</summary>
	void PlaySE(const std::string& name);

	/// <summary>SuckPiece単体を1個のボクセルオブジェクトに変換</summary>
	std::shared_ptr<KdGameObject> ConvertSuckPieceToVoxel(const std::shared_ptr<KdGameObject>& suckPieceObject);

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultLifetime       = 1.5f; // エフェクトの生存時間の初期値（秒）
	static constexpr int   kDefaultBreakChance    = 1;    // 確率的破壊制御用カウンタの初期値

	//=========================================================
	// メンバ変数
	//=========================================================
	// コンポーネント・オブジェクト参照
	KdRefComponent<KdColliderComponent>   m_ringCollider;        // リングコライダー参照
	std::shared_ptr<KdGameObject>         m_player;              // 追従対象プレイヤー
	KdGameObject*                         m_mapObject   = nullptr; // マップオブジェクト
	KdGameObject*                         m_soundObject = nullptr; // サウンドオブジェクト
	std::shared_ptr<VoxelManager>         m_voxelManager;        // ボクセルマネージャー
	std::shared_ptr<KdVoxelizerComponent> m_voxelizer;           // ボクセライザーコンポーネント

	// 制御パラメータ・実行時状態
	float         m_lifetime      = kDefaultLifetime;    // エフェクトの生存時間（秒）
	bool          m_isBreak       = false;               // 破壊実行フラグ
	int           m_breakChance   = kDefaultBreakChance; // 確率的破壊制御用カウンタ
	float         m_breakInterval = 0.0f;                // 破壊判定インターバルタイマー
	Math::Vector3 m_suckupScale   = { 0.0f, 0.0f, 0.0f }; // 吸引時スケール補正値


};
