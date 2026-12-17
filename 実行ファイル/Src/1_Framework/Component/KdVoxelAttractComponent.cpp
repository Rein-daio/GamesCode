#include "KdFramework.h"
#include "KdVoxelAttractComponent.h"
#include "0_App/Scripts/Character/Player.h"
#include "0_App/Scripts/Character/Fighteraircraft.h"
#include "0_App/Scripts/Character/Tank.h" // ← 追加
#include "Component/KdBreakableComponent.h"
#include "Component/KdModelRendererComponent.h"
//#include"0_App/Scripts/Character/SymbolObj.h"
//#include"0_App/Scripts/Character/TargetObj.h"

//==========================================================
// ターゲット設定
//==========================================================

void KdVoxelAttractComponent::SetTarget(const std::shared_ptr<KdGameObject>& target)
{
	m_target = target;
	if (m_target)
	{
		m_cachedPlayer = m_target->GetComponent<Player>();
	}
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// 吸引ごとに Find を走らせない。同じシーンでは見つけた Sound を使い回す（見つからなければ null のまま）
	static std::weak_ptr<KdScene> s_scene;
	static KdGameObject* s_sound = nullptr;
	if (s_scene.owner_before(scene) || scene.owner_before(s_scene))
	{
		s_scene = scene;
		s_sound = nullptr;
	}
	if (!s_sound)
	{
		auto sound = scene->Find("SoundManeger");
		if (sound && sound->GetComponent<KdSoundComponent>())
		{
			s_sound = sound;
		}
	}
	m_Sound = s_sound;
}

//==========================================================
// コンポーネント基本機能
//==========================================================

void KdVoxelAttractComponent::Start()
{
	KdComponent::Start();
	auto myObj = GetGameObject();
	if (myObj)
	{
		m_BrackAnim = myObj->GetComponent<KdAnimationComponent>();
		if (m_BrackAnim != nullptr)
		{
			if (!m_BrackAnim->IsModelComponentSet())
			{
				m_BrackAnim->SetModelComponent(myObj->GetComponent<KdModelRendererComponent>());
			}
		}

		//KdAnimationComponent::SetModelComponent(myObj->GetComponent<KdModelRendererComponent>());
		//auto renderer = myObj->GetComponent<KdModelRendererComponent>();
		//if (!renderer) return;
		//renderer->InstantiateAllMaterials();   // ★ 先に複製
		//auto& mats = renderer->GetMaterials();
		//if (mats.empty()) return;

		//KdVector4 color = { 0.25f, 0.25f, 0.25f, 0.5f };

		//for (auto mat : mats)
		//{
		//	if (!mat) continue;
		//	mat->SetOpaque(true);
		//	mat->SetValue(0, "g_EmissiveColor", color);
		//}
	}
}

void KdVoxelAttractComponent::Update()
{
	KdComponent::Update();

	if (IsShot)
	{
		ShotUpdate();
	}
	else
	{
		HoverUpdate();
	}
}

void KdVoxelAttractComponent::HeavyUpdate()
{
	if (m_useCurve)
	{
		ShotSizeUp();
	}
}

void KdVoxelAttractComponent::LateUpdate()
{
	KdComponent::LateUpdate();
	if (IsShot)
	{
		ShotHit();
	}
}

//==========================================================
// 吸引フェーズ
//==========================================================

