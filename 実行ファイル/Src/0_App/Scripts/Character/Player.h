#pragma once

#include "1_Framework/KdGameObject.h"


class KdOsmComponent;
class KdSoundComponent;
class Laser;
//=========================================================
// プレイヤー制御コンポーネント
// プレイヤーの移動、リング生成、エネルギー・ゲージ管理、StarBeam射撃を統合制御
//=========================================================
class Player : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Player() = default;
	~Player() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void HeavyUpdate() override;
	void LateUpdate() override;

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

	//=========================================================
	// 公開制御・情報取得API
	//=========================================================
	/// <summary>自爆を開始する（アニメ再生。アニメが一定割合を超えたら全破壊が始まる）</summary>
	//void StartSelfDestruct();

	/// <summary>アクティブなリングの個数を取得</summary>
	int GetRingCount() const { return static_cast<int>(m_rings.size()); }

	/// <summary>リングエフェクトを生成</summary>
	void SpawnRing();

	/// <summary>統合リソースにサイズ増加分をキューイング</summary>
	void SetSizeUp(float size) { m_playerSizeUp.push_back(size); }

	/// <summary>SoundManager 上の効果音を鳴らす（登録されていない名前は何も起きない）</summary>
	void PlaySE(const std::string& name);

	/// <summary>コンボカウントを加算</summary>
	void AddCombo()
	{
		m_comboCount++;
		if (m_comboCount > 999)
		{
			m_comboCount = 999;
		}
		m_power = m_powerCurrentMax;
	}

	// 倍率は上限付き（無制限だとスコアが破綻する）
	float GetComboMultiplier() const { return std::min(1.0f + m_comboCount * 0.05f, 10.0f + 5.0f * static_cast<float>(KdGameSettings::Get().GetScoreRate())); }
	int GetComboCount() const { return m_comboCount; }

	/// <summary>吸引ボクセルコンポーネントを登録</summary>
	void SetVoxelAttract(std::shared_ptr<KdVoxelAttractComponent> voxel);

	KdGameObject* GetCamera() const { return m_spCamera; }

	void BuildPlayerBounds();

	/// <summary>射撃によるエネルギー消費</summary>
	void ConsumeEnergy(float amount)
	{
		m_powerCurrentMax = std::clamp(m_powerCurrentMax - amount, 1.0f, m_powerMax);
	}

	float GetEnergy() const { return m_power; }
	float GetEnergyRatio() const
	{
		return (m_powerMax > 0.0f) ? (m_powerCurrentMax / m_powerMax) : 0.0f;
	}

	/// <summary>射撃に必要な最低エネルギー量を取得</summary>
	float GetMinEnergyToShoot() const { return 1.0f + m_energyCostPerShot; }

	bool GetShooting() const { return m_isShooting; }

	void ResetEnergy()
	{
		m_power = 0.0f;
		m_powerCurrentMax = 1.0f;
		m_comboCount = 0;
		m_isShooting = false;
	}

	/// <summary>現在のワールド空間におけるプレイヤー全高を取得</summary>
	float GetCurrentWorldHeight() const
	{
		return m_playerBounds.Extents.y * 2.0f * m_powerCurrentMax;
	}

	/// <summary>現在のワールド空間におけるプレイヤー全幅を取得</summary>
	float GetCurrentWorldWide() const
	{
		float wide = ((m_playerBounds.Extents.x + m_playerBounds.Extents.z) / 2.0f) * 2.0f * m_powerCurrentMax;
		return std::max(wide, m_minWideFallback);
	}

	bool GetKeyPressed() const { return m_isKeyPressed; }
	std::shared_ptr<Laser>GetLaser() const { return m_laser; }
	bool GetNotHit() const { return m_notHit; }

	//=========================================================
	// チュートリアル用：使える操作の制限
	//   通常は全て許可。TutorialManager がステップごとに設定する。
	//=========================================================
	enum Ability : uint32_t
	{
		AbilityNone = 0, // 禁止
		AbilityMove = 1u << 0, // WASD 移動
		AbilityRing = 1u << 1, // 左クリック：吸収リング → レーザー
		AbilityBomb = 1u << 2, // 右クリック：爆撃（StarBeam）
		AbilityAll = AbilityMove | AbilityRing | AbilityBomb,
	};

	void     SetAllowedAbilities(uint32_t flags) { m_allowedAbilities = flags; }
	uint32_t GetAllowedAbilities() const { return m_allowedAbilities; }
	bool     IsAbilityAllowed(uint32_t ability) const { return (m_allowedAbilities & ability) == ability; }
	DirectX::BoundingBox GetPlayerBox() { return m_playerBounds; }
	KdGameObject* GetPlayerModel() { return m_playerModel; }
	void NotifyBreakImpact();
private:
	//=========================================================
	// 内部更新処理
	//=========================================================
	void MoveRelativeCamera();
	void MoveDestroy();
	void MoveStartPos();
	void UpdateRingPop();
	void UpdateSizePop();
	void UpdateComboDecay();
	/// <summary>コンボ数の増減に合わせてコンボ音を鳴らす</summary>
	void UpdateComboSound();
	/// <summary>ポーズから再開した瞬間に、マウスカーソルを消して固定し直す</summary>
	void UpdateCursorLock();
	void UpdateVoxelAttracts();
	void UpdateShot();
	void UpdateCameraMood();
	
	void UpdatePassiveEnergyRegen();
	void UpdateGauge();
	void FireLasers();
	void SpawnLaser(const KdVector3& origin, int stackCount);

	/// <summary>自爆アニメが一定割合を超えたら全破壊を開始する</summary>
	/*void UpdateSelfDestruct();
	/// <summary>シーン内の全 KdBreakableComponent に全破壊を指示する</summary>
	void StartBreakAllWave();*/

	//=========================================================
	// 当たり判定処理
	//=========================================================
	void CollisionPhase();
	void GroundCollisionPhase();
	void BreakCollisionPhase();
	void ClampInsideMap();

	//=========================================================
	// 破壊光線（StarBeam）制御
	//=========================================================
	void ShootStarBeam(KdVector3 direction, float power);

	//=========================================================
	// ユーティリティ
	//=========================================================
	bool ShouldIgnoreNode(const std::string& name);
	int GetVoxelAttractsSize() const { return static_cast<int>(m_voxelAttracts.size()); }
	int FindNearestFace(const KdModelData::MeshData& md, const KdVector3& localHit) const;

private:
	//=========================================================
	// メンバー変数
	//=========================================================
	// 移動パラメータ
	float         m_speed = 30.0f;
	float         m_ySpeed = 5.0f;
	float         m_maxStepHeight = 0.3f;
	bool          m_isGrounded = false;
	Math::Vector3 m_velocity = Math::Vector3::Zero;
	KdVector3     m_horizontalVelocity = KdVector3::Zero;
	float         m_friction = 10.0f;
	KdVector3     m_facingDir = { 0.0f, 0.0f, 1.0f }; // 回転に頼らない「向いている方向」(XZ平面, 正規化済み)
	// 入力状態
	bool m_isKeyPressed = false;
	bool m_isShotKey = false;
	bool m_isShooting = false;

	// オブジェクト参照
	KdGameObject* m_startPos = nullptr;
	KdGameObject* m_playerModel = nullptr;
	KdGameObject* m_gauge = nullptr;
	KdGameObject* m_mapModel = nullptr;
	KdGameObject* m_mapTarget = nullptr;
	KdGameObject* m_spCamera = nullptr;
	KdGameObject* m_spMainCamera = nullptr;
	KdGameObject* m_scoreObj = nullptr;

	std::shared_ptr<Laser>       m_laser;         // 追従対象のプレイヤーオブジェクト
	std::shared_ptr<VoxelManager> m_voxelManager;
	// コンポーネント参照
	KdRefComponent<KdColliderComponent>  m_capsuleCol;
	KdRefComponent<KdAnimationComponent> m_animationComponent;
	KdRefGameObject                      m_game;

	// リング
	KdRefPrefab                                m_ringPrefab;
	std::vector<std::shared_ptr<KdGameObject>> m_rings;
	float                                      m_ringSpawnTimer = 0.0f;
	float                                      m_ringSpawnInterval = 0.2f;
	int                                        m_ringSpawnMax = 10;

	// レーザー
	KdRefPrefab m_laserBeamPrefab;     // Laser_Beam（Laserコンポーネント付き）
	//KdRefPrefab m_laserImpactPrefab;   // Laser_Impact


	bool m_prevLeftDown = false;

	// 吸引ボクセル
	std::vector<std::shared_ptr<KdVoxelAttractComponent>> m_voxelAttracts;

	// プレイヤーサイズ成長
	std::vector<float> m_playerSizeUp = {};
	float              m_minScale = 1.0f;
	float              m_maxScale = 10.0f;
	float              m_sizeLerpSpeed = 30.0f;
	float m_baseY = 0.0f;
	// コンボ
	int m_comboCount = 0;
	KdGameObject* m_pauseObj = nullptr; // ポーズ画面オブジェクト（"Pouse"）
	bool m_wasPaused = false;           // 前フレームのポーズ状態
	int m_pauseFindFrame = 0;           // ポーズ画面が見つかるまで30フレームごとに探す
	int m_lastComboCount = 0;         // コンボ音用：前フレームのコンボ数
	float m_comboSoundCooldown = 0.0f; // コンボ音の連打防止

	// 破壊光線・エネルギー統合リソース
	KdRefPrefab m_starBeamPrefab;
	float       m_shotCooldown = 0.0f;
	float       m_shotCooldownMax = 0.3f;
	float       m_power = 0.0f;
	float       m_powerCurrentMax = 1.0f;
	float       m_powerMax = 10.0f;

	float       m_energyDecayRate = 0.3f;
	float       m_energyCostPerShot = 1.5f;
	float       m_passiveRegenAmount = 0.1f;

	float       m_fanSpreadAngleDeg = 40.0f;

	bool        m_notHit = false;

	// チュートリアルで許可されている操作（保存しない。通常は全て許可）
	uint32_t    m_allowedAbilities = AbilityAll;
	// スコア・バウンディング
	float                m_gaugeAmplifyFactor = 0.15f;
	float                m_scoreBaseFactor = 100.0f;
	float                m_minWideFallback = 200.0f;
	DirectX::BoundingBox m_playerBounds;

	KdRefComponent<KdSoundComponent> m_sound;

	bool                   m_isFlashing = false;
	float                  m_flashDuration = 5.0f;
	float                  m_flashTimer = 0.0f;

	// 自爆・全破壊
	bool  m_isSelfDestructing = false;      // ★ true だと StartSelfDestruct() が即 return するため必ず false
	bool  m_breakAllStarted = false;        // 全破壊を開始済みか
	float m_selfDestructElapsed = 0.0f;     // 自爆開始からの経過時間
	float m_selfDestructAnimSeconds = 5.0f; // UFOBom の再生時間（秒）。実際の長さに合わせる
	float m_breakAllStartRatio = 0.5f;      // アニメがこの割合を超えたら全破壊開始
};