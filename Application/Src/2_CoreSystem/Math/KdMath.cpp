#include "KdMath.h"
#include <algorithm>
#include <vector>

namespace KdMath
{
   
    // --------------------------------------
    // 点と三角形の最短距離
    // --------------------------------------
    float PointToTriangleDistance(
        const KdVector3& p,
        const KdVector3& a,
        const KdVector3& b,
        const KdVector3& c)
    {
        // SimpleMath 用の Dot は static 関数
        auto Dot = [](const KdVector3& v1, const KdVector3& v2)
            {
                return v1.Dot(v2);
            };

        KdVector3 ab = b - a;
        KdVector3 ac = c - a;
        KdVector3 ap = p - a;

        float d1 = Dot(ab, ap);
        float d2 = Dot(ac, ap);
        if (d1 <= 0.0f && d2 <= 0.0f) return (p - a).Length();

        KdVector3 bp = p - b;
        float d3 = Dot(ab, bp);
        float d4 = Dot(ac, bp);
        if (d3 >= 0.0f && d4 <= d3) return (p - b).Length();

        float vc = d1 * d4 - d3 * d2;
        if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f)
        {
            float v = d1 / (d1 - d3);
            KdVector3 proj = a + ab * v;
            return (p - proj).Length();
        }

        KdVector3 cp = p - c;
        float d5 = Dot(ab, cp);
        float d6 = Dot(ac, cp);
        if (d6 >= 0.0f && d5 <= d6) return (p - c).Length();

        float vb = d5 * d2 - d1 * d6;
        if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f)
        {
            float w = d2 / (d2 - d6);
            KdVector3 proj = a + ac * w;
            return (p - proj).Length();
        }

        float va = d3 * d6 - d5 * d4;
        if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f)
        {
            float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            KdVector3 proj = b + (c - b) * w;
            return (p - proj).Length();
        }

        float denom = 1.0f / (va + vb + vc);
        float v2 = vb * denom;
        float w2 = vc * denom;
        float u2 = 1.0f - v2 - w2;

        KdVector3 proj = a * u2 + b * v2 + c * w2;
        return (p - proj).Length();
    }

    bool RayTriangle(const KdVector3& rayPos, const KdVector3& rayDir, const KdVector3& v0, const KdVector3& v1, const KdVector3& v2, float& t, float& u, float& v)
    {
        const float EPSILON = 1e-6f;

        KdVector3 edge1 = v1 - v0;
        KdVector3 edge2 = v2 - v0;

        KdVector3 pvec = rayDir.Cross(edge2);
        float det = edge1.Dot(pvec);

        if (fabs(det) < EPSILON) return false; // 平行

        float invDet = 1.0f / det;

        KdVector3 tvec = rayPos - v0;
        u = tvec.Dot(pvec) * invDet;
        if (u < 0.0f || u > 1.0f) return false;

        KdVector3 qvec = tvec.Cross(edge1);
        v = rayDir.Dot(qvec) * invDet;
        if (v < 0.0f || u + v > 1.0f) return false;

        t = edge2.Dot(qvec) * invDet;
        return (t >= 0.0f);
    }

    // 点 P から線分 (A-B) への最近接点を求める
    KdVector3 ClosestPointOnSegmentToPoint(const KdVector3& A, const KdVector3& B, const KdVector3& P)
    {
        KdVector3 AB = B - A;
        float lenSq = AB.LengthSquared();
        if (lenSq == 0.0f) return A;
        float t = std::clamp(AB.Dot(P - A) / lenSq, 0.0f, 1.0f);
        return A + AB * t;
    }

    // 2つの線分間の最近接点を求める (c1:線分1上の点, c2:線分2上の点)
    void ClosestPointsBetweenTwoSegments(const KdVector3& p1, const KdVector3& p2, const KdVector3& p3, const KdVector3& p4, KdVector3& c1, KdVector3& c2)
    {
        using namespace DirectX;
        XMVECTOR P1 = XMLoadFloat3(&p1);
        XMVECTOR P2 = XMLoadFloat3(&p2);
        XMVECTOR P3 = XMLoadFloat3(&p3);
        XMVECTOR P4 = XMLoadFloat3(&p4);

        XMVECTOR d1 = XMVectorSubtract(P2, P1);
        XMVECTOR d2 = XMVectorSubtract(P4, P3);
        XMVECTOR r = XMVectorSubtract(P1, P3);
        float a = XMVectorGetX(XMVector3Dot(d1, d1));
        float e = XMVectorGetX(XMVector3Dot(d2, d2));
        float f = XMVectorGetX(XMVector3Dot(d2, r));

        float s = 0.0f, t = 0.0f;
        float c = XMVectorGetX(XMVector3Dot(d1, r));
        float b = XMVectorGetX(XMVector3Dot(d1, d2));
        float denom = a * e - b * b;

        if (denom != 0.0f) {
            s = std::clamp((b * f - c * e) / denom, 0.0f, 1.0f);
        } else {
            s = 0.0f;
        }

        t = (b * s + f) / e;
        if (t < 0.0f) {
            t = 0.0f;
            if (a != 0.0f) s = std::clamp(-c / a, 0.0f, 1.0f);
        } else if (t > 1.0f) {
            t = 1.0f;
            if (a != 0.0f) s = std::clamp((b - c) / a, 0.0f, 1.0f);
        }

        XMStoreFloat3(&c1, XMVectorAdd(P1, XMVectorScale(d1, s)));
        XMStoreFloat3(&c2, XMVectorAdd(P3, XMVectorScale(d2, t)));
    }

    // 点 P から三角形 (v0-v1-v2) への最近接点を求める
    KdVector3 ClosestPointOnTriangle(const KdVector3& p, const KdVector3& a, const KdVector3& b, const KdVector3& c)
    {
        using namespace DirectX;
        XMVECTOR P = XMLoadFloat3(&p);
        XMVECTOR A = XMLoadFloat3(&a);
        XMVECTOR B = XMLoadFloat3(&b);
        XMVECTOR C = XMLoadFloat3(&c);

        XMVECTOR ab = XMVectorSubtract(B, A);
        XMVECTOR ac = XMVectorSubtract(C, A);
        XMVECTOR ap = XMVectorSubtract(P, A);
        float d1 = XMVectorGetX(XMVector3Dot(ab, ap));
        float d2 = XMVectorGetX(XMVector3Dot(ac, ap));
        if (d1 <= 0.0f && d2 <= 0.0f) return a;

        XMVECTOR bp = XMVectorSubtract(P, B);
        float d3 = XMVectorGetX(XMVector3Dot(ab, bp));
        float d4 = XMVectorGetX(XMVector3Dot(ac, bp));
        if (d3 >= 0.0f && d4 <= d3) return b;

        float vc = d1 * d4 - d3 * d2;
        if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) {
            float v = d1 / (d1 - d3);
            KdVector3 res;
            XMStoreFloat3(&res, XMVectorAdd(A, XMVectorScale(ab, v)));
            return res;
        }

        XMVECTOR cp = XMVectorSubtract(P, C);
        float d5 = XMVectorGetX(XMVector3Dot(ab, cp));
        float d6 = XMVectorGetX(XMVector3Dot(ac, cp));
        if (d6 >= 0.0f && d5 <= d6) return c;

        float vb = d5 * d2 - d1 * d6;
        if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) {
            float w = d2 / (d2 - d6);
            KdVector3 res;
            XMStoreFloat3(&res, XMVectorAdd(A, XMVectorScale(ac, w)));
            return res;
        }

        float va = d3 * d6 - d5 * d4;
        if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
            float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
            KdVector3 res;
            XMStoreFloat3(&res, XMVectorAdd(B, XMVectorScale(XMVectorSubtract(C, B), w)));
            return res;
        }

        float denom = 1.0f / (va + vb + vc);
        float v = vb * denom;
        float w = vc * denom;
        KdVector3 res;
        XMStoreFloat3(&res, XMVectorAdd(XMVectorAdd(A, XMVectorScale(ab, v)), XMVectorScale(ac, w)));
        return res;
    }

    // 線分 (p1-p2) から三角形 (v0-v1-v2) への最近接点を求める
    void ClosestPointOnSegmentToTriangle(const KdVector3& p1, const KdVector3& p2, const KdVector3& v0, const KdVector3& v1, const KdVector3& v2, KdVector3& outClosestOnSegment, KdVector3& outClosestOnTriangle)
    {
        using namespace DirectX;
        float minDistSq = FLT_MAX;

        // 端点
        KdVector3 pts[2] = { p1, p2 };
        for (int i = 0; i < 2; ++i) {
            KdVector3 triP = ClosestPointOnTriangle(pts[i], v0, v1, v2);
            XMVECTOR Diff = XMVectorSubtract(XMLoadFloat3(&pts[i]), XMLoadFloat3(&triP));
            float dSq = XMVectorGetX(XMVector3LengthSq(Diff));
            if (dSq < minDistSq) {
                minDistSq = dSq;
                outClosestOnSegment = pts[i];
                outClosestOnTriangle = triP;
            }
        }

        // 辺同士
        KdVector3 triEdges[3][2] = { {v0, v1}, {v1, v2}, {v2, v0} };
        for (int i = 0; i < 3; ++i) {
            KdVector3 tc1, tc2;
            ClosestPointsBetweenTwoSegments(p1, p2, triEdges[i][0], triEdges[i][1], tc1, tc2);
            XMVECTOR Diff = XMVectorSubtract(XMLoadFloat3(&tc1), XMLoadFloat3(&tc2));
            float dSq = XMVectorGetX(XMVector3LengthSq(Diff));
            if (dSq < minDistSq) {
                minDistSq = dSq;
                outClosestOnSegment = tc1;
                outClosestOnTriangle = tc2;
            }
        }

        // 面との交差
        XMVECTOR P1 = XMLoadFloat3(&p1);
        XMVECTOR P2 = XMLoadFloat3(&p2);
        XMVECTOR DirVec = XMVectorSubtract(P2, P1);
        float len = XMVectorGetX(XMVector3Length(DirVec));
        if (len > 0) {
            XMVECTOR NormDir = XMVectorScale(DirVec, 1.0f / len);
            float dist = 0;
            XMVECTOR V0 = XMLoadFloat3(&v0);
            XMVECTOR V1 = XMLoadFloat3(&v1);
            XMVECTOR V2 = XMLoadFloat3(&v2);
            if (DirectX::TriangleTests::Intersects(P1, NormDir, V0, V1, V2, dist)) {
                if (dist >= 0 && dist <= len) {
                    KdVector3 hitP;
                    XMStoreFloat3(&hitP, XMVectorAdd(P1, XMVectorScale(NormDir, dist)));
                    outClosestOnSegment = hitP;
                    outClosestOnTriangle = hitP;
                }
            }
        }
    }

    // 三角形 (v0-v1-v2) と Box (ワールド行列 boxWorld, オフセット bOffset, 範囲 extents) の交差判定
    bool CheckTriangleVsBox(const KdVector3& v0, const KdVector3& v1, const KdVector3& v2, const KdMatrix& boxWorld, const KdVector3& bOffset, const KdVector3& extents, KdVector3& outPush)
    {
        KdMatrix invBoxWorld = boxWorld.Invert();
        KdVector3 p0 = KdVector3::Transform(v0, invBoxWorld) - bOffset;
        KdVector3 p1 = KdVector3::Transform(v1, invBoxWorld) - bOffset;
        KdVector3 p2 = KdVector3::Transform(v2, invBoxWorld) - bOffset;

        KdVector3 pushLocal;
        if (CheckTriangleVsBox(p0, p1, p2, extents, pushLocal))
        {
            outPush = KdVector3::TransformNormal(pushLocal, boxWorld);
            return true;
        }
        return false;
    }

    // 軽量版（あらかじめボックスローカル空間 [原点がボックス中心] に変換された頂点を使用する）
    bool CheckTriangleVsBox(const KdVector3& p0, const KdVector3& p1, const KdVector3& p2, const KdVector3& extents, KdVector3& outPushLocal)
    {
        using namespace DirectX;
        XMVECTOR P[3] = { XMLoadFloat3(&p0), XMLoadFloat3(&p1), XMLoadFloat3(&p2) };
        XMVECTOR E = XMLoadFloat3(&extents);

        XMVECTOR boxAxes[3] = { g_XMIdentityR0, g_XMIdentityR1, g_XMIdentityR2 };
        XMVECTOR triEdges[3] = {
            XMVectorSubtract(P[1], P[0]),
            XMVectorSubtract(P[2], P[1]),
            XMVectorSubtract(P[0], P[2])
        };

        // 三角形の法線
        XMVECTOR triNormal = XMVector3Normalize(XMVector3Cross(triEdges[0], triEdges[1]));

        // 分離軸の候補（最大13本）
        XMVECTOR axes[13];
        axes[0] = boxAxes[0];
        axes[1] = boxAxes[1];
        axes[2] = boxAxes[2];
        axes[3] = triNormal;
        int axisCount = 4;

        // ボックスの各軸と三角形の各辺の外積軸
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                XMVECTOR axis = XMVector3Cross(boxAxes[i], triEdges[j]);
                XMVECTOR lenSq = XMVector3LengthSq(axis);
                if (XMVectorGetX(lenSq) > 0.0001f) {
                    axes[axisCount++] = XMVector3Normalize(axis);
                }
            }
        }

        float minOverlap = FLT_MAX;
        XMVECTOR bestAxis = XMVectorZero();

        for (int i = 0; i < axisCount; i++) {
            XMVECTOR axis = axes[i];

            // ボックスの投影半径
            XMVECTOR absAxis = XMVectorAbs(axis);
            XMVECTOR boxProjV = XMVector3Dot(absAxis, E);
            float boxProj = XMVectorGetX(boxProjV);

            // 三角形の投影範囲
            float t0 = XMVectorGetX(XMVector3Dot(axis, P[0]));
            float t1 = XMVectorGetX(XMVector3Dot(axis, P[1]));
            float t2 = XMVectorGetX(XMVector3Dot(axis, P[2]));
            float triMin = std::min({ t0, t1, t2 });
            float triMax = std::max({ t0, t1, t2 });

            // 重なり量の計算
            float overlap1 = triMax - (-boxProj); 
            float overlap2 = boxProj - triMin;    

            if (overlap1 <= 0 || overlap2 <= 0) return false;

            float overlap = (overlap1 < overlap2) ? overlap1 : overlap2;

            if (overlap < minOverlap) {
                minOverlap = overlap;
                bestAxis = (overlap1 < overlap2) ? axis : XMVectorNegate(axis);
            }
        }

        XMStoreFloat3(&outPushLocal, XMVectorScale(bestAxis, minOverlap));
        return true;
    }

    // 球 (中心 cSphereWorld, 半径 radius) と Box (ワールド行列 world, オフセット bOffset, 範囲 bExtents) の交差判定
    bool CheckSphereVsBox(const KdVector3& cSphereWorld, float radius, const KdVector3& bOffset, const KdVector3& extents, const KdMatrix& boxWorld, KdVector3& outPush)
    {
        KdMatrix invBoxWorld = boxWorld.Invert();
        KdVector3 cSphereLocal = KdVector3::Transform(cSphereWorld, invBoxWorld) - bOffset;

        KdVector3 bMin = -extents;
        KdVector3 bMax = extents;
        KdVector3 closestPointLocal = {
            std::clamp(cSphereLocal.x, bMin.x, bMax.x),
            std::clamp(cSphereLocal.y, bMin.y, bMax.y),
            std::clamp(cSphereLocal.z, bMin.z, bMax.z)
        };

        KdVector3 diffLocal = cSphereLocal - closestPointLocal;
        float distSq = diffLocal.LengthSquared();

        if (distSq <= (radius * radius)) {
            float dist = sqrt(distSq);
            KdVector3 pushVectorLocal = { 0, 0, 0 };

            if (dist > 0.0f) {
                pushVectorLocal = (diffLocal / dist) * (radius - dist);
            }
            else {
                float outX = (cSphereLocal.x > 0) ? (bMax.x - cSphereLocal.x) : (bMin.x - cSphereLocal.x);
                float outY = (cSphereLocal.y > 0) ? (bMax.y - cSphereLocal.y) : (bMin.y - cSphereLocal.y);
                float outZ = (cSphereLocal.z > 0) ? (bMax.z - cSphereLocal.z) : (bMin.z - cSphereLocal.z);

                if (std::abs(outX) < std::abs(outY) && std::abs(outX) < std::abs(outZ)) pushVectorLocal.x = outX;
                else if (std::abs(outY) < std::abs(outZ)) pushVectorLocal.y = outY;
                else pushVectorLocal.z = outZ;
            }
            outPush = KdVector3::TransformNormal(pushVectorLocal, boxWorld);
            return true;
        }
        return false;
    }
    KdVector3 TriangleNormal(const KdVector3& a, const KdVector3& b, const KdVector3& c)
    {
        KdVector3 ab = b - a;
        KdVector3 ac = c - a;

        KdVector3 n = ab.Cross(ac);  // ← KdVector3 の Cross を使う

        float lenSq = n.LengthSquared();
        if (lenSq < 1e-8f)
        {
            // 面積ゼロの三角形など
            return KdVector3(0, 1, 0);
        }

        n.Normalize();
        return n;
    }
    // --------------------------------------
   // 角度(度数)を -180〜180 に正規化
   // --------------------------------------
    float NormalizeAngleDeg(float angleDeg)
    {
        while (angleDeg > 180.0f)  angleDeg -= 360.0f;
        while (angleDeg < -180.0f) angleDeg += 360.0f;
        return angleDeg;
    }

    // --------------------------------------
    // 角度を最大変化量以内で目標へ近づける
    // --------------------------------------
    float MoveTowardsAngleDeg(float currentDeg, float targetDeg, float maxDeltaDeg)
    {
        float diff = NormalizeAngleDeg(targetDeg - currentDeg);
        diff = std::clamp(diff, -maxDeltaDeg, maxDeltaDeg);
        return currentDeg + diff;
    }

    // --------------------------------------
    // ヨー・ピッチを個別にクランプしながら3D方向を目標へ近づける
    // --------------------------------------
    KdVector3 RotateDirTowards3D(const KdVector3& currentDir, const KdVector3& targetDir, float maxDeltaDeg, float* outYawDeg, float* outPitchDeg)
    {
        KdVector3 nowDir = currentDir;
        KdVector3 tgtDir = targetDir;
        nowDir.Normalize();
        tgtDir.Normalize();

        // ヨー(水平方向、Y軸まわり)
        float nowYaw = DirectX::XMConvertToDegrees(atan2f(nowDir.x, nowDir.z));
        float targetYaw = DirectX::XMConvertToDegrees(atan2f(tgtDir.x, tgtDir.z));
        float newYaw = MoveTowardsAngleDeg(nowYaw, targetYaw, maxDeltaDeg);

        // ピッチ(上下方向) ※-1〜1にクランプしてasinの定義域を保証
        float nowPitch = DirectX::XMConvertToDegrees(asinf(std::clamp(nowDir.y, -1.0f, 1.0f)));
        float targetPitch = DirectX::XMConvertToDegrees(asinf(std::clamp(tgtDir.y, -1.0f, 1.0f)));
        float newPitch = MoveTowardsAngleDeg(nowPitch, targetPitch, maxDeltaDeg);

        if (outYawDeg)   *outYawDeg = newYaw;
        if (outPitchDeg) *outPitchDeg = newPitch;

        float yawRad = DirectX::XMConvertToRadians(newYaw);
        float pitchRad = DirectX::XMConvertToRadians(newPitch);

        KdVector3 result;
        result.x = sinf(yawRad) * cosf(pitchRad);
        result.y = sinf(pitchRad);
        result.z = cosf(yawRad) * cosf(pitchRad);
        result.Normalize();
        return result;
    }
    Math::Quaternion CalcFlightRotation(
        const Math::Vector3& currentForwardIn,
        const Math::Vector3& desiredDirIn,
        float maxAnglePerFrame,
        float bankAmount,
        float maxRollDeg,
        float* outYawDeg,
        float* outPitchDeg)
    {
        Math::Vector3 currentForward = currentForwardIn;
        Math::Vector3 desiredDir = desiredDirIn;
        currentForward.Normalize();
        desiredDir.Normalize();

        // ★ ヨー・ピッチを最大角度でクランプしながら目標方向へ近づける
        float newYaw = 0.0f, newPitch = 0.0f;
        RotateDirTowards3D(currentForward, desiredDir, maxAnglePerFrame, &newYaw, &newPitch);

        // ★ バンク角(ロール)の計算
        Math::Vector3 cross = currentForward.Cross(desiredDir);
        float rollAngleDeg = DirectX::XMConvertToDegrees(-cross.y * bankAmount);
        rollAngleDeg = std::clamp(rollAngleDeg, -maxRollDeg, maxRollDeg);

        // ★ ヨー・ピッチ・ロールからクォータニオンを合成
        Math::Quaternion yawQuat = Math::Quaternion::CreateFromAxisAngle(Math::Vector3(0, 1, 0), DirectX::XMConvertToRadians(newYaw));
        Math::Quaternion pitchQuat = Math::Quaternion::CreateFromAxisAngle(Math::Vector3(1, 0, 0), DirectX::XMConvertToRadians(-newPitch));
        Math::Quaternion rollQuat = Math::Quaternion::CreateFromAxisAngle(Math::Vector3(0, 0, 1), DirectX::XMConvertToRadians(rollAngleDeg));

        Math::Quaternion result = yawQuat * pitchQuat * rollQuat;
        result.Normalize();

        if (outYawDeg)   *outYawDeg = newYaw;
        if (outPitchDeg) *outPitchDeg = newPitch;

        return result;
    }
    Math::Quaternion LookRotationFromDir(const Math::Vector3& dir, const Math::Vector3& up)
    {
        if (dir.LengthSquared() < 1e-6f) { return Math::Quaternion::Identity; }

        Math::Vector3 forward = dir;
        forward.Normalize();

        Math::Vector3 right = up.Cross(forward);
        if (right.LengthSquared() < 1e-6f)
        {
            // ★ dirがupとほぼ平行(真上/真下向き)の場合のフォールバック
            right = Math::Vector3(1, 0, 0).Cross(forward);
        }
        right.Normalize();

        Math::Vector3 newUp = forward.Cross(right);

        Math::Matrix rotMat;
        rotMat._11 = right.x;   rotMat._12 = right.y;   rotMat._13 = right.z;
        rotMat._21 = newUp.x;   rotMat._22 = newUp.y;   rotMat._23 = newUp.z;
        rotMat._31 = forward.x; rotMat._32 = forward.y; rotMat._33 = forward.z;

        return Math::Quaternion::CreateFromRotationMatrix(rotMat);
    }
}
