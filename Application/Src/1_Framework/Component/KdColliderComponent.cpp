#include "KdColliderComponent.h"
#include "../../2_CoreSystem/Math/KdMath.h"
#include <algorithm>
#include <vector>
#include <execution>   // ★ 追加：std::execution::par用
#include <mutex>       // ★ 追加：mutex用
#include "../../2_CoreSystem/Graphics/KdMeshLoader.h"
#include "../KdGameObject.h"
#include "Editor/KdEditorData.h"
#include "KdModelRendererComponent.h"
#include "KdBreakableComponent.h"   // ★ 追加：破壊状態の判定に使用
#include "KdPrimitiveRenderer.h"
#include "KdTransformComponent.h"


SetClassAssembly(KdColliderComponent, "Component/Math");

//===================================================
// 数学/当たり判定ヘルパー関数
//===================================================
 static float GetCapsuleWorldRadius(const KdCollisionShapeCapsule* cap, const KdMatrix& world)
{
    float scaleX = world.Right().Length();
    float scaleY = world.Up().Length();
    float scaleZ = world.Forward().Length();
    // 均一スケール想定なら本来はどれも同じ値になるはず。非均一時のフォールバックとして平均を取る
    float avgScale = (scaleX + scaleY + scaleZ) / 3.0f;
    return cap->radius * avgScale;
}
// 球とBoxの判定処理 (OBB対応) - コンポーネント用
static bool CheckSphereVsBox(KdCollisionResult& result,
    const KdVector3& cSphereWorld, float radius,
    const KdVector3& bOffset, const KdVector3& extents,
    const KdMatrix& boxWorld, bool isASphere) {
    if (KdMath::CheckSphereVsBox(cSphereWorld, radius, bOffset, extents, boxWorld,
        result.pushVector)) {
        result.isHit = true;
        if (!isASphere)
            result.pushVector = -result.pushVector;
        return true;
    }
    return false;
}

// カプセルの2つの端点(線分)を求める関数
static void GetCapsulePoints(const KdCollisionShapeCapsule* cap,
    const KdMatrix& world, KdVector3& p1,
    KdVector3& p2) {
    KdVector3 localOffsetStr = KdVector3(0, cap->height * 0.5f, 0);
    KdVector3 localP1 = cap->m_offset + localOffsetStr;
    KdVector3 localP2 = cap->m_offset - localOffsetStr;
    p1 = KdVector3::Transform(localP1, world);
    p2 = KdVector3::Transform(localP2, world);
}
// ★ 箱 vs 三角形の判定
// nodeローカル→ボックスローカル変換済みの頂点を使って判定する
static bool CheckBoxVsTriangleFace(
    const KdCollisionShapeBox* box,
    const KdMatrix& worldA,
    const KdMatrix& nodeToBoxLocal,   // ノード空間→ボックスローカル空間への変換行列
    const KdVector3 v[3],             // ワールド座標の三角形頂点
    KdVector3& outPushWorld)          // 押し戻しベクトル（ワールド空間）
{
    DirectX::XMMATRIX mNodeToBoxLocalMat = DirectX::XMLoadFloat4x4(&nodeToBoxLocal);
    DirectX::XMVECTOR offset = DirectX::XMLoadFloat3(&box->m_offset);

    // ★ ノードローカル座標からボックスローカル座標に変換
    DirectX::XMVECTOR P0 = DirectX::XMVectorSubtract(
        DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&v[0]), mNodeToBoxLocalMat), offset);
    DirectX::XMVECTOR P1 = DirectX::XMVectorSubtract(
        DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&v[1]), mNodeToBoxLocalMat), offset);
    DirectX::XMVECTOR P2 = DirectX::XMVectorSubtract(
        DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&v[2]), mNodeToBoxLocalMat), offset);

    KdVector3 extents = { box->m_width * 0.5f, box->m_height * 0.5f, box->m_depth * 0.5f };
    DirectX::XMVECTOR E = DirectX::XMLoadFloat3(&extents);
    DirectX::XMVECTOR negE = DirectX::XMVectorNegate(E);

    // ★ AABBによる早期棄却
    DirectX::XMVECTOR triMin = DirectX::XMVectorMin(P0, DirectX::XMVectorMin(P1, P2));
    DirectX::XMVECTOR triMax = DirectX::XMVectorMax(P0, DirectX::XMVectorMax(P1, P2));
    DirectX::XMVECTOR diff = DirectX::XMVectorMax(
        DirectX::XMVectorSubtract(triMin, E),
        DirectX::XMVectorSubtract(negE, triMax));

    if (DirectX::XMVectorGetX(diff) > 0 ||
        DirectX::XMVectorGetY(diff) > 0 ||
        DirectX::XMVectorGetZ(diff) > 0)
    {
        return false;
    }

    KdVector3 p[3];
    DirectX::XMStoreFloat3(&p[0], P0);
    DirectX::XMStoreFloat3(&p[1], P1);
    DirectX::XMStoreFloat3(&p[2], P2);

    KdVector3 pushLocal;
    if (!KdMath::CheckTriangleVsBox(p[0], p[1], p[2], extents, pushLocal))
    {
        return false;
    }

    // ★ 押し戻しベクトルをボックスローカル→ワールド空間に変換
    outPushWorld = KdVector3::TransformNormal(pushLocal, worldA);
    return true;
}
// ★ 球 vs 三角形の判定
static bool CheckSphereVsTriangleFace(
    const KdCollisionShapeSphere* sphere,
    const KdMatrix& worldA,
    const KdVector3 v[3],
    KdVector3& outPushWorld,
    KdVector3& outHitPos)
{
    KdVector3 cSphere = KdVector3::Transform(sphere->m_offset, worldA);

    KdVector3 triP = KdMath::ClosestPointOnTriangle(cSphere, v[0], v[1], v[2]);
    KdVector3 toSphere = cSphere - triP;
    float distSq = toSphere.LengthSquared();

    if (distSq > sphere->radius * sphere->radius) return false;

    float dist = sqrtf(distSq);
    outHitPos = triP;
    outPushWorld = (dist > 0.0001f)
        ? (toSphere / dist) * (sphere->radius - dist)
        : KdVector3::Zero;

    return true;
}

// ★ カプセル vs 三角形の判定
static bool CheckCapsuleVsTriangleFace(
    const KdCollisionShapeCapsule* cap, const KdMatrix& worldA,
    const KdVector3 v[3], KdVector3& outPushWorld, KdVector3& outHitPos)
{
    KdVector3 cp1, cp2;
    GetCapsulePoints(cap, worldA, cp1, cp2);
    float r = GetCapsuleWorldRadius(cap, worldA);          // ★ 追加

    KdVector3 cSeg, cTri;
    KdMath::ClosestPointOnSegmentToTriangle(cp1, cp2, v[0], v[1], v[2], cSeg, cTri);

    KdVector3 toSeg = cSeg - cTri;
    float distSq = toSeg.LengthSquared();

    if (distSq > r * r) return false;                       // ★ radius → r

    float dist = sqrtf(distSq);
    outHitPos = cTri;
    outPushWorld = (dist > 0.0001f)
        ? (toSeg / dist) * (r - dist)                        // ★ radius → r
        : KdVector3::Zero;
    return true;
}
// ★ 追加：ほぼ同方向の押し戻しベクトルをまとめて記録するヘルパー
//    (3つのprocessFace分岐で同じロジックが重複していたため共通化)
static void AccumulatePushVector(std::vector<KdVector3>& hitPushes, const KdVector3& pushWorld)
{
    for (auto& existingPush : hitPushes)
    {
        float dot = existingPush.Dot(pushWorld);
        float lengths = existingPush.Length() * pushWorld.Length();
        if (dot > lengths * 0.99f)
        {
            if (pushWorld.LengthSquared() > existingPush.LengthSquared())
                existingPush = pushWorld;
            return;
        }
    }
    hitPushes.push_back(pushWorld);
}

//===================================================
// (図形A, 行列A, 図形B, 行列B を渡して交差しているか判定する)
//===================================================
bool KdCheckCollisionShape(KdCollisionResult& result,
    const KdCollisionShape* shapeA,
    const KdMatrix& worldA,
    const KdCollisionShape* shapeB,
    const KdMatrix& worldB) {
    if (!shapeA || !shapeB)
        return false;
    auto typeA = shapeA->GetShapeId();
    auto typeB = shapeB->GetShapeId();
    {
        DirectX::BoundingBox aabbA = shapeA->GetWorldAABB(worldA);
        DirectX::BoundingBox aabbB = shapeB->GetWorldAABB(worldB);

        if (!aabbA.Intersects(aabbB))
        {
            return false; // ★ AABB同士が交差しないので即リターン
        }
    }
    //---------------------------------------------------------
    // 1. 【球 vs 球】
    //---------------------------------------------------------
    if (typeA == KdCollisionShape::ShapeId::Sphere &&
        typeB == KdCollisionShape::ShapeId::Sphere) {
        auto sphA = static_cast<const KdCollisionShapeSphere*>(shapeA);
        auto sphB = static_cast<const KdCollisionShapeSphere*>(shapeB);
        KdVector3 centerA = KdVector3::Transform(sphA->m_offset, worldA);
        KdVector3 centerB = KdVector3::Transform(sphB->m_offset, worldB);
        DirectX::BoundingSphere bsA(centerA, sphA->radius);
        DirectX::BoundingSphere bsB(centerB, sphB->radius);

        result.isHit = bsA.Intersects(bsB);

        if (result.isHit) {
            KdVector3 to = centerA - centerB;
            float dist = to.Length();
            if (dist == 0.0f) {
                to = { 0, 1.0f, 0 };
            }
            else {
                to.Normalize();
            }
            float total = sphA->radius + sphB->radius;
            float sunk = total - dist;
            result.pushVector = to * sunk;
        }
        return result.isHit;
    }
    //---------------------------------------------------------
    // 2. 【箱 vs 箱】 (OBB vs OBB)
    //---------------------------------------------------------
    if (typeA == KdCollisionShape::ShapeId::Box &&
        typeB == KdCollisionShape::ShapeId::Box) {
        auto boxA = static_cast<const KdCollisionShapeBox*>(shapeA);
        auto boxB = static_cast<const KdCollisionShapeBox*>(shapeB);

        KdVector3 centerA = KdVector3::Transform(boxA->m_offset, worldA);
        KdVector3 rawRightA = worldA.Right();
        KdVector3 rawUpA = worldA.Up();
        KdVector3 rawFwdA = worldA.Forward();

        float scaleXA = rawRightA.Length();
        float scaleYA = rawUpA.Length();
        float scaleZA = rawFwdA.Length();

        KdVector3 axisA[3] = { rawRightA, rawUpA, rawFwdA };
        axisA[0].Normalize();
        axisA[1].Normalize();
        axisA[2].Normalize();

        KdVector3 extentsA = {
            boxA->m_width * 0.5f * scaleXA,
            boxA->m_height * 0.5f * scaleYA,
            boxA->m_depth * 0.5f * scaleZA
        };

        KdVector3 centerB = KdVector3::Transform(boxB->m_offset, worldB);
        KdVector3 rawRightB = worldB.Right();
        KdVector3 rawUpB = worldB.Up();
        KdVector3 rawFwdB = worldB.Forward();

        float scaleXB = rawRightB.Length();
        float scaleYB = rawUpB.Length();
        float scaleZB = rawFwdB.Length();
        KdVector3 axisB[3] = { rawRightB, rawUpB, rawFwdB };
        axisB[0].Normalize();
        axisB[1].Normalize();
        axisB[2].Normalize();

        KdVector3 extentsB = {
            boxB->m_width * 0.5f * scaleXB,
            boxB->m_height * 0.5f * scaleYB,
            boxB->m_depth * 0.5f * scaleZB
        };

        KdVector3 L = centerA - centerB;
        float minOverlap = FLT_MAX;
        KdVector3 bestAxis = { 0, 0, 0 };

        KdVector3 testAxes[6] = { axisA[0], axisA[1], axisA[2],
                                 axisB[0], axisB[1], axisB[2] };

        for (int i = 0; i < 6; i++) {
            KdVector3 axis = testAxes[i];
            if (axis.LengthSquared() < 0.001f)
                continue;
            axis.Normalize();

            float ra = extentsA.x * std::abs(axis.Dot(axisA[0])) +
                extentsA.y * std::abs(axis.Dot(axisA[1])) +
                extentsA.z * std::abs(axis.Dot(axisA[2]));
            float rb = extentsB.x * std::abs(axis.Dot(axisB[0])) +
                extentsB.y * std::abs(axis.Dot(axisB[1])) +
                extentsB.z * std::abs(axis.Dot(axisB[2]));
            float distance = std::abs(L.Dot(axis));

            float overlap = ra + rb - distance;
            if (overlap <= 0)
                return false;

            if (overlap < minOverlap) {
                minOverlap = overlap;
                bestAxis = axis;
            }
        }

        result.isHit = true;
        if (L.Dot(bestAxis) < 0)
            bestAxis = -bestAxis;
        result.pushVector = bestAxis * minOverlap;

        return true;
    }
    //---------------------------------------------------------
    // 3. 【球 vs 箱】 (OBB対応)
    //---------------------------------------------------------
    if ((typeA == KdCollisionShape::ShapeId::Sphere &&
        typeB == KdCollisionShape::ShapeId::Box) ||
        (typeA == KdCollisionShape::ShapeId::Box &&
            typeB == KdCollisionShape::ShapeId::Sphere)) {
        bool isASphere = (typeA == KdCollisionShape::ShapeId::Sphere);
        const auto* sphere = static_cast<const KdCollisionShapeSphere*>(
            isASphere ? shapeA : shapeB);
        const auto* box =
            static_cast<const KdCollisionShapeBox*>(isASphere ? shapeB : shapeA);

        KdVector3 cSphere =
            KdVector3::Transform(sphere->m_offset, isASphere ? worldA : worldB);
        const KdMatrix& boxWorld = isASphere ? worldB : worldA;
        KdVector3 extents = { box->m_width * 0.5f, box->m_height * 0.5f,
                             box->m_depth * 0.5f };

        return CheckSphereVsBox(result, cSphere, sphere->radius, box->m_offset,
            extents, boxWorld, isASphere);
    }
    //---------------------------------------------------------
    // 4. 【カプセル vs カプセル】
    //---------------------------------------------------------
    if (typeA == KdCollisionShape::ShapeId::Capsule &&
        typeB == KdCollisionShape::ShapeId::Capsule) {
        const auto* capA = static_cast<const KdCollisionShapeCapsule*>(shapeA);
        const auto* capB = static_cast<const KdCollisionShapeCapsule*>(shapeB);
        KdVector3 a1, a2, b1, b2;
        GetCapsulePoints(capA, worldA, a1, a2);
        GetCapsulePoints(capB, worldB, b1, b2);

        // ★ 修正：ワールドスケールを反映した半径を使う
        float radiusA = GetCapsuleWorldRadius(capA, worldA);
        float radiusB = GetCapsuleWorldRadius(capB, worldB);

        KdVector3 closestA, closestB;
        KdMath::ClosestPointsBetweenTwoSegments(a1, a2, b1, b2, closestA, closestB);

        KdVector3 toA = closestA - closestB;
        float distSq = toA.LengthSquared();
        float totalRad = radiusA + radiusB;

        result.isHit = (distSq <= totalRad * totalRad);
        if (result.isHit) {
            float dist = sqrt(distSq);
            if (dist > 0.0f) {
                result.pushVector = (toA / dist) * (totalRad - dist);
            }
            else {
                result.pushVector = KdVector3(0, 1, 0) * totalRad;
            }
        }
        return result.isHit;
    }
    //---------------------------------------------------------
    // 5. 【球 vs カプセル】
    //---------------------------------------------------------
    if ((typeA == KdCollisionShape::ShapeId::Sphere &&
        typeB == KdCollisionShape::ShapeId::Capsule) ||
        (typeA == KdCollisionShape::ShapeId::Capsule &&
            typeB == KdCollisionShape::ShapeId::Sphere)) {
        bool isASphere = (typeA == KdCollisionShape::ShapeId::Sphere);
        const auto* sphere = static_cast<const KdCollisionShapeSphere*>(
            isASphere ? shapeA : shapeB);
        const auto* cap = static_cast<const KdCollisionShapeCapsule*>(
            isASphere ? shapeB : shapeA);

        KdVector3 cSphere =
            KdVector3::Transform(sphere->m_offset, isASphere ? worldA : worldB);
        KdVector3 capP1, capP2;
        const KdMatrix& capWorld = isASphere ? worldB : worldA;
        GetCapsulePoints(cap, capWorld, capP1, capP2);

        // ★ 修正：ワールドスケールを反映した半径を使う
        float capRadius = GetCapsuleWorldRadius(cap, capWorld);

        KdVector3 closestOnCap =
            KdMath::ClosestPointOnSegmentToPoint(capP1, capP2, cSphere);
        KdVector3 toSphere = cSphere - closestOnCap;
        float distSq = toSphere.LengthSquared();
        float totalRad = sphere->radius + capRadius;

        result.isHit = (distSq <= totalRad * totalRad);
        if (result.isHit) {
            float dist = sqrt(distSq);
            if (dist > 0.0f) {
                result.pushVector = (toSphere / dist) * (totalRad - dist);
            }
            else {
                result.pushVector = KdVector3(0, 1, 0) * totalRad;
            }
            if (!isASphere)
                result.pushVector = -result.pushVector;
        }
        return result.isHit;
    }
    //---------------------------------------------------------
    // 6. 【箱 vs カプセル】 (OBB対応)
    //---------------------------------------------------------
    if ((typeA == KdCollisionShape::ShapeId::Box &&
        typeB == KdCollisionShape::ShapeId::Capsule) ||
        (typeA == KdCollisionShape::ShapeId::Capsule &&
            typeB == KdCollisionShape::ShapeId::Box)) {
        bool isABox = (typeA == KdCollisionShape::ShapeId::Box);
        const auto* box =
            static_cast<const KdCollisionShapeBox*>(isABox ? shapeA : shapeB);
        const auto* cap =
            static_cast<const KdCollisionShapeCapsule*>(isABox ? shapeB : shapeA);
        const KdMatrix& boxWorld = isABox ? worldA : worldB;
        const KdMatrix& capWorld = isABox ? worldB : worldA;

        KdVector3 extents = { box->m_width * 0.5f, box->m_height * 0.5f,
                             box->m_depth * 0.5f };

        KdVector3 capP1World, capP2World;
        GetCapsulePoints(cap, capWorld, capP1World, capP2World);

        // ★ 修正：ワールドスケールを反映した半径を使う
        float capRadius = GetCapsuleWorldRadius(cap, capWorld);

        KdMatrix invBoxWorld = boxWorld.Invert();
        KdVector3 capP1Local =
            KdVector3::Transform(capP1World, invBoxWorld) - box->m_offset;
        KdVector3 capP2Local =
            KdVector3::Transform(capP2World, invBoxWorld) - box->m_offset;

        float low = 0.0f, high = 1.0f;
        KdVector3 bMin = -extents;
        KdVector3 bMax = extents;

        for (int i = 0; i < 15; ++i) {
            float m1 = low + (high - low) * 0.33333f;
            float m2 = high - (high - low) * 0.33333f;
            KdVector3 p1 = capP1Local + (capP2Local - capP1Local) * m1;
            KdVector3 p2 = capP1Local + (capP2Local - capP1Local) * m2;
            auto closest1 = KdVector3(std::clamp(p1.x, bMin.x, bMax.x),
                std::clamp(p1.y, bMin.y, bMax.y),
                std::clamp(p1.z, bMin.z, bMax.z));
            auto closest2 = KdVector3(std::clamp(p2.x, bMin.x, bMax.x),
                std::clamp(p2.y, bMin.y, bMax.y),
                std::clamp(p2.z, bMin.z, bMax.z));
            if ((p1 - closest1).LengthSquared() < (p2 - closest2).LengthSquared()) {
                high = m2;
            }
            else {
                low = m1;
            }
        }
        float bestT = (low + high) * 0.5f;
        KdVector3 bestPointLocal = capP1Local + (capP2Local - capP1Local) * bestT;

        KdVector3 bestPointWorld =
            KdVector3::Transform(bestPointLocal + box->m_offset, boxWorld);

        return CheckSphereVsBox(result, bestPointWorld, capRadius, box->m_offset,
            extents, boxWorld, !isABox);
    }
    //---------------------------------------------------------
    // 7. 【メッシュ vs 〇〇】
    //---------------------------------------------------------
    if (typeA == KdCollisionShape::ShapeId::Mesh)
        return false;

    if (typeB == KdCollisionShape::ShapeId::Mesh) {
        const auto* meshShape = static_cast<const KdCollisionShapeMesh*>(shapeB);
        if (meshShape->m_triangles.empty() && !meshShape->m_model)
            return false;

        KdMatrix worldB_withOffset =
            KdMatrix::CreateTranslation(meshShape->m_offset) * worldB;

        bool hit = false;
        KdVector3 totalPush = { 0, 0, 0 };
        std::vector<KdVector3> hitPushes; // 衝突した各ポリゴンからの押し戻し方向を記録

        // ★ 動的に書き換えられた三角形リスト (m_triangles) が存在する場合の判定
        if (!meshShape->m_triangles.empty()) {
            DirectX::BoundingBox boxA;
            if (typeA == KdCollisionShape::ShapeId::Sphere) {
                const auto* sph = static_cast<const KdCollisionShapeSphere*>(shapeA);
                KdVector3 c = KdVector3::Transform(sph->m_offset, worldA);
                boxA = DirectX::BoundingBox(c, KdVector3(sph->radius, sph->radius, sph->radius));
            }
            else if (typeA == KdCollisionShape::ShapeId::Box) {
                const auto* box = static_cast<const KdCollisionShapeBox*>(shapeA);
                KdVector3 c = KdVector3::Transform(box->m_offset, worldA);
                KdVector3 ext = { box->m_width * 0.5f, box->m_height * 0.5f, box->m_depth * 0.5f };
                boxA = DirectX::BoundingBox(c, ext);
            }
            else if (typeA == KdCollisionShape::ShapeId::Capsule) {
                const auto* cap = static_cast<const KdCollisionShapeCapsule*>(shapeA);
                KdVector3 c1, c2;
                GetCapsulePoints(cap, worldA, c1, c2);
                // ★ 修正：ワールドスケールを反映した半径を使う
                float r = GetCapsuleWorldRadius(cap, worldA);
                KdVector3 c = (c1 + c2) * 0.5f;
                float halfLen = (c1 - c2).Length() * 0.5f;
                KdVector3 ext = KdVector3(r, r + halfLen, r);
                boxA = DirectX::BoundingBox(c, ext);
            }

            if (!meshShape->m_worldAABB.Intersects(boxA)) return false;

            // ★ バッチ単位で枝刈りしてから、ヒット候補バッチの三角形だけ判定する
            const auto& batches = meshShape->GetTriangleBatches();

            for (const auto& batch : batches)
            {
                DirectX::BoundingOrientedBox obb;
                DirectX::BoundingOrientedBox::CreateFromBoundingBox(obb, batch.localBox);
                obb.Transform(obb, worldB_withOffset);

                DirectX::BoundingBox batchWorldBox;
                KdVector3 corners[8];
                obb.GetCorners(corners);
                DirectX::BoundingBox::CreateFromPoints(batchWorldBox, 8, corners, sizeof(KdVector3));

                if (!batchWorldBox.Intersects(boxA))
                    continue; // ★ このバッチは丸ごとスキップ

                for (uint32_t i = batch.start; i < batch.start + batch.count; ++i)
                {
                    const auto& tri = meshShape->m_triangles[i];
                    KdVector3 v[3] = {
                        KdVector3::Transform(tri.p0, worldB_withOffset),
                        KdVector3::Transform(tri.p1, worldB_withOffset),
                        KdVector3::Transform(tri.p2, worldB_withOffset)
                    };

                    if (typeA == KdCollisionShape::ShapeId::Sphere) {
                        const auto* sphere = static_cast<const KdCollisionShapeSphere*>(shapeA);
                        KdVector3 cSphere = KdVector3::Transform(sphere->m_offset, worldA);
                        KdVector3 triP = KdMath::ClosestPointOnTriangle(cSphere, v[0], v[1], v[2]);
                        KdVector3 toSphere = cSphere - triP;
                        float distSq = toSphere.LengthSquared();
                        if (distSq <= sphere->radius * sphere->radius) {
                            float dist = sqrt(distSq);
                            hit = true;
                            result.hitPos = triP;
                            KdVector3 pushWorld = (dist > 0.0001f) ? (toSphere / dist) * (sphere->radius - dist) : KdVector3::Zero;
                            AccumulatePushVector(hitPushes, pushWorld);
                        }
                    }
                    else if (typeA == KdCollisionShape::ShapeId::Box) {
                        const auto* box = static_cast<const KdCollisionShapeBox*>(shapeA);
                        KdMatrix invWorldA = worldA.Invert();
                        KdVector3 extents = { box->m_width * 0.5f, box->m_height * 0.5f, box->m_depth * 0.5f };
                        KdVector3 p[3] = {
                            KdVector3::Transform(v[0], invWorldA) - box->m_offset,
                            KdVector3::Transform(v[1], invWorldA) - box->m_offset,
                            KdVector3::Transform(v[2], invWorldA) - box->m_offset
                        };
                        KdVector3 pushLocal;
                        if (KdMath::CheckTriangleVsBox(p[0], p[1], p[2], extents, pushLocal)) {
                            hit = true;
                            KdVector3 pushWorld = KdVector3::TransformNormal(pushLocal, worldA);
                            AccumulatePushVector(hitPushes, pushWorld);
                        }
                    }
                    else if (typeA == KdCollisionShape::ShapeId::Capsule) {
                        const auto* cap = static_cast<const KdCollisionShapeCapsule*>(shapeA);
                        KdVector3 cp1, cp2;
                        GetCapsulePoints(cap, worldA, cp1, cp2);
                        // ★ 修正：ワールドスケールを反映した半径を使う
                        float r = GetCapsuleWorldRadius(cap, worldA);
                        KdVector3 cSeg, cTri;
                        KdMath::ClosestPointOnSegmentToTriangle(cp1, cp2, v[0], v[1], v[2], cSeg, cTri);
                        KdVector3 toSeg = cSeg - cTri;
                        float distSq = toSeg.LengthSquared();
                        if (distSq <= r * r) {
                            float dist = sqrt(distSq);
                            hit = true;
                            result.hitPos = cTri;
                            KdVector3 pushWorld = (dist > 0.0001f) ? (toSeg / dist) * (r - dist) : KdVector3::Zero;
                            AccumulatePushVector(hitPushes, pushWorld);
                        }
                    }
                } // 三角形ループここまで
            } // ★ バッチループここまで（以前不足していた閉じ括弧）

            if (hit) {
                for (const auto& p : hitPushes) totalPush += p;
                result.isHit = true;
                result.pushVector = totalPush;
                return true;
            }
            return false;
        }

        // ボックス(A)の逆行列をあらかじめ計算しておく(ループ内での計算を避ける)
        KdMatrix invWorldA = worldA.Invert();

        if (meshShape->m_subAABBMap.empty()) {
            const_cast<KdCollisionShapeMesh*>(meshShape)->RebuildSubAABBs();
        }

        auto ownerObj = meshShape->m_gameObject.lock();
        auto modelRenderer = ownerObj ? ownerObj->GetComponent<KdModelRendererComponent>() : nullptr;
        auto breakableComp = ownerObj ? ownerObj->GetComponent<KdBreakableComponent>() : nullptr;

        int nodeIdx = 0;
        for (const auto& node : meshShape->m_model->GetAllNodes()) {
            if (!node.Mesh)
            {
                nodeIdx++;
                continue;
            }

            if (modelRenderer && modelRenderer->GetNodeVisibility(nodeIdx) == false)
            {
                nodeIdx++;
                continue;
            }
            if (breakableComp && breakableComp->IsNodeFullyDestroyed(nodeIdx))
            {
                nodeIdx++;
                continue;
            }

            bool hasDestroyedFaces = breakableComp && !breakableComp->IsStatic();

            KdMatrix nodeWorld = node.Transform.GetLocalMatrix() * worldB_withOffset;
            KdMatrix nodeToBoxLocal = nodeWorld * invWorldA;
            KdMatrix invNodeWorld = nodeWorld.Invert();

            const auto& nodeAABB = node.Mesh->GetBoundingBox();
            bool nodeHitPotential = false;

            DirectX::BoundingSphere localSphere;
            DirectX::BoundingOrientedBox localOBB;
            DirectX::BoundingBox localCapAABB;

            if (typeA == KdCollisionShape::ShapeId::Sphere) {
                const auto* sphere = static_cast<const KdCollisionShapeSphere*>(shapeA);
                KdVector3 cSphereLocal = KdVector3::Transform(KdVector3::Transform(sphere->m_offset, worldA), invNodeWorld);
                localSphere = DirectX::BoundingSphere(cSphereLocal, sphere->radius);
                if (nodeAABB.Intersects(localSphere)) nodeHitPotential = true;
            }
            else if (typeA == KdCollisionShape::ShapeId::Box) {
                const auto* box = static_cast<const KdCollisionShapeBox*>(shapeA);
                KdVector3 extents = { box->m_width * 0.5f, box->m_height * 0.5f, box->m_depth * 0.5f };
                KdVector3 cBoxWorld = KdVector3::Transform(box->m_offset, worldA);
                DirectX::XMFLOAT4 q = worldA.GetRotationQuaternion();
                localOBB = DirectX::BoundingOrientedBox(cBoxWorld, extents, q);
                localOBB.Transform(localOBB, invNodeWorld);
                if (nodeAABB.Intersects(localOBB)) nodeHitPotential = true;
            }
            else if (typeA == KdCollisionShape::ShapeId::Capsule) {
                const auto* cap = static_cast<const KdCollisionShapeCapsule*>(shapeA);
                KdVector3 p1, p2;
                GetCapsulePoints(cap, worldA, p1, p2);
                p1 = KdVector3::Transform(p1, invNodeWorld);
                p2 = KdVector3::Transform(p2, invNodeWorld);
                // ★ 修正：ワールドスケールを反映した半径を使う
                float r = GetCapsuleWorldRadius(cap, worldA);
                KdVector3 minP = KdVector3::Min(p1, p2) - KdVector3(r, r, r);
                KdVector3 maxP = KdVector3::Max(p1, p2) + KdVector3(r, r, r);
                DirectX::BoundingBox::CreateFromPoints(localCapAABB, minP, maxP);
                if (nodeAABB.Intersects(localCapAABB)) nodeHitPotential = true;
            }

            if (!nodeHitPotential)
            {
                nodeIdx++;
                continue;
            }

            auto subAABBIt = meshShape->m_subAABBMap.find(node.Mesh);
            bool hasSubAABB = (subAABBIt != meshShape->m_subAABBMap.end());

            DirectX::XMMATRIX mNodeWorld = DirectX::XMLoadFloat4x4(&nodeWorld);

            uint32_t meshDataIdx = 0;
            for (const auto& mesh : node.Mesh->GetSourceMeshDatas()) {

                auto processFace = [&](
                    const KdModelData::FaceData& face,
                    uint32_t faceIdx,
                    KdVector3& outPush,
                    KdCollisionResult& outResult,
                    bool& outHit)
                    {
                        if (hasDestroyedFaces &&
                            breakableComp->IsFaceDestroyedFast(nodeIdx, (int)meshDataIdx, faceIdx))
                        {
                            return;
                        }
                        outHit = false;

                        if (breakableComp &&
                            breakableComp->IsFaceDestroyedFast(nodeIdx, (int)meshDataIdx, faceIdx))
                        {
                            return;
                        }

                        DirectX::XMVECTOR V0 = DirectX::XMVector3Transform(
                            DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[0]]), mNodeWorld);
                        DirectX::XMVECTOR V1 = DirectX::XMVector3Transform(
                            DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[1]]), mNodeWorld);
                        DirectX::XMVECTOR V2 = DirectX::XMVector3Transform(
                            DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[2]]), mNodeWorld);

                        KdVector3 v[3];
                        DirectX::XMStoreFloat3(&v[0], V0);
                        DirectX::XMStoreFloat3(&v[1], V1);
                        DirectX::XMStoreFloat3(&v[2], V2);

                        KdVector3 pushWorld;
                        KdVector3 hitPos;
                        bool faceHit = false;

                        if (typeA == KdCollisionShape::ShapeId::Sphere)
                        {
                            const auto* sphere = static_cast<const KdCollisionShapeSphere*>(shapeA);
                            faceHit = CheckSphereVsTriangleFace(sphere, worldA, v, pushWorld, hitPos);
                        }
                        else if (typeA == KdCollisionShape::ShapeId::Box)
                        {
                            const auto* box = static_cast<const KdCollisionShapeBox*>(shapeA);
                            faceHit = CheckBoxVsTriangleFace(box, worldA, nodeToBoxLocal, v, pushWorld);
                            hitPos = (v[0] + v[1] + v[2]) / 3.0f;
                        }
                        else if (typeA == KdCollisionShape::ShapeId::Capsule)
                        {
                            const auto* cap = static_cast<const KdCollisionShapeCapsule*>(shapeA);
                            // ★ CheckCapsuleVsTriangleFace内部で既にGetCapsuleWorldRadiusを使う想定
                            faceHit = CheckCapsuleVsTriangleFace(cap, worldA, v, pushWorld, hitPos);
                        }

                        if (faceHit)
                        {
                            outHit = true;
                            outPush = pushWorld;
                            outResult.nodeIndex = nodeIdx;
                            outResult.hitPos = hitPos;
                        }
                    };

                if (hasSubAABB)
                {
                    for (const auto& sub : subAABBIt->second)
                    {
                        if (sub.meshDataIdx != meshDataIdx) continue;

                        bool subHit = false;
                        if (typeA == KdCollisionShape::ShapeId::Sphere)  subHit = sub.box.Intersects(localSphere);
                        else if (typeA == KdCollisionShape::ShapeId::Box) subHit = sub.box.Intersects(localOBB);
                        else if (typeA == KdCollisionShape::ShapeId::Capsule) subHit = sub.box.Intersects(localCapAABB);
                        if (!subHit) continue;

                        std::vector<uint32_t> faceIndices;
                        for (uint32_t f = sub.faceStart; f < sub.faceStart + sub.faceCount; ++f)
                        {
                            if (f < mesh.FaceDatas.size())
                            {
                                faceIndices.push_back(f);
                            }
                        }

                        std::mutex resultMutex;
                        std::vector<KdVector3> localPushes;
                        bool localHit = false;
                        KdCollisionResult localResult;

                        std::for_each(
                            std::execution::par,
                            faceIndices.begin(),
                            faceIndices.end(),
                            [&](uint32_t f)
                            {
                                KdVector3 threadPush;
                                KdCollisionResult threadResult;
                                bool threadHit = false;

                                processFace(mesh.FaceDatas[f], f, threadPush, threadResult, threadHit);

                                if (threadHit)
                                {
                                    std::lock_guard<std::mutex> lock(resultMutex);
                                    localPushes.push_back(threadPush);
                                    localHit = true;
                                    localResult = threadResult;
                                }
                            }
                        );

                        if (localHit)
                        {
                            hit = true;
                            result = localResult;
                            for (auto& p : localPushes)
                            {
                                AccumulatePushVector(hitPushes, p);
                            }
                        }
                    }
                }
                else
                {
                    std::vector<uint32_t> faceIndices;
                    faceIndices.reserve(mesh.FaceDatas.size());
                    for (uint32_t f = 0; f < (uint32_t)mesh.FaceDatas.size(); ++f)
                    {
                        faceIndices.push_back(f);
                    }

                    std::mutex resultMutex;
                    std::vector<KdVector3> localPushes;
                    bool localHit = false;
                    KdCollisionResult localResult;

                    std::for_each(
                        std::execution::par,
                        faceIndices.begin(),
                        faceIndices.end(),
                        [&](uint32_t f)
                        {
                            KdVector3 threadPush;
                            KdCollisionResult threadResult;
                            bool threadHit = false;

                            processFace(mesh.FaceDatas[f], f, threadPush, threadResult, threadHit);

                            if (threadHit)
                            {
                                std::lock_guard<std::mutex> lock(resultMutex);
                                localPushes.push_back(threadPush);
                                localHit = true;
                                localResult = threadResult;
                            }
                        }
                    );

                    if (localHit)
                    {
                        hit = true;
                        result = localResult;
                        for (auto& p : localPushes)
                        {
                            AccumulatePushVector(hitPushes, p);
                        }
                    }
                }

                meshDataIdx++;
            }
            nodeIdx++;
        }

        if (hit) {
            for (const auto& p : hitPushes) {
                totalPush += p;
            }
            result.isHit = true;
            result.pushVector = totalPush;
            return true;
        }
    }

    return false;
}
void KdCollisionShape::Editor_ImGui() {
    ImGui::DragFloat3(u8"オフセット", &m_offset.x, 0.01f);

    if (ImGui::TreeNode(u8"衝突タグの設定 (m_tags)")) {
        auto ToggleTag = [&](const char* label, UINT tag) {
            bool isSet = (m_tags & tag);
            if (ImGui::Checkbox(label, &isSet)) {
                if (isSet)
                    m_tags |= tag;
                else
                    m_tags &= ~tag;
            }
            };

        ToggleTag(u8"Character", CollisionTags::Character);
        ToggleTag(u8"StageObject", CollisionTags::StageObject);
        ToggleTag(u8"BreakableObject", CollisionTags::BreakableObject);
        ToggleTag(u8"SuckObject", CollisionTags::SuckObject);

        ImGui::Separator();
        if (ImGui::Button(u8"全て選択"))
            m_tags = CollisionTags::All;
        ImGui::SameLine();
        if (ImGui::Button(u8"全て解除"))
            m_tags = 0;

        ImGui::TreePop();
    }
}

void KdCollisionShapeBox::Deserialize(const nlohmann::json& jsonObj) {
    KdJsonUtility::GetArray(jsonObj, "Offset", &m_offset.x, 3);
    KdJsonUtility::GetValue(jsonObj, "Tags", &m_tags);
    KdJsonUtility::GetValue(jsonObj, "Width", &m_width);
    KdJsonUtility::GetValue(jsonObj, "Height", &m_height);
    KdJsonUtility::GetValue(jsonObj, "Depth", &m_depth);
}

void KdCollisionShapeBox::Serialize(nlohmann::json& outJson) const {
    outJson["Offset"] = KdJsonUtility::CreateArray(&m_offset.x, 3);
    outJson["Tags"] = m_tags;
    outJson["Width"] = m_width;
    outJson["Height"] = m_height;
    outJson["Depth"] = m_depth;
}

void KdCollisionShapeBox::Editor_ImGui() {
    KdCollisionShape::Editor_ImGui();
    if (ImGui::DragFloat(u8"幅", &m_width, 0.01f)) {
        if (m_width < 0.01f)
            m_width = 0.01f;
    }
    if (ImGui::DragFloat(u8"高さ", &m_height, 0.01f)) {
        if (m_height < 0.01f)
            m_height = 0.01f;
    }
    if (ImGui::DragFloat(u8"奥行", &m_depth, 0.01f)) {
        if (m_depth < 0.01f)
            m_depth = 0.01f;
    }
}

void KdCollisionShapeSphere::Deserialize(const nlohmann::json& jsonObj) {
    KdJsonUtility::GetArray(jsonObj, "Offset", &m_offset.x, 3);
    KdJsonUtility::GetValue(jsonObj, "Tags", &m_tags);
    KdJsonUtility::GetValue(jsonObj, "Radius", &radius);
}

void KdCollisionShapeSphere::Serialize(nlohmann::json& outJson) const {
    outJson["Offset"] = KdJsonUtility::CreateArray(&m_offset.x, 3);
    outJson["Tags"] = m_tags;
    outJson["Radius"] = radius;
}

void KdCollisionShapeSphere::Editor_ImGui() {
    KdCollisionShape::Editor_ImGui();
    if (ImGui::DragFloat(u8"半径", &radius, 0.01f)) {
        if (radius < 0.01f)
            radius = 0.01f;
    }
}

void KdCollisionShapeCapsule::Deserialize(const nlohmann::json& jsonObj) {
    KdJsonUtility::GetArray(jsonObj, "Offset", &m_offset.x, 3);
    KdJsonUtility::GetValue(jsonObj, "Tags", &m_tags);
    KdJsonUtility::GetValue(jsonObj, "Radius", &radius);
    KdJsonUtility::GetValue(jsonObj, "Height", &height);
}

void KdCollisionShapeCapsule::Serialize(nlohmann::json& outJson) const {
    outJson["Offset"] = KdJsonUtility::CreateArray(&m_offset.x, 3);
    outJson["Tags"] = m_tags;
    outJson["Radius"] = radius;
    outJson["Height"] = height;
}

void KdCollisionShapeCapsule::Editor_ImGui() {
    KdCollisionShape::Editor_ImGui();
    if (ImGui::DragFloat(u8"半径", &radius, 0.01f)) {
        if (radius < 0.01f)
            radius = 0.01f;
    }
    if (ImGui::DragFloat(u8"高さ", &height, 0.01f)) {
        if (height < 0.01f)
            height = 0.01f;
    }
}

DirectX::BoundingBox KdCollisionShapeCapsule::GetWorldAABB(const KdMatrix& world) const
{
    KdVector3 p1, p2;
    GetCapsulePoints(this, world, p1, p2);
    float r = GetCapsuleWorldRadius(this, world);      // ★ 変更
    KdVector3 minP = KdVector3::Min(p1, p2) - KdVector3(r, r, r);
    KdVector3 maxP = KdVector3::Max(p1, p2) + KdVector3(r, r, r);
    DirectX::BoundingBox box;
    DirectX::BoundingBox::CreateFromPoints(box, minP, maxP);
    return box;
}

void KdCollisionShapeMesh::Deserialize(const nlohmann::json& jsonObj) {
    KdJsonUtility::GetArray(jsonObj, "Offset", &m_offset.x, 3);
    KdJsonUtility::GetValue(jsonObj, "Tags", &m_tags);
    if (jsonObj.contains("ModelGuid")) {
        std::string guid = jsonObj["ModelGuid"];
        std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
        if (!path.empty()) {
            m_model = KdResourceManager::GetInstance().LoadAsset<KdModel>(path);
        }
    }
}

void KdCollisionShapeMesh::Serialize(nlohmann::json& outJson) const {
    outJson["Offset"] = KdJsonUtility::CreateArray(&m_offset.x, 3);
    outJson["Tags"] = m_tags;
    // モデルのGUIDを保存（※現状モデルデータ側に取得口がないため、保存時は未対応）
    // outJson["ModelGuid"] = ...
}

void KdCollisionShapeMesh::Editor_ImGui() {
    KdCollisionShape::Editor_ImGui();
    ImGui::Text(u8"メッシュ形状");
    // TODO: モデル選択
}


// ★ キャッシュ判定：行列が前回と同じなら何もしない
void KdCollisionShapeMesh::EnsureWorldAABB(const KdMatrix& world) const
{
    if (m_triangles.empty() && !m_model)
        return;

    if (m_isAABBInit)
    {
        bool isSame = true;
        for (int i = 0; i < 16; ++i)
        {
            if (std::abs(m_prevWorld.m[i / 4][i % 4] - world.m[i / 4][i % 4]) > 1e-5f)
            {
                isSame = false;
                break;
            }
        }
        if (isSame) return; // ★ キャッシュヒット：再計算せずreturn
    }

    // キャッシュミス：実際に再計算する
    RecalculateWorldAABB(world);
    m_prevWorld = world;
    m_isAABBInit = true;
}

// ★ 実際のAABB計算処理（元のUpdateWorldAABBの後半部分をそのまま移動）
void KdCollisionShapeMesh::RecalculateWorldAABB(const KdMatrix& world) const
{
    // m_triangles が設定されている場合は独自三角形リストから AABB を計算
    if (!m_triangles.empty())
    {
        KdMatrix meshWorld = KdMatrix::CreateTranslation(m_offset) * world;
        std::vector<KdVector3> points;
        points.reserve(m_triangles.size() * 3);
        for (const auto& tri : m_triangles)
        {
            points.push_back(KdVector3::Transform(tri.p0, meshWorld));
            points.push_back(KdVector3::Transform(tri.p1, meshWorld));
            points.push_back(KdVector3::Transform(tri.p2, meshWorld));
        }
        DirectX::BoundingBox::CreateFromPoints(m_worldAABB, points.size(), points.data(), sizeof(KdVector3));
        return;
    }

    // 全ノードのAABBを結合
    bool first = true;
    for (auto& node : m_model->GetAllNodes())
    {
        if (!node.Mesh)
            continue;

        KdMatrix nodeWorld = node.Transform.GetLocalMatrix() *
            KdMatrix::CreateTranslation(m_offset) * world;
        DirectX::BoundingBox nodeAABB = node.Mesh->GetBoundingBox();

        DirectX::BoundingOrientedBox bob;
        DirectX::BoundingOrientedBox::CreateFromBoundingBox(bob, nodeAABB);
        bob.Transform(bob, nodeWorld);

        KdVector3 corners[8];
        bob.GetCorners(corners);

        DirectX::BoundingBox worldNodeAABB;
        DirectX::BoundingBox::CreateFromPoints(worldNodeAABB, 8, corners, sizeof(KdVector3));

        if (first)
        {
            m_worldAABB = worldNodeAABB;
            first = false;
        }
        else
        {
            DirectX::BoundingBox::CreateMerged(m_worldAABB, m_worldAABB, worldNodeAABB);
        }
    }
}
void KdCollisionShapeMesh::RebuildTriangleBatches() const
{
    m_triangleBatches.clear();
    m_triangleBatchesDirty = false;

    if (m_triangles.empty())
        return;

    // ★ RebuildSubAABBsと同じバッチサイズ(200)で分割
    const uint32_t batchSize = 200;

    for (uint32_t start = 0; start < m_triangles.size(); start += batchSize)
    {
        uint32_t count = std::min(batchSize, (uint32_t)m_triangles.size() - start);

        TriangleBatch batch;
        batch.start = start;
        batch.count = count;

        // このバッチに含まれる三角形の頂点からローカル空間のAABBを作る
        std::vector<KdVector3> points;
        points.reserve(count * 3);
        for (uint32_t i = start; i < start + count; ++i)
        {
            points.push_back(m_triangles[i].p0);
            points.push_back(m_triangles[i].p1);
            points.push_back(m_triangles[i].p2);
        }

        DirectX::BoundingBox::CreateFromPoints(
            batch.localBox, points.size(), points.data(), sizeof(KdVector3));

        m_triangleBatches.push_back(batch);
    }
}
void KdCollisionShapeBox::UpdateWorldAABB(const KdMatrix& world) {
    KdVector3 center = KdVector3::Transform(m_offset, world);
    KdVector3 extents = { m_width * 0.5f, m_height * 0.5f, m_depth * 0.5f };

    // OBBを包含するAABBを作成
    DirectX::BoundingOrientedBox bob(center, extents,
        world.GetRotationQuaternion());

    KdVector3 corners[8];
    bob.GetCorners(corners);
    DirectX::BoundingBox::CreateFromPoints(m_worldAABB, 8, corners,
        sizeof(KdVector3));
}

void KdCollisionShapeSphere::UpdateWorldAABB(const KdMatrix& world) {
    KdVector3 center = KdVector3::Transform(m_offset, world);
    m_worldAABB.Center = center;
    m_worldAABB.Extents = { radius, radius, radius };
}

void KdCollisionShapeCapsule::UpdateWorldAABB(const KdMatrix& world) {
    KdVector3 p1, p2;
    GetCapsulePoints(this, world, p1, p2);

    KdVector3 minP = KdVector3::Min(p1, p2) - KdVector3(radius, radius, radius);
    KdVector3 maxP = KdVector3::Max(p1, p2) + KdVector3(radius, radius, radius);

    DirectX::BoundingBox::CreateFromPoints(m_worldAABB, minP, maxP);
}

void KdCollisionShapeMesh::UpdateWorldAABB(const KdMatrix& world)
{
    // ★ 中身は共通処理に一本化。UpdateWorldAABB自身は薄いラッパーになる
    EnsureWorldAABB(world);
}

void KdCollisionShapeBox::CollisionDetection(
    std::vector<KdCollisionResult>& outResults, UINT collisionMask) {
    CollisionDetectionCommon(outResults, collisionMask);
}

void KdCollisionShapeSphere::CollisionDetection(
    std::vector<KdCollisionResult>& outResults, UINT collisionMask) {
    CollisionDetectionCommon(outResults, collisionMask);
}

void KdCollisionShapeCapsule::CollisionDetection(
    std::vector<KdCollisionResult>& outResults, UINT collisionMask) {
    CollisionDetectionCommon(outResults, collisionMask);
}

void KdCollisionShapeMesh::CollisionDetection(
    std::vector<KdCollisionResult>& outResults, UINT collisionMask) {
    CollisionDetectionCommon(outResults, collisionMask);
}
//===================================================
// レイ判定の実装
//===================================================

//===================================================
// KdCollisionShape 共通処理
//===================================================

// ★ 追加：Box/Sphere/Capsule/Meshのどの形状でも同一だったCollisionDetection実装を集約
void KdCollisionShape::CollisionDetectionCommon(
    std::vector<KdCollisionResult>& outResults, UINT collisionMask) {
    auto myGo = m_gameObject.lock();
    if (!myGo) return;

    KdMatrix myWorld = myGo->GetTransform()->GetWorldMatrix();
    const auto& activeColliders = KdColliderManager::GetInstance().GetActiveCollider();

    for (auto& other : activeColliders) {
        if (!other || other.get() == this)
            continue;
        // タグの判定
        if (!(other->m_tags & collisionMask))
            continue;
        if (auto otherGo = other->m_gameObject.lock()) {
            KdMatrix otherWorld = otherGo->GetTransform()->GetWorldMatrix();
            KdCollisionResult res;
            res.other = other;
            if (KdCheckCollisionShape(res, this, myWorld, other.get(), otherWorld)) {
                outResults.push_back(res);
            }
        }
    }
}
bool KdCollisionShapeBox::RayCast(const KdRayInfo& ray, KdRayResult& out) {
    if (auto myGo = m_gameObject.lock()) {
        KdMatrix myWorld = myGo->GetTransform()->GetWorldMatrix();
        KdVector3 center = KdVector3::Transform(m_offset, myWorld);
        KdVector3 extents = { m_width * 0.5f, m_height * 0.5f, m_depth * 0.5f };

        DirectX::BoundingOrientedBox bob(center, extents,
            myWorld.GetRotationQuaternion());

        float dist = 0;
        if (bob.Intersects(ray.startPos, ray.rayDir, dist)) {
            // 距離が0以下の場合は無視（精度の問題による自身へのヒット防止）
            if (dist > 1e-4f && dist <= ray.range) {
                out.isHit = true;
                out.distance = dist;
                out.other = shared_from_this();

                // 衝突地点
                out.hitPos = ray.startPos + ray.rayDir * dist;

                // 法線の計算 (Boxのローカル空間で判定)
                KdMatrix invWorld = myWorld.Invert();
                KdVector3 localHitPos =
                    KdVector3::Transform(out.hitPos, invWorld) - m_offset;
                KdVector3 localNormal = { 0, 0, 0 };
                float minRelDist = FLT_MAX;

                // 各面への距離をチェックして、最も近い面の法線を採用する
                float dx = extents.x - std::abs(localHitPos.x);
                float dy = extents.y - std::abs(localHitPos.y);
                float dz = extents.z - std::abs(localHitPos.z);

                if (dx < dy && dx < dz)
                    localNormal.x = (localHitPos.x > 0) ? 1.0f : -1.0f;
                else if (dy < dz)
                    localNormal.y = (localHitPos.y > 0) ? 1.0f : -1.0f;
                else
                    localNormal.z = (localHitPos.z > 0) ? 1.0f : -1.0f;

                out.hitNormal = KdVector3::TransformNormal(localNormal, myWorld);
                out.hitNormal.Normalize();

                return true;
            }
        }
    }
    return false;
}

bool KdCollisionShapeSphere::RayCast(const KdRayInfo& ray, KdRayResult& out) {
    if (auto myGo = m_gameObject.lock()) {
        KdMatrix myWorld = myGo->GetTransform()->GetWorldMatrix();
        KdVector3 center = KdVector3::Transform(m_offset, myWorld);
        DirectX::BoundingSphere bs(center, radius);

        float dist = 0;
        if (bs.Intersects(ray.startPos, ray.rayDir, dist)) {
            if (dist > 1e-4f && dist <= ray.range) {
                out.isHit = true;
                out.distance = dist;
                out.other = shared_from_this();

                // 衝突地点
                out.hitPos = ray.startPos + ray.rayDir * dist;

                // 法線
                out.hitNormal = (out.hitPos - center);
                out.hitNormal.Normalize();

                return true;
            }
        }
    }
    return false;
}

bool KdCollisionShapeCapsule::RayCast(const KdRayInfo& ray, KdRayResult& out) {
    if (auto myGo = m_gameObject.lock()) {
        KdMatrix world = myGo->GetTransform()->GetWorldMatrix();
        KdVector3 p1, p2;
        GetCapsulePoints(this, world, p1, p2);

        // カプセルの軸（線分）
        KdVector3 axis = p2 - p1;
        float height = axis.Length();
        if (height > 0)
            axis /= height;
        else
            axis = { 0, 1, 0 };

        // レイとカプセルの交差判定
        // 本来は解析的に解く（Cylinder + 2 Spheres）
        // ここでは簡易的に、軸上の最近接点とその距離を用いて近似およびSphere判定の組み合わせを行う

        float minDist = FLT_MAX;
        bool hit = false;

        // 1. 各端点の球判定
        DirectX::BoundingSphere s1(p1, radius);
        DirectX::BoundingSphere s2(p2, radius);
        float d1 = 0, d2 = 0;
        if (s1.Intersects(ray.startPos, ray.rayDir, d1)) {
            if (d1 < minDist)
                minDist = d1;
            hit = true;
        }
        if (s2.Intersects(ray.startPos, ray.rayDir, d2)) {
            if (d2 < minDist)
                minDist = d2;
            hit = true;
        }

        // 2. 円柱部分の判定 (無限円柱との交差判定を高さで切る)
        {
            KdVector3 d = ray.rayDir;
            KdVector3 m = ray.startPos - p1;
            float md = m.Dot(d);
            float ma = m.Dot(axis);
            float ad = axis.Dot(d);
            float a = 1.0f - ad * ad;
            float b = 2.0f * (m.Dot(d) - m.Dot(axis) * ad);
            float c = m.LengthSquared() - m.Dot(axis) * m.Dot(axis) - radius * radius;

            if (std::abs(a) > 1e-6f) {
                float discr = b * b - 4.0f * a * c;
                if (discr >= 0) {
                    float t = (-b - sqrt(discr)) / (2.0f * a);
                    if (t > 0) {
                        KdVector3 hitP = ray.startPos + ray.rayDir * t;
                        float h = (hitP - p1).Dot(axis);
                        if (h >= 0 && h <= height) {
                            if (t < minDist)
                                minDist = t;
                            hit = true;
                        }
                    }
                }
            }
        }

        if (hit && minDist > 1e-4f && minDist <= ray.range) {
            out.isHit = true;
            out.distance = minDist;
            out.other = shared_from_this();

            // 衝突地点
            out.hitPos = ray.startPos + ray.rayDir * minDist;

            // 法線 (軸上の最近接点から衝突地点への方向)
            KdVector3 closestOnAxis =
                KdMath::ClosestPointOnSegmentToPoint(p1, p2, out.hitPos);
            out.hitNormal = out.hitPos - closestOnAxis;
            if (out.hitNormal.LengthSquared() < 1e-6f) {
                // 中心を完全に通る場合はレイの逆方向を仮の法線とする
                out.hitNormal = -ray.rayDir;
            }
            out.hitNormal.Normalize();

            return true;
        }
    }
    return false;
}

void KdCollisionShapeMesh::RebuildSubAABBs() {
    m_subAABBMap.clear();
    if (!m_model)
        return;

    for (auto& node : m_model->GetAllNodes()) {
        if (!node.Mesh)
            continue;
        auto& mesh = node.Mesh;
        if (m_subAABBMap.count(mesh))
            continue;

        auto& subAABBs = m_subAABBMap[mesh];

        uint32_t meshDataIdx = 0;
        for (auto& meshData : mesh->GetSourceMeshDatas()) {
            // 200面ごとにバッチを作成 (バランスの良いサイズ)
            const uint32_t batchSize = 200;
            for (uint32_t i = 0; i < meshData.FaceDatas.size(); i += batchSize) {
                uint32_t count =
                    std::min(batchSize, (uint32_t)meshData.FaceDatas.size() - i);
                SubMeshAABB sub;
                sub.meshDataIdx = meshDataIdx;
                sub.faceStart = i;
                sub.faceCount = count;

                // バッチ全体のAABBを計算
                KdVector3 minPos = { FLT_MAX, FLT_MAX, FLT_MAX };
                KdVector3 maxPos = { -FLT_MAX, -FLT_MAX, -FLT_MAX };

                for (uint32_t f = i; f < i + count; ++f) {
                    for (int v = 0; v < 3; ++v) {
                        const KdVector3& pos =
                            meshData.Vertex.PosList[meshData.FaceDatas[f].Idx[v]];
                        minPos = KdVector3::Min(minPos, pos);
                        maxPos = KdVector3::Max(maxPos, pos);
                    }
                }
                DirectX::BoundingBox::CreateFromPoints(sub.box, minPos, maxPos);
                subAABBs.push_back(sub);
            }
            meshDataIdx++;
        }
    }
}

bool KdCollisionShapeMesh::RayCast(const KdRayInfo& ray, KdRayResult& out) {
    if (m_triangles.empty() && !m_model)
        return false;

    auto myGo = m_gameObject.lock();
    if (!myGo)
        return false;

    KdMatrix world = myGo->GetTransform()->GetWorldMatrix();
    float minDist = FLT_MAX;
    bool hit = false;
    KdVector3 finalNormal = { 0, 1, 0 };

    // ★ 独自三角形リスト (m_triangles) が設定されている場合のレイ判定
    if (!m_triangles.empty()) {
        float dummyDist = 0;
        if (!m_worldAABB.Intersects(ray.startPos, ray.rayDir, dummyDist) || dummyDist > ray.range)
        {
            return false;
        }

        KdMatrix meshWorld = KdMatrix::CreateTranslation(m_offset) * world;
        KdMatrix invMeshWorld = meshWorld.Invert();

        KdVector3 localRayStart = KdVector3::Transform(ray.startPos, invMeshWorld);
        KdVector3 localRayDir = KdVector3::TransformNormal(ray.rayDir, invMeshWorld);
        float rayScale = localRayDir.Length();
        if (rayScale > 1e-6f) {
            KdVector3 normalizedLocalRayDir = localRayDir / rayScale;
           
            for (const auto& tri : m_triangles) 
            {
               
                KdVector3 e1 = tri.p1 - tri.p0;
                KdVector3 e2 = tri.p2 - tri.p0;
                KdVector3 localNormal = e1.Cross(e2);
                if (m_isBackfaceCulling && localNormal.Dot(localRayDir) > 0) continue;

                float localDist = 0;
                if (DirectX::TriangleTests::Intersects(localRayStart, normalizedLocalRayDir, tri.p0, tri.p1, tri.p2, localDist)) {
                    float worldDist = localDist / rayScale;
                    if (worldDist > 0 && worldDist < minDist && worldDist <= ray.range) {
                        minDist = worldDist;
                        hit = true;
                        out.nodeIndex = 0;
                        finalNormal = KdVector3::TransformNormal(localNormal, meshWorld);
                    }
                }
            }
        }

        if (hit) {
            out.isHit = true;
            out.distance = minDist;
            out.hitPos = ray.startPos + ray.rayDir * minDist;
            out.hitNormal = finalNormal;
            out.hitNormal.Normalize();
            out.other = shared_from_this();
            return true;
        }
        return false;
    }

    // キャッシュが空なら構築 (遅延初期化)
    if (m_subAABBMap.empty())
        RebuildSubAABBs();

    // レンダラー・破壊コンポーネントを取得（非表示ノードおよび破壊済み面の判定スキップ用）
    auto modelRenderer = myGo->GetComponent<KdModelRendererComponent>();
    auto breakableComp = myGo->GetComponent<KdBreakableComponent>();

    int nodeIdx = 0;
    for (auto& node : m_model->GetAllNodes())
    {
        if (!node.Mesh)
        {
            nodeIdx++;
            continue;
        }

        // 非表示設定のノードは当たり判定もスキップ
        if (modelRenderer && modelRenderer->GetNodeVisibility(nodeIdx) == false)
        {
            nodeIdx++;
            continue;
        }

        // ノードのワールド行列
        KdMatrix nodeWorld = node.Transform.GetLocalMatrix() *
            KdMatrix::CreateTranslation(m_offset) * world;
        KdMatrix invNodeWorld = nodeWorld.Invert();

        // レイをローカル空間に変換
        KdVector3 localRayStart = KdVector3::Transform(ray.startPos, invNodeWorld);
        KdVector3 localRayDir =
            KdVector3::TransformNormal(ray.rayDir, invNodeWorld);
        float rayScale = localRayDir.Length();
        if (rayScale < 1e-6f)
        {
            nodeIdx++;
            continue;
        }

        KdVector3 normalizedLocalRayDir = localRayDir / rayScale;

        // ノード全体のAABB判定
        float localNodeDist = 0;
        if (!node.Mesh->GetBoundingBox().Intersects(
            localRayStart, normalizedLocalRayDir, localNodeDist))
        {
            nodeIdx++;
            continue;
        }

        if (localNodeDist / rayScale > minDist)
        {
            nodeIdx++;
            continue;
        }
        if (localNodeDist / rayScale > ray.range)
        {
            nodeIdx++;
            continue;
        }

        // サブAABBによる枝刈り判定
        auto it = m_subAABBMap.find(node.Mesh);
        if (it == m_subAABBMap.end())
        {
            nodeIdx++;
            continue;
        }

        const auto& subAABBs = it->second;
        const auto& meshDatas = node.Mesh->GetSourceMeshDatas();

        uint32_t meshDataIdx = 0;
        for (auto& mesh : meshDatas) {
            // このメッシュに対応するサブAABBを走査
            for (const auto& sub : subAABBs) {
                // 対応するメッシュデータ以外のバッチはスキップ
                if (sub.meshDataIdx != meshDataIdx)
                    continue;

                float subDist = 0;
                if (!sub.box.Intersects(localRayStart, normalizedLocalRayDir, subDist))
                    continue;

                // 既に最短距離が見つかっているならスキップ
                if (subDist / rayScale > minDist)
                    continue;

                // バッチ内のポリゴンを判定
                for (uint32_t f = sub.faceStart; f < sub.faceStart + sub.faceCount;
                    ++f) {
                    if (f >= mesh.FaceDatas.size()) continue;

                    // 破壊済み面の判定スキップ
                    if (breakableComp && breakableComp->IsFaceDestroyed(nodeIdx, (int)meshDataIdx, f))
                    {
                        continue;
                    }

                    const auto& face = mesh.FaceDatas[f];
                    const KdVector3& v0 = mesh.Vertex.PosList[face.Idx[0]];
                    const KdVector3& v1 = mesh.Vertex.PosList[face.Idx[1]];
                    const KdVector3& v2 = mesh.Vertex.PosList[face.Idx[2]];

                    // 法線の計算
                    KdVector3 e1 = v1 - v0;
                    KdVector3 e2 = v2 - v0;
                    KdVector3 localNormal = e1.Cross(e2);

                    // 裏面カリング (レイの方向と法線が同じ向きならスキップ)
                    if (m_isBackfaceCulling) {
                        if (localNormal.Dot(localRayDir) > 0)
                            continue;
                    }

                    float localDist = 0;
                    if (DirectX::TriangleTests::Intersects(localRayStart,
                        normalizedLocalRayDir, v0, v1,
                        v2, localDist)) {
                        float worldDist = localDist / rayScale;
                        if (worldDist > 0 && worldDist < minDist &&
                            worldDist <= ray.range) {
                            minDist = worldDist;
                            hit = true;
                            out.nodeIndex = nodeIdx; // 当たったノードを記録
                            finalNormal = KdVector3::TransformNormal(localNormal, nodeWorld);
                        }
                    }
                }
            }
            meshDataIdx++;
        }
        nodeIdx++; // 次のノードへ
    }
    


    if (hit) {
        out.isHit = true;
        out.distance = minDist;
        out.hitPos = ray.startPos + ray.rayDir * minDist;
        out.hitNormal = finalNormal;
        out.hitNormal.Normalize();
        out.other = shared_from_this();
        return true;
    }
    return false;
}

KdRayResult KdColliderManager::RayCast(const KdRayInfo& ray,
    std::vector<KdRayResult>* outResults) {
    KdRayResult closest;
    closest.distance = FLT_MAX;

    // レイ判定のデバッグ表示 (エディタ表示時のみ)
    /*if (KdEditorData::GetInstance().m_showImGui) {
        KdDebugDrawer::GetInstance().AddDebugLine(
            ray.startPos, ray.startPos + ray.rayDir * ray.range, { 1, 0, 0, 1 });
    }*/

    for (auto& col : m_colliders) {
        // タグフィルタリング
        if (!(col->m_tags & ray.collisionMask))
            continue;

        // 自分自身を無視
        if (ray.m_ignoreObject && col->m_gameObject.lock() == ray.m_ignoreObject)
            continue;

        // ブロードフェーズ(AABB)判定
        float aabbDist = 0;
        if (!col->m_worldAABB.Intersects(ray.startPos, ray.rayDir, aabbDist))
            continue;

        // レイの有効範囲外ならスキップ
        if (aabbDist > ray.range)
            continue;

        // すでに当たっている最短距離より遠い場合もスキップ
        if (aabbDist > closest.distance)
            continue;

        KdRayResult res;
        if (col->RayCast(ray, res)) {
            if (outResults)
                outResults->push_back(res);

            if (res.distance < closest.distance) {
                closest = res;
            }
        }
    }

    if (closest.distance == FLT_MAX) {
        closest.distance = 0;
        closest.isHit = false;
    }

    return closest;
}

void KdColliderManager::SphereCollision(
    const KdVector3& center,
    float radius,
    UINT collisionMask,
    std::vector<KdCollisionResult>& outResults)
{
    outResults.clear();

    KdCollisionShapeSphere querySphere;
    querySphere.radius = radius;

    // ★ 球の中心を worldA に入れる
    KdMatrix worldA = KdMatrix::CreateTranslation(center);

    for (auto& col : m_colliders)
    {
        if (!col) continue;
        if ((col->m_tags & collisionMask) == 0) continue;

        KdCollisionResult result;

        if (KdCheckCollisionShape(
            result,
            &querySphere, worldA,
            col.get(), col->m_gameObject.lock()->GetTransform()->GetWorldMatrix()))
        {
            result.other = col;
            result.isHit = true;
            outResults.push_back(result);
        }
    }
}


void KdColliderComponent::Awake() {}

void KdColliderComponent::Update() {
    if (m_enable == false) {
        return;
    }

    if (m_collider) {
        auto owner = GetGameObject();
        if (!owner)
            return;

        // メッシュ形状かつモデルが未設定の場合、同一GameObject内のモデルを自動取得する
        if (m_collider->GetShapeId() == KdCollisionShape::Mesh) {
            auto meshShape =
                std::static_pointer_cast<KdCollisionShapeMesh>(m_collider);
            if (meshShape && !meshShape->m_model) {
                // 先頭（最初に見つかった）のモデルレンダラーから取得
                auto modelRenderer = owner->GetComponent<KdModelRendererComponent>();
                if (modelRenderer && modelRenderer->GetSourceModel()) {
                    // 既にロードされているKdModelをそのまま利用する
                    meshShape->m_model = modelRenderer->GetSourceModel();
                }
            }
        }

        // AABBの更新
        m_collider->UpdateWorldAABB(owner->GetTransform()->GetWorldMatrix());

        // トリガー設定の同期
        m_collider->m_isTrigger = m_isTrigger;

        KdColliderManager::GetInstance().RegistCollider(m_collider);
    }
}

void KdColliderComponent::PreDraw() {
    if (m_debugRenderer) {
        m_debugRenderer->PreDraw();
    }
}

void KdColliderComponent::Editor_ImGui() {
    KdComponent::Editor_ImGui();

    ImGui::Checkbox("IsTrigger", &m_isTrigger);

    if (m_collider) {
        ImGui::Text(u8"現在の形状: %s", m_collider->m_name.c_str());
    }
    else {
        ImGui::Text(u8"現在の形状: None");
    }

    // 直書きのリスト
    const char* shapeNames[] = { "Box", "Sphere", "Capsule", "Mesh" };
    static int selectedShapeIndex = 0; // 現在ドロップダウンで選択されている番号

    // ドロップダウンリスト（コンボボックス）を表示
    ImGui::Combo(u8"形状変更", &selectedShapeIndex, shapeNames,
        IM_ARRAYSIZE(shapeNames));
    ImGui::SameLine(); // 隣にボタンを置く
    // 追加ボタンが押されたら
    if (ImGui::Button(u8"選択")) {
        std::shared_ptr<KdCollisionShape> newShape = nullptr;
        // 選択された番号（実質ShapeId）に応じてインスタンスを生成
        switch (selectedShapeIndex) {
        case KdCollisionShape::Box:
            newShape = std::make_shared<KdCollisionShapeBox>();
            break;
        case KdCollisionShape::Sphere:
            newShape = std::make_shared<KdCollisionShapeSphere>();
            break;
        case KdCollisionShape::Capsule:
            newShape = std::make_shared<KdCollisionShapeCapsule>();
            break;
        case KdCollisionShape::Mesh:
            newShape = std::make_shared<KdCollisionShapeMesh>();
            break;
        }
        if (newShape) {
            m_collider = newShape;
            m_collider->m_gameObject = GetGameObject();
        }
    }

    if (m_collider) {
        ImGui::Separator();
        m_collider->Editor_ImGui();

        // エディタ上で変更があった際にデバッグ描画を同期させる
        SyncDebugRenderer();
    }
}

void KdColliderComponent::Deserialize(const nlohmann::json& jsonObj) {
    KdComponent::Deserialize(jsonObj);
    KdJsonUtility::GetValue(jsonObj, "IsTrigger", &m_isTrigger);

    if (jsonObj.contains("ShapeId")) {
        KdCollisionShape::ShapeId id = jsonObj["ShapeId"];
        std::shared_ptr<KdCollisionShape> newShape = nullptr;
        switch (id) {
        case KdCollisionShape::Box:
            newShape = std::make_shared<KdCollisionShapeBox>();
            break;
        case KdCollisionShape::Sphere:
            newShape = std::make_shared<KdCollisionShapeSphere>();
            break;
        case KdCollisionShape::Capsule:
            newShape = std::make_shared<KdCollisionShapeCapsule>();
            break;
        case KdCollisionShape::Mesh:
            newShape = std::make_shared<KdCollisionShapeMesh>();
            break;
        }

        if (newShape) {
            m_collider = newShape;
            m_collider->m_gameObject = GetGameObject();
            m_collider->Deserialize(jsonObj["ShapeData"]);
        }
    }

    SyncDebugRenderer();
}

void KdColliderComponent::Serialize(nlohmann::json& outJson) const {
    KdComponent::Serialize(outJson);
    outJson["IsTrigger"] = m_isTrigger;

    if (m_collider) {
        outJson["ShapeId"] = m_collider->GetShapeId();
        nlohmann::json shapeData;
        m_collider->Serialize(shapeData);
        outJson["ShapeData"] = shapeData;
    }
}

bool KdColliderComponent::HitCheck(UINT collisionMask) {
    m_results.clear();
    if (m_enable == false) {
        return false;
    }

    m_pushBack = {};
    if (m_collider) {
        m_collider->CollisionDetection(m_results, collisionMask);
    }

    // 簡易版全ての判定の差し戻し合計を計算
    if (!m_isTrigger) {
        for (auto& r : m_results) {
            if (auto otherShape = r.other.lock()) {
                // 相手がトリガーでない場合のみ押し戻しを計算
                if (!otherShape->m_isTrigger) {
                    m_pushBack += r.pushVector;
                }
            }
        }
    }
    return !m_results.empty();
}

void KdColliderComponent::SyncDebugRenderer() {
    if (!m_collider)
        return;

    auto go = GetGameObject();
    if (!go)
        return;

    if (!m_debugRenderer) {
        m_debugRenderer = std::make_shared<KdPrimitiveRenderer>();
        m_debugRenderer->SetGameObject(GetGameObject());
        m_debugRenderer
            ->Start(); // コンポーネントリストを通さないため、明示的に初期化を呼ぶ
    }

    auto debugRender = m_debugRenderer;

    if (!debugRender)
        return;

    switch (m_collider->GetShapeId()) {
    case KdCollisionShape::Box: {
        auto shape = std::dynamic_pointer_cast<KdPrimitiveRenderer::BoxShape>(
            debugRender->GetShape());
        if (!shape) {
            debugRender->CreateShape(KdPrimitiveRenderer::Box);
            shape = std::static_pointer_cast<KdPrimitiveRenderer::BoxShape>(
                debugRender->GetShape());
        }
        auto colShape = static_cast<const KdCollisionShapeBox*>(m_collider.get());
        if (shape && colShape) {
            shape->SetExtents({ colShape->m_width * 0.5f, colShape->m_height * 0.5f,
                               colShape->m_depth * 0.5f });
            shape->m_localOffset = colShape->m_offset;
        }
        break;
    }
    case KdCollisionShape::Sphere: {
        auto shape = std::dynamic_pointer_cast<KdPrimitiveRenderer::SphereShape>(
            debugRender->GetShape());
        if (!shape) {
            debugRender->CreateShape(KdPrimitiveRenderer::Sphere);
            shape = std::static_pointer_cast<KdPrimitiveRenderer::SphereShape>(
                debugRender->GetShape());
        }
        auto colShape =
            static_cast<const KdCollisionShapeSphere*>(m_collider.get());
        if (shape && colShape) {
            shape->SetRadius(colShape->radius);
            shape->m_localOffset = colShape->m_offset;
        }
        break;
    }
    case KdCollisionShape::Capsule: {
        auto shape = std::dynamic_pointer_cast<KdPrimitiveRenderer::CapsuleShape>(
            debugRender->GetShape());
        if (!shape) {
            debugRender->CreateShape(KdPrimitiveRenderer::Capsule);
            shape = std::static_pointer_cast<KdPrimitiveRenderer::CapsuleShape>(
                debugRender->GetShape());
        }
        auto colShape =
            static_cast<const KdCollisionShapeCapsule*>(m_collider.get());
        if (shape && colShape) {
            shape->SetRadius(colShape->radius);
            shape->SetHeight(colShape->height + colShape->radius * 2.0f);
            shape->m_localOffset = colShape->m_offset;
        }
        break;
    }
    case KdCollisionShape::Mesh:
    default:
        if (debugRender->GetShape() &&
            debugRender->GetShape()->GetName() != "None") {
            debugRender->CreateShape(KdPrimitiveRenderer::None);
        }
        break;
    }
}