void KdVoxelAttractComponent::HoverUpdate()
{

	auto playerObj = m_cachedPlayer.lock();
	if (!playerObj) return;

	// ★ リングが0 → 吸引時間を減らす
	//if (playerObj->GetRingCount() <= 0)
	//{
	//	if (!IsShot)
	//	{
	//		auto myObj = GetGameObject();
	//		if (myObj /*&& myObj->GetComponent<SymbolObj>()*/)
	//		{
	//			auto scene = KdFramework::GetInstance().GetScene();
	//			if (scene)
	//			{
	//				KdVector3 myPos = myObj->GetTransform()->GetPosition();

	//				// ★ 最寄りのTargetObjを探す
	//				KdGameObject* nearestTarget = nullptr;
	//				float minDistSq = FLT_MAX;

	//				for (auto& obj : scene->GetCollectedObjects())
	//				{
	//					if (!obj) continue;
	//					/*if (!obj->GetComponent<TargetObj>()) continue;*/

	//					float distSq = (obj->GetTransform()->GetPosition()
	//						- myPos).LengthSquared();
	//					if (distSq < minDistSq)
	//					{
	//						minDistSq = distSq;
	//						nearestTarget = obj;
	//					}
	//				}

	//				if (nearestTarget)
	//				{
	//					// ============================================================
	//					// ★ 方向と角度を決める
	//					//    TargetObjの位置へ向かう方向ベクトルを基本方向とし
	//					//    StartShot()内でランダムなブレを加える
	//					// ============================================================
	//					KdVector3 targetPos = nearestTarget->GetTransform()->GetPosition();
	//					KdVector3 dir = targetPos - myPos;
	//					dir.y = 0;
	//					dir *= 1000.0f;
	//					if (dir.LengthSquared() > 0.001f)
	//					{
	//						dir.Normalize();

	//						// ★ useCurve=false：TargetObjへ直線で飛ばす
	//						//    (山なりにしたい場合はtrueに変更)
	//						StartShot(dir, false);
	//						return;
	//					}
	//				}

	//			}

	//		}
	//		if (IsReload)
	//		{
	//			if (m_BrackAnim->IsStarted("Suck")|| IsSuckFinished)
	//			{
	//				auto playerTrans = m_target->GetTransform();
	//				IsSuckFinished = true;
	//				// ★ 前方向
	//				KdVector3 forward = playerTrans->GetWorldMatrix().Backward();
	//				//forward.Normalize();

	//				// ★ 下方向（少しだけ下げる）
	//				KdVector3 forward2 = playerTrans->GetWorldMatrix().Down() * 1.5f;

	//				// ★ forward + forward2 を合成して「斜め下前」方向を作る
	//				KdVector3 dir = forward + forward2;

	//				dir.Normalize();

	//				m_BrackAnim->Play("Suck");
	//				m_BrackAnim->Stop();
	//				if (!m_BrackAnim->IsAnimEnable("Suck"))
	//				{
	//					//return;
	//					StartShot(dir);
	//				}
	//			}
	//		}
	//		else
	//		{
	//			m_target = nullptr;
	//			IsShotFinished = true;
	//		}
	//	}
	//	return;
	//}
	if (playerObj->GetRingCount() <= 0)
	{
		m_target = nullptr;
		if (IsReload)
		{
			IsShotFinished = true;
			return;
		}

	}
	if (!m_target) return;

	float dt = KdTime::GetInstance().GetDeltaTime();

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	KdVector3 myPos = trans->GetPosition();

	// ★ Playerのトランスフォームとスケールを取得
	auto playerTrans = m_target->GetTransform();
	KdVector3 playerScale = playerTrans->GetScale();
	float playerSizeFactor = (playerScale.x + playerScale.y + playerScale.z) / 3.0f;
	if (playerSizeFactor < 0.01f) playerSizeFactor = 1.0f;

	KdVector3 targetPos = playerTrans->GetPosition();
	targetPos.y -= 5.0f + playerSizeFactor;

	// ★ 破片自身のサイズ係数
	KdVector3 scale = trans->GetScale();
	float sizeFactor = (scale.x + scale.y + scale.z) / 3.0f;
	float kSuckAnimRiseHeight = 1.5f + sizeFactor * 2.0f;
	float dist = (targetPos - myPos).Length();

	/*if (kSuckAnimRiseHeight <1)
	{
		kSuckAnimRiseHeight=1;
	}*/
	float distanceFactor = dist * 0.05f;

	if (dist > kSuckAnimRiseHeight)
	{
		// ★ 通常吸引（水平強め・垂直弱め）
		KdVector3 dir = targetPos - myPos;
		dir.Normalize();

		KdVector3 move;
		move.x = dir.x * 7.5f * sizeFactor * distanceFactor;
		move.y = dir.y * 2.5f * sizeFactor * distanceFactor;
		move.z = dir.z * 7.5f * sizeFactor * distanceFactor;

		KdVector3 nextPos =
			myPos +
			(move * 20.0f) * dt;

		bool crossedX =
			(targetPos.x - myPos.x) *
			(targetPos.x - nextPos.x) <= 0.0f;

		bool crossedZ =
			(targetPos.z - myPos.z) *
			(targetPos.z - nextPos.z) <= 0.0f;

		if (crossedX)
		{
			nextPos.x = targetPos.x;
		}

		if (crossedZ)
		{
			nextPos.z = targetPos.z;
		}

		trans->SetPosition(nextPos);
	}
	else
	{
		// ★ 近距離フワフワ
		/*float t = KdTime::GetInstance().GetTime();
		float hoverAmp = 0.05f * sizeFactor;

		myPos.x += sinf(t * 1.25f) * hoverAmp;
		myPos.y += cosf(t * 2.5f) * hoverAmp;
		myPos.z += sinf(t * 1.25f) * hoverAmp;*/
		/*if (m_BrackAnim->IsStarted("Suck"))
		{
			trans->SetPosition(myPos);
		}
		else */
		trans->SetRotation({ 0,0,0,1 });
		KdVector3 suckPos = KdVector3(targetPos.x, myPos.y, targetPos.z);
		trans->SetPosition(suckPos);
		if (m_BrackAnim)
		{


			if (!m_BrackAnim->IsStarted("Suck") && !IsSuckUp)
			{
				constexpr float kSuckAnimBaseSize = 2.0f;




				if (sizeFactor > 0.0001f)
				{
					m_BrackAnim->SetPositionScale(kSuckAnimBaseSize / sizeFactor);
				}

				m_BrackAnim->Play("Suck");
				m_BrackAnim->SetSpeed("Suck", 200.0f);
			}
			if (m_BrackAnim->IsEnded("Suck") && !IsSuckUp)
			{
				float sizeUp = 0.05f;
				m_target->GetComponent<Player>()->SetSizeUp(sizeUp);
				IsSuckUp = true;
				IsReload = true;
				KdVector3 suckPos = KdVector3(targetPos.x, targetPos.y + playerSizeFactor * 0.5f, targetPos.z);
				trans->SetPosition(suckPos);
				/*auto renderer =
					GetGameObject()->GetComponent<KdModelRendererComponent>();

				if (!renderer) return;

				renderer->InstantiateAllMaterials();

				for (const auto& material : renderer->GetMaterials())
				{
					if (!material) continue;

					material->SetValue(
						0,
						"g_BaseColor",
						KdVector4(0,0,0,0));
				}*/
			}
		}
		else
		{
			if (!IsSuckUp)
			{
				float sizeUp = 0.05f;
				m_target->GetComponent<Player>()->SetSizeUp(sizeUp);
				IsSuckUp = true;
				IsReload = true;
				/*auto renderer =
					GetGameObject()->GetComponent<KdModelRendererComponent>();

				if (!renderer) return;

				renderer->InstantiateAllMaterials();

				for (const auto& material : renderer->GetMaterials())
				{
					if (!material) continue;

					material->SetValue(
						0,
						"g_BaseColor",
						KdVector4(0, 0, 0, 0));
				}*/
			}
		}

	}
}

//==========================================================
// 射出フェーズ
//==========================================================

void KdVoxelAttractComponent::StartShot(KdVector3& baseDir, bool UseCurve, float power)
{
	IsShotFinished = false;
	IsShot = true;

	auto trans = GetGameObject()->GetTransform();

	if (!trans) return;
	auto playerTrans = m_target->GetTransform();
	if (!playerTrans) return;
	KdVector3 targetPos = playerTrans->GetPosition();
	auto sizefactor = (playerTrans->GetScale().x + playerTrans->GetScale().y + playerTrans->GetScale().z) / 3.0f;
	targetPos.y -= 5.0f + sizefactor;
	trans->SetPosition(targetPos);
	KdVector3 dir = baseDir;
	//if (!GetGameObject()->GetComponent<SymbolObj>())
	{
		// ★ 発射位置にランダムなずれを加える
		{
			KdVector3 basePos = trans->GetPosition();
			float rX = KdRandom::GetFloat(-kShotRandomOffset, kShotRandomOffset);
			float rY = KdRandom::GetFloat(-kShotRandomOffset, kShotRandomOffset);
			float rZ = KdRandom::GetFloat(-kShotRandomOffset, kShotRandomOffset);
			m_shotStartPos = basePos + KdVector3(rX, rY, rZ) + (dir * 10);
		}



		// ★ 水平・垂直それぞれにランダムな角度ブレを加える
		{
			float yaw = KdRandom::GetFloat(
				-DirectX::XMConvertToRadians(kShotAngleJitterDeg),
				DirectX::XMConvertToRadians(kShotAngleJitterDeg));

			float c = cosf(yaw), s = sinf(yaw);
			float x = dir.x * c - dir.z * s;
			float z = dir.x * s + dir.z * c;
			dir.x = x;
			dir.z = z;
		}

		// ★ サイズ依存の初速 + ランダム揺らぎ
		{
			KdVector3 scale = trans->GetScale();
			auto targetScale = m_target->GetTransform()->GetScale();
			float sizeFactor = (scale.x + scale.y + scale.z) / 3.0f;
			float baseSpeed = kShotBaseSpeedOffset + sizeFactor * kShotBaseSpeedFactor;
			float randomFactor = power;
			m_shotSpeed = baseSpeed + randomFactor + targetScale.Length();
		}

	}

	dir.Normalize();

	m_useCurve = UseCurve;

	if (m_useCurve)
	{
		// ============================================================
		// ★ 山なり軌道：水平方向の速度 + 上向きの初速を合成する
		//    上向き初速を加えることで放物線の頂点を持つ山なり軌道になる
		// ============================================================
		KdVector3 horizontalVel = dir * m_shotSpeed;

		// ★ 上向き初速（水平速度の大きさに比例させることで
		//    どの方向に撃っても同じような山なりになる）
		float upSpeed = m_shotSpeed * kShotUpRatio
			+ KdRandom::GetFloat(0.0f, kShotUpRandomRange);

		m_shotVelocity = horizontalVel * 0.5f;
		m_shotVelocity.y += upSpeed * 0.1f; // ★ 上向きの初速を加算
	}
	else
	{
		m_shotVelocity = dir * m_shotSpeed;
	}

	m_shotDir = dir;
	if (auto sound = m_Sound->GetComponent<KdSoundComponent>())
	{
		if (!sound->IsPlaying("Shot")) sound->Play("Shot"); // already playing -> do not start a duplicate
	}
	ClearTarget();

}

void KdVoxelAttractComponent::ShotUpdate()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;

	float dt = KdTime::GetInstance().GetDeltaTime();
	KdVector3 pos = trans->GetPosition();
	if (m_useCurve)
	{
		// ★ 放物線モード：毎フレーム重力を加算して放物線を描く
		m_shotVelocity.y += m_shotGravity * dt;
		pos += m_shotVelocity * dt;

		// ★ 現在の進行方向を更新
		if (m_shotVelocity.LengthSquared() > 0.001f)
		{
			m_shotDir = m_shotVelocity;
			m_shotDir.Normalize();
		}

	}
	else
	{
		// ★ 直線モード（既存の動作）

		pos += m_shotDir * m_shotSpeed * dt;

	}
	trans->SetPosition(pos);
	if (m_hitTimer >= 0)
	{
		m_hitTimer -= dt;
	}
	// ★ 射程チェック：最大射程を超えたら終了
	m_shotTimer -= dt;
	if (m_shotTimer <= 0)
	{
		IsShotFinished = true;
		return;
	}


}

void KdVoxelAttractComponent::ShotHit()
{
	auto coll = m_BrackCol;
	if (!coll) return;
	if (!coll->HitCheck(CollisionTags::BreakableObject)) return;

	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;
	KdVector3 totalPushBack = KdVector3::Zero;
	int hit = 0;
	int breakCount = 0;                  // このフレームに壊した数
	constexpr int kMaxBreakPerShot = 4;  // 1発が1フレームで壊せるセルの上限
	for (auto& res : coll->GetResults())
	{
		auto otherShape = res.other.lock();
		if (!otherShape) continue;

		auto otherObj = otherShape->m_gameObject.lock();
		if (!otherObj) continue;

		// Fighteraircraft の既存挙動
		if (otherObj->GetName() == "FEnemy")
		{
			otherObj->GetComponent<Fighteraircraft>()->IsRetreating();
			continue;
		}

		// Tank が当たった場合の処理を追加
		if (auto tank = otherObj->GetComponent<Tank>())
		{
			if (m_hitTimer <= 0)
			{
				// ダメージ量の簡易計算（速度ベース＋定数）
				int dmg = static_cast<int>(m_shotSpeed * 0.5f) + 10;
				tank->TakeDamage(dmg);
				hit++;
				// ヒット音やエフェクトを鳴らす（既にある場合）
				if (auto sound = m_Sound->GetComponent<KdSoundComponent>())
				{
					if (!sound->IsPlaying("VoxelBreak")) sound->Play("VoxelBreak"); // already playing -> do not start a duplicate
				}

			}

			// ここで吸引弾は終了
			IsShotFinished = true;
			continue;
		}

		auto breakable = otherObj->GetComponent<KdBreakableComponent>();
		if (!breakable) continue;

		KdVector3 normal = res.pushVector;
		bool hasNormal = normal.LengthSquared() >= 1e-8f;
		if (hasNormal) normal.Normalize();

		KdVector3 breckPos = trans->GetPosition();

		// ★ レイキャストで正確な衝突点を求める
		KdRayInfo ray;
		ray.startPos = breckPos;
		ray.rayDir = hasNormal ? -normal : (otherObj->GetTransform()->GetPosition() - breckPos);
		if (ray.rayDir.LengthSquared() < 1e-8f) continue;
		ray.rayDir.Normalize();
		ray.range = kBreakRayRange;
		ray.collisionMask = CollisionTags::BreakableObject;

		KdRayResult rayResult = KdColliderManager::GetInstance().RayCast(ray);

		BreakHitInfo hit;
		hit.pObj = otherObj.get();
		hit.pBreaker = GetGameObject().get();
		hit.hitPos = rayResult.isHit ? rayResult.hitPos : breckPos;

		breakable->BreakByRayHit(hit);
		if (auto sound = m_Sound->GetComponent<KdSoundComponent>())
		{
			if (!sound->IsPlaying("VoxelBreak")) sound->Play("VoxelBreak"); // already playing -> do not start a duplicate
		}
		IsShotFinished = true;

		totalPushBack += res.pushVector;
		m_shotTimer /= 2;

		// 弾が大きくて多くのセルに重なっても、壊すのは上限まで
		if (++breakCount >= kMaxBreakPerShot) break;
	}
	if (hit > 0)
	{
		m_hitTimer = m_hitTimerInt;
	}
	if (totalPushBack.x != 0.0f) m_shotDir.x *= -1.0f;
	if (totalPushBack.y != 0.0f) m_shotDir.y *= -1.0f;
	if (totalPushBack.z != 0.0f) m_shotDir.z *= -1.0f;
}

void KdVoxelAttractComponent::ShotSizeUp()
{
	auto trans = GetGameObject()->GetTransform();
	if (!trans) return;
	auto Scale = trans->GetScale();
	auto UpScale = Scale * KdRandom::GetFloat(kShotUpSizeRandom / 2, kShotUpSizeRandom);
	float sizeFactor = (Scale.x + Scale.y + Scale.z) / 3.0f;
	if (sizeFactor < kShotUpSizeMax)
	{
		// 最後の1回で上限を超えないように、上限で止める
		const KdVector3 next = Scale + UpScale;
		const float nextSize = (next.x + next.y + next.z) / 3.0f;
		trans->SetScale(nextSize > kShotUpSizeMax ? next * (kShotUpSizeMax / nextSize) : next);
	}

}

void KdVoxelAttractComponent::SetColor(const KdVector4& color)
{
	auto myObj = GetGameObject();
	if (myObj)
	{
		if (auto renderer = myObj->GetComponent<KdModelRendererComponent>())
		{
			for (auto& m : renderer->GetMaterials())
			{
				if (m) m->SetValue(0, "g_BaseColor", color);
			}
		}
	}
}