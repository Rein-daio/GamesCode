#pragma once

#include "KdComponent.h"
#include "1_Framework/KdFramework.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>
#include <functional>

//==========================================================
// 壊れたセルの破片（見た目だけの個別オブジェクト）の挙動
//
//   重力で落下 → 地面（MapSystem の地形・路面）でバウンド → 転がって停止
//   → 寿命の終わりに縮みながら消える
//
// スコア・レーザー弾になる「光る立方体」(KdExplodePieceComponent) とは別物で、
// 当たり判定は持たない。
//==========================================================
class KdVoxelDebrisComponent : public KdComponent
{
public:
	KdVoxelDebrisComponent() = default;
	~KdVoxelDebrisComponent() { Deactivate(); }

	// 場にいる破片の数（生成側が上限判定に使う）。Setup した破片だけを数える（プール内の待機オブジェクトは数えない）
	static int GetLiveCount() { return s_liveCount.load(); }

	//=================================================
	// 事前生成プール
	//   破片オブジェクト（GameObject + Renderer + 本コンポーネント）をあらかじめ作って無効化しておき、
	//   生成時は取り出して使い回す。終了時は Destroy せずプールへ戻す。
	//=================================================
	// プールへ count 個になるまで maxPerCall 個ずつ補充する（毎フレーム少しずつ呼ぶ）
	static void PrewarmPool(int targetCount, int maxPerCall);
	// 待機中の破片オブジェクトを1つ取り出す（無ければ nullptr）。有効化はしない
	static std::shared_ptr<KdGameObject> AcquireFromPool();
	// プール内の個数
	static int GetPoolCount() { return (int)s_pool.size(); }
	// プールを空にする（シーン切り替え時など）
	static void ClearPool() { s_pool.clear(); }

	// 生成直後に呼ぶ。groundFunc は (x, z) → 地面のY。空なら落下せず地面判定なし
	void Setup(const KdVector3& velocity, const KdVector3& angularVelocity, float radius, float lifeTime,
		std::function<float(float, float)> groundFunc);

	void Update() override;

	// 破片として動いている状態を終了し、プールへ戻す（オブジェクトは無効化される）
	void Recycle();

	//=================================================
	// パラメータ（生成側が調整する）
	//=================================================
	float m_gravity = -22.0f;        // 重力加速度（街のスケールに合わせて強め）
	float m_airDrag = 0.15f;         // 空気抵抗（1秒あたりの減衰率）
	float m_bounce = 0.30f;          // 地面での反発
	float m_groundFriction = 4.0f;   // 地面を滑るときの減衰（1秒あたり）
	float m_spinDamping = 0.55f;     // 着地で回転が残る割合
	float m_shrinkTime = 1.2f;       // 寿命の最後にこの秒数かけて縮む

private:
	KdVector3 m_velocity = {};
	KdVector3 m_angularVelocity = {}; // 軸×角速度(rad/s)
	float m_radius = 0.5f;
	float m_life = 8.0f;
	float m_age = 0.0f;
	bool  m_resting = false;
	bool  m_active = false;          // Setup 済みで場にいる間 true（s_liveCount に数えられる）

	void Deactivate();
	float m_baseScale = 1.0f;
	std::function<float(float, float)> m_groundFunc;

	//-------------------------------------------------
	// 軽量化用の内部状態
	//   ワールド座標のセッター（SetPosition 等）は毎回「親行列の逆行列」を計算するので重い。
	//   親が単位行列なら、自前で持った位置・回転をローカル値としてそのまま書き込む。
	//-------------------------------------------------
	bool       m_stateReady = false;   // m_pos / m_rot を Transform から取り込み済みか（Setup でリセット）
	bool       m_localSpace = false;   // 親が単位行列で、ローカル値を直接書いてよいか
	KdVector3  m_pos = {};
	KdQuaternion m_rot = KdQuaternion::Identity;

	// 地面の高さのキャッシュ（毎フレーム関数を呼ばない）
	bool  m_groundValid = false;
	float m_groundY = 0.0f;
	float m_groundX = 0.0f;
	float m_groundZ = 0.0f;

	static inline std::atomic<int> s_liveCount{ 0 };
	static inline std::vector<std::weak_ptr<KdGameObject>> s_pool; // 待機中の破片オブジェクト
	static inline int s_poolMax = 0; // プールの上限（PrewarmPool の targetCount。超えた分は Recycle 時に破棄する。0 は無制限）
};
