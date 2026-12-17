#pragma once
#include "KdComponent.h"
#include "1_Framework/KdFramework.h"
#include "2_CoreSystem/Utilities/KdVoxelUtility.h"
#include "Editor/KdEditorData.h"

class Player;
class KdRefGameObject;
class KdSoundComponent;
class KdVoxelAttractComponent : public KdComponent
{
public:
	//=================================================
	// ターゲット設定
	//=================================================

	// ★ ターゲット設定時にPlayerコンポーネントを1度だけキャッシュする
	void SetTarget(const std::shared_ptr<KdGameObject>& target);
	std::shared_ptr<KdGameObject> GetTarget() const { return m_target; }
	std::shared_ptr<KdAnimationComponent> GetAnim() const { return m_BrackAnim; }

	// ★ 当たり判定コライダーを外部から設定する
	void SetColl(const std::shared_ptr<KdColliderComponent>& coll) { m_BrackCol = coll; }

	//=================================================
	// コンポーネント基本機能
	//=================================================
	void Start() override;
	void Update()     override;
	void HeavyUpdate()     override;
	void LateUpdate() override;

	//=================================================
	// 吸引フェーズ
	//=================================================
	void HoverUpdate();

	//=================================================
	// 射出フェーズ
	//=================================================
	void StartShot(KdVector3& baseDir,bool UseCurve=false,float power=1.0f); // ★ カメラ向きなど外部指定の方向で発射
	void ShotUpdate();
	void ShotHit();
	void ShotSizeUp();
	//=================================================
	// 状態取得
	//=================================================
	bool GetShot()    const { return IsShot; }
	bool GetReload()  const { return IsReload; }
	bool IsShotEnd()  const { return IsShotFinished; }
	void SetColor(const KdVector4& color);/* { m_color = color; }*/
private:
	//=================================================
	// ターゲット関連
	//=================================================
	std::shared_ptr<KdGameObject> m_target;
	std::weak_ptr<Player>         m_cachedPlayer; // SetTarget()時にキャッシュ
	
	// ★ ターゲット参照を完全にクリアする（発射開始時など）
	void ClearTarget()
	{
		m_target.reset();
		m_cachedPlayer.reset();
	}

	//=================================================
	// 当たり判定
	//=================================================
	std::shared_ptr<KdColliderComponent> m_BrackCol;
	std::shared_ptr<KdAnimationComponent> m_BrackAnim;
	
	//=================================================
	// 状態フラグ
	//=================================================
	bool IsShot = false;
	bool IsReload = false;
	bool IsShotFinished = false;
	bool IsSuckFinished = false;
	bool IsSuckUp = false;

	//=================================================
	// 射出パラメータ
	//=================================================
	KdVector3 m_shotStartPos = KdVector3::Zero;
	KdVector3 m_shotDir = KdVector3::Zero;
	KdVector3 m_shotVelocity = KdVector3::Zero; // ★ 放物線用の現在速度ベクトル
	float     m_shotSpeed = 30.0f;
	float     m_shotGravity = -100.0f;           // ★ 放物線用の重力加速度
	float     m_shotTimer = 15.0f;          
	float     m_hitTimer = 0.0f;          
	float     m_hitTimerInt = 1.0f;          
	bool      m_useCurve = false;            // ★ 放物線モードかどうか
	//KdVector4 m_color ={1.0f, 1.0f, 1.0f, 1.0f};
	//=================================================
	// 射出定数
	//=================================================
	static constexpr float kShotRandomOffset = 0.5f;  // 発射位置のランダムずれ幅
	static constexpr float kShotAngleJitterDeg = 60.0f; // ★ 15.0f → 60.0f に変更
	static constexpr float kShotBaseSpeedOffset = 100.0f; // 基本初速
	static constexpr float kShotBaseSpeedFactor = 20.0f;  // サイズ依存の初速係数
	static constexpr float kBreakRayRange = 500.0f; // 最大射程
	static constexpr float kShotUpRatio = 10.0f;  // ★ 追加：上向き初速の割合（水平速度に対する比率）
	static constexpr float kShotUpRandomRange = 3.0f;  // ★ 追加：上向き初速のランダム幅
	static constexpr float kShotUpSizeMax = 15.0f;  // ★ 追加 サイズの最大値
	static constexpr float kShotUpSizeRandom = 1.0f;  // ★ 追加 サイズの最大値
	KdGameObject* m_Sound = nullptr;

};