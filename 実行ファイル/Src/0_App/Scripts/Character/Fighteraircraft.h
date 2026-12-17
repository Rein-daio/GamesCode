#pragma once

#include "1_Framework/KdGameObject.h"

//=========================================================
// 戦闘機（敵）制御コンポーネント
//
// プレイヤーに向かって飛び、タイミングを見計らってミサイルを発射する敵AI。
// 飛行パターン(FlightPattern)を切り替えることで、動きを変えられる。
//
// 【パターンの追加方法】
//   1. FlightPattern に値を追加する（Countより前に）
//   2. CmdXxx() を書く（今フレームの移動指示 MoveCommand を返すだけ）
//   3. BuildCommand() の switch に1行追加する
//   4. Editor_ImGui() の kPatternNames に名前を追加する
//=========================================================
class KdSoundComponent;
class Fighteraircraft : public KdScriptComponent
{
public:
	//=========================================================
	// 飛行パターン
	//=========================================================
	enum class FlightPattern
	{
		Standard,     // 追尾 + 周回（従来の動き）
		StrafingRun,  // 一撃離脱：突っ込んで撃ち、通り過ぎてUターンして再突入
		DiveBomb,     // 上空へ登ってから急降下攻撃、引き起こして再上昇
		Zigzag,       // 蛇行しながら追尾（狙いにくい）
		Loop,         // 近づいたら宙返り
		Count,        // パターン数（ランダム選択用。必ず最後に置く）
	};

	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	Fighteraircraft() = default;
	~Fighteraircraft() override = default;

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
	// 制御・ゲッター / セッター
	//=========================================================
	/// <summary>離脱状態フラグを立てる</summary>
	void IsRetreating() { m_isRetreatingD = true; }

	/// <summary>飛行パターンを設定する（生成側から指定したい時用）</summary>
	void SetPattern(FlightPattern pattern) { m_pattern = pattern; }
	FlightPattern GetPattern() const { return m_pattern; }
	void SetRand(bool rand = true) { m_randomizePattern = rand; }
private:
	//=========================================================
	// 内部データ構造
	//=========================================================

	// 周回判定に使う、プレイヤー周りの状況
	struct OrbitContext
	{
		bool  isPlayerShooting = false;  // プレイヤーが射撃中か
		float distToPlayer = 0.0f;       // プレイヤーとの距離
		float orbitHeightOffset = 0.0f;  // 旋回高さオフセット
		float orbitWideOffset = 0.0f;    // 旋回横幅オフセット
	};

	// 各パターンが「今フレームどう動きたいか」を伝えるための指示
	// （実際の旋回・移動は UpdateAIAndMovement() が一括で行う）
	struct MoveCommand
	{
		Math::Vector3 desiredDir = Math::Vector3::Zero;  // 向きたい方向（正規化済み）
		float speedScale = 1.0f;                         // m_moveSpeed に掛ける倍率
		bool  snapToPos = false;                         // trueなら targetPos へ Lerp で寄せる
		Math::Vector3 targetPos = Math::Vector3::Zero;   // snapToPos時の目標位置
		float followSpeed = 0.0f;                        // snapToPos時のLerp係数（dt込み）
	};

	// 一撃離脱の段階
	enum class StrafePhase
	{
		Approach,    // プレイヤーへ接近（射程に入ったら発射）
		Pass,        // 撃ちながら通り過ぎる（進路固定）
		Turnaround,  // プレイヤーの方へ向き直る
	};

	// 急降下攻撃の段階
	enum class DivePhase
	{
		Climb,   // 上空へ登る
		Dive,    // 急降下して撃つ
		PullUp,  // 機首を起こして離脱
	};

	//=========================================================
	// 内部関数
	//=========================================================

	/// <summary>AIおよび移動処理の統合更新（指示を受けて動くだけ）</summary>
	void UpdateAIAndMovement();

	/// <summary>ミサイル発射チェックと実行</summary>
	void TryFireMissile();

	/// <summary>SoundManager 上の効果音を操作する（Player::PlaySE と同じ形。参照が無ければ何もしない）</summary>
	void PlaySE(const std::string& name, bool loop = false);
	void StopSE(const std::string& name);
	bool IsPlayingSE(const std::string& name);

	/// <summary>ステルス（出現時フェードイン）演出</summary>
	void UpdateColor();

	/// <summary>離脱（弾切れ撤退）処理</summary>
	void UpdateRetreat(const Math::Vector3& myPos, const Math::Vector3& playerPos);

	// --- 周回・追尾の共通ヘルパー ---
	OrbitContext BuildOrbitContext(const Math::Vector3& myPos, const Math::Vector3& playerPos) const;
	void UpdateOrbitState(const OrbitContext& ctx, const Math::Vector3& myPos, const Math::Vector3& playerPos);
	Math::Vector3 CalcOrbitTargetPos(const OrbitContext& ctx, const Math::Vector3& playerPos);
	Math::Vector3 CalcPursuitTargetDir(const Math::Vector3& myPos, const Math::Vector3& playerPos) const;

	// --- 飛行パターン ---
	// 現在のパターンに応じた MoveCommand を返す
	MoveCommand BuildCommand(const OrbitContext& ctx, const Math::Vector3& myPos,
		const Math::Vector3& playerPos);

	MoveCommand CmdStandard(const OrbitContext& ctx, const Math::Vector3& myPos,
		const Math::Vector3& playerPos);
	MoveCommand CmdStrafingRun(const Math::Vector3& myPos, const Math::Vector3& playerPos);
	MoveCommand CmdZigzag(const Math::Vector3& myPos, const Math::Vector3& playerPos);
	MoveCommand CmdLoop(const Math::Vector3& myPos, const Math::Vector3& playerPos);
	MoveCommand CmdDiveBomb(const Math::Vector3& myPos, const Math::Vector3& playerPos);

private:
	//=========================================================
	// メンバー変数
	//=========================================================
	KdGameObject* m_playerObj = nullptr; // プレイヤーの参照ポインタ
	KdGameObject* m_pauseObj = nullptr; // ポーズ画面オブジェクト（"Pouse"）
	// SoundManager オブジェクト参照（シーンから Find して保持する）
	KdGameObject* m_pSoundObj = nullptr;
	KdGameObject* m_pScoreObj = nullptr;

	// 飛行パターン
	FlightPattern m_pattern = FlightPattern::Standard;
	bool m_randomizePattern = false;      // trueならStart()時にランダムなパターンを選ぶ

	// 飛行・旋回パラメータ（通常時）
	float m_orbitEnterDistance = 150.0f;  // 旋回動作開始距離
	float m_orbitRadius = 50.0f;          // 旋回半径
	float m_orbitSpeed = 1.5f;            // 旋回角速度（rad/s）
	float m_orbitHeight = 5.0f;           // 旋回高さオフセット
	float m_orbitExitMargin = 10.0f;      // 旋回解除マージン距離
	float m_orbitFollowSpeed = 8.0f;      // 位置追従速度係数

	// 飛行・旋回パラメータ（プレイヤー攻撃時）
	float m_orbitSpeedWhenShooting = 0.3f;    // 攻撃時旋回速度
	float m_orbitRadiusWhenShooting = 30.0f;  // 攻撃時旋回半径
	float m_shootingFollowSpeedFactor = 2.0f; // 攻撃時追従速度係数

	// プレイヤーサイズに応じたマージン
	float m_orbitHeightMargin = 3.0f;     // 高さ余白
	float m_orbitWideMargin = 10.0f;      // 横幅余白

	// 移動・回転制御
	float m_moveSpeed = 15.0f;            // 前進移動速度

	float m_bankAmount = 0.3f;            // 旋回時ロール傾き量
	Math::Vector3 m_smoothDir = Math::Vector3::Zero; // 平滑化した進行方向（向きのぶれ防止）
	float m_dirSmooth = 6.0f;             // 向きの平滑化の強さ（大きいほど素早く向く）
	const float m_maxAnglePerFrame = 5.0f;// 1フレーム当たり最大回転角

	float m_orbitAngle = 0.0f;            // 現在の旋回角度（rad）
	bool  m_isOrbiting = false;           // 旋回中フラグ

	// パターン別の状態
	StrafePhase m_strafePhase = StrafePhase::Approach;  // StrafingRun

	float m_zigzagTime = 0.0f;                          // Zigzag：蛇行の経過時間

	bool  m_isLooping = false;                          // Loop：ループ中か
	float m_loopAngle = 0.0f;                           // Loop：ループの進行角（rad）
	float m_loopCooldown = 0.0f;                        // Loop：次のループまでの待ち時間
	Math::Vector3 m_loopStartForward = Math::Vector3::Forward; // Loop：開始時の前方向

	DivePhase m_divePhase = DivePhase::Climb;           // DiveBomb
	float m_pullUpTimer = 0.0f;                         // DiveBomb：引き起こし残り時間
	float m_turnTime = 10.0f;                           // 変更時間
	float m_turnTimeMax = 10.0f;                        // 変更時間の最大

	// ミサイル発射管理
	int         m_stockNum = 3;                         // 残弾数
	float       m_fireCoolTime = 0.0f;                  // クールタイムタイマー
	float       m_fireInterval = 10.0f;                 // 再発射間隔
	bool        m_shot = false;                         // 発射要求フラグ
	int         m_rand = 0;                             // ランダム判定値
	KdRefPrefab m_missilePrefab;                        // ミサイルPrefab参照

	// ステルス演出
	bool  m_isStealth = true;             // ステルス状態
	float m_colorTime = 0.0f;             // フェードタイマー
	float m_colorTimeMax = 3.0f;          // フェード時間
	bool  m_materialsInstantiated = false;// マテリアル複製済みか（GPUバッファの作り直し防止）

	// 離脱制御
	bool  m_isRetreating = false;         // 離脱中フラグ
	bool  m_isRetreatingD = false;         // 破壊離脱中フラグ
	float m_retreatSpeed = 40.0f;         // 離脱飛行速度
	float m_retreatDistance = 300.0f;     // 消滅離脱距離
};