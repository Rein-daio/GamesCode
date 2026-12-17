#pragma once

#include <d3d11.h>

#include <DirectXCollision.h>
#include <DirectXMath.h>


#include <SimpleMath.h>

#include "2_CoreSystem/nlohmann/KdJsonUtility.h"

namespace Math = DirectX::SimpleMath;

// 円周率
static const float KdPI = 3.14159265358979323846f;
// ラジアン -> 度 変換用
static const float KdRad2Deg = (180.f / KdPI);
// 度 -> ラジアン 変換用
static const float KdDeg2Rad = (KdPI / 180.f);

//===============================================================
// 2Dベクトル(SimpleMathをそのまま使用)
//===============================================================
using KdVector2 = DirectX::SimpleMath::Vector2;

//===============================================================
// 3Dベクトル(SimpleMathをそのまま使用)
//===============================================================
using KdVector3 = DirectX::SimpleMath::Vector3;

//===============================================================
// 4Dベクトル(SimpleMathをそのまま使用)
//===============================================================
using KdVector4 = DirectX::SimpleMath::Vector4;

//===============================================================
// クォータニオン(SimpleMathをそのまま使用)
//===============================================================
using KdQuaternion = DirectX::SimpleMath::Quaternion;

//===============================================================
// 4x4行列(SimpleMathを継承して拡張)
//===============================================================
struct KdMatrix : public DirectX::SimpleMath::Matrix
{
	KdMatrix() = default;
	KdMatrix(const DirectX::SimpleMath::Matrix& m) : DirectX::SimpleMath::Matrix(m) {}
	KdMatrix(const DirectX::XMMATRIX& m) : DirectX::SimpleMath::Matrix(m) {}

	// 代入演算子（曖昧さ回避のため明示的）
	KdMatrix& operator=(const DirectX::SimpleMath::Matrix& m) {
		DirectX::SimpleMath::Matrix::operator=(m);
		return *this;
	}
	KdMatrix& operator=(const DirectX::XMMATRIX& m) {
		DirectX::SimpleMath::Matrix::operator=(m);
		return *this;
	}

	// 自身の回転クォータニオンを取得
    inline KdQuaternion GetRotation() const
    {
        KdVector3 s;
        KdQuaternion r;
        KdVector3 t;

        DirectX::SimpleMath::Matrix m = *this;
        m.Decompose(s, r, t);

        r.Normalize();   // ★ これが重要
        return r;
    }

	//inline KdQuaternion GetRotationQuaternion() const { return GetRotation(); }
    // 修正案: 関数名の重複を避けるため、DirectX::XMVECTOR版の関数名を変更
    inline DirectX::XMFLOAT4 GetRotationQuaternion() const
    {
        using namespace DirectX;

        // SimpleMath::Matrix → XMMATRIX に変換
        XMMATRIX xm = XMLoadFloat4x4(reinterpret_cast<const XMFLOAT4X4*>(this));

        // スケール・回転・平行移動を分解
        XMVECTOR scale;
        XMVECTOR rot;
        XMVECTOR trans;

        XMMatrixDecompose(&scale, &rot, &trans, xm);

        // ★ DirectXMath の Quaternion を正規化
        rot = XMQuaternionNormalize(rot);

        // ★ XMFLOAT4 に書き戻して返す（BoundingOrientedBox が要求する形式）
        XMFLOAT4 q;
        XMStoreFloat4(&q, rot);
        return q;
    }

	// 自身の拡大成分を取得
	inline KdVector3 Scale() const
	{
		KdVector3 s;
		KdQuaternion r;
		KdVector3 t;
		DirectX::SimpleMath::Matrix m = *this;
		m.Decompose(s, r, t);
		return s;
	}
    // --------------------------------------
    // 正規直交化（回転行列の歪みを修正）
    // --------------------------------------
    void Orthonormalize() noexcept
    {
        using namespace DirectX;

        // 行列の3軸を取得
        XMVECTOR right = XMVector3Normalize(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(&_11)));
        XMVECTOR up = XMVector3Normalize(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(&_21)));
        XMVECTOR forward = XMVector3Normalize(XMLoadFloat3(reinterpret_cast<const XMFLOAT3*>(&_31)));

        // Gram-Schmidt 正規直交化
        right = XMVector3Normalize(right);

        up = XMVector3Normalize(
            XMVectorSubtract(up, XMVectorScale(right, XMVectorGetX(XMVector3Dot(up, right))))
        );

        forward = XMVector3Normalize(
            XMVectorSubtract(forward,
                XMVectorAdd(
                    XMVectorScale(right, XMVectorGetX(XMVector3Dot(forward, right))),
                    XMVectorScale(up, XMVectorGetX(XMVector3Dot(forward, up)))
                )
            )
        );

        // 行列に書き戻す
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&_11), right);
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&_21), up);
        XMStoreFloat3(reinterpret_cast<XMFLOAT3*>(&_31), forward);
    }
    void FixRotationOnly()
    {
        using namespace DirectX;

        // 行列を読み込み
        XMMATRIX M = XMLoadFloat4x4(this);

        // スケール・回転・平行移動を分解
        XMVECTOR scale, rot, trans;
        XMMatrixDecompose(&scale, &rot, &trans, M);

        // 回転だけ正規化
        rot = XMQuaternionNormalize(rot);

        // 正しい行列を再構築
        XMMATRIX fixed = XMMatrixAffineTransformation(scale, XMVectorZero(), rot, trans);

        XMStoreFloat4x4(this, fixed);
    }

};

//===============================================================
// 色(SimpleMathをそのまま使用)
//===============================================================
using KdColor = DirectX::SimpleMath::Color;

//===============================================================
//
// トランスフォーム
//
// ・座標、回転、拡大データを持ち、行列への相互変換ができるもの。
//
//===============================================================
class KdTransform {
public:
  //=====================================
  //
  // データ取得系
  //
  //=====================================
  // (取得)ローカル座標
  const KdVector3 &GetLocalPosition() const { return m_localPosition; }
  // (取得)ローカル回転
  const KdQuaternion &GetLocalRotation() const { return m_localRotation; }
  // (取得)ローカル拡大
  const KdVector3 &GetLocalScale() const { return m_localScale; }

  // (取得)ワールド座標
  KdVector3 GetPosition() const { return GetWorldMatrix().Translation(); }
  // (取得)ワールド回転
  KdQuaternion GetRotation() const {
    return KdQuaternion::CreateFromRotationMatrix(GetWorldMatrix());
  }

  // (取得)ローカル行列
  KdMatrix GetLocalMatrix() const {
    // 座標、回転、拡大から行列を作成
    return DirectX::XMMatrixScalingFromVector(m_localScale) *
           DirectX::XMMatrixRotationQuaternion(m_localRotation) *
           DirectX::XMMatrixTranslationFromVector(m_localPosition);
  }

  // (取得)ワールド行列(階層構造有りの行列)
  const KdMatrix &GetWorldMatrix() const {
    // 行列更新必要フラグがONの時のみ、計算を行う
    if (m_matrixNeedUpdate) {
      // 親の行列と合成
      if (m_parent != nullptr) {
        // 自分のローカル行列 * 親のワールド行列
        m_calcedWorldMatrix = GetLocalMatrix() * m_parent->GetWorldMatrix();
      }
      // 親無し
      else {
        m_calcedWorldMatrix = GetLocalMatrix();
      }

      // 行列更新必要フラグをOFF
      m_matrixNeedUpdate = false;
    }

    // 計算済みの行列を返す
    return m_calcedWorldMatrix;
  }

  //=====================================
  //
  // データセット系
  //
  //=====================================
  // (代入)ローカル座標
  void SetLocalPosition(const KdVector3 &pos) {
    m_localPosition = pos;

    // ワールド行列を更新する必要があるので、フラグをONにする
    SetChanged();
  }
  // (代入)ローカル回転
  void SetLocalRotation(const KdQuaternion &rotation) {
    m_localRotation = rotation;

    // ワールド行列を更新する必要があるので、フラグをONにする
    SetChanged();
  }
  // (代入)ローカル拡大
  void SetLocalScale(const KdVector3 &scale) {
    m_localScale = scale;

    // ワールド行列を更新する必要があるので、フラグをONにする
    SetChanged();
  }

  // (代入)ワールド座標
  void SetPosition(const KdVector3 &pos) {
    // ローカルに変換
    KdMatrix m = KdMatrix::CreateTranslation(pos);
    if (m_parent != nullptr) {
      m *= m_parent->GetWorldMatrix().Invert();
    }

    SetLocalPosition(m.Translation());
  }
  // (代入)ワールド回転
  void SetRotation(const KdQuaternion &rotation) {
    // ローカルに変換
    KdMatrix m = m.CreateFromQuaternion(rotation);
    if (m_parent != nullptr) {
      m *= m_parent->GetWorldMatrix().Invert();
    }

    SetLocalRotation(KdQuaternion::CreateFromRotationMatrix(m));
  }

  // (代入)ローカル行列
  void SetLocalMatrix(const KdMatrix &mLocal) {
    // 拡大、回転、座標に分割
    DirectX::XMVECTOR s, r, t;
    DirectX::XMMatrixDecompose(&s, &r, &t, mLocal);

    m_localScale = s;
    m_localRotation = r;
    m_localPosition = t;

    // ワールド行列を更新する必要があるので、フラグをONにする
    SetChanged();
  }

  // (代入)ワールド行列
  void SetWorldMatrix(const KdMatrix &mWorld) {
    m_calcedWorldMatrix = mWorld;

    if (m_parent != nullptr) {
      // ローカル行列に変換
      KdMatrix mLocal =
          m_calcedWorldMatrix * m_parent->GetWorldMatrix().Invert();

      // ローカル行列セット
      SetLocalMatrix(mLocal);
    } else {
      // ローカル行列セット
      SetLocalMatrix(m_calcedWorldMatrix);
    }
  }

  //=====================================
  //
  // シリアライズ/デシリアライズ
  //
  //=====================================

  // JSON化
  nlohmann::json ToJson() const {
    nlohmann::json js = nlohmann::json::object();
    js["Position"] = KdJsonUtility::CreateArray(&m_localPosition.x, 3);
    js["Rotation"] = KdJsonUtility::CreateArray(&m_localRotation.x, 4);
    js["Scale"] = KdJsonUtility::CreateArray(&m_localScale.x, 3);
    return js;
  }
  // JSONからデータセット
  void FromJson(const nlohmann::json &jsonObj) {
    KdJsonUtility::GetArray(jsonObj, "Position", &m_localPosition.x, 3);
    KdJsonUtility::GetArray(jsonObj, "Rotation", &m_localRotation.x, 4);
    KdJsonUtility::GetArray(jsonObj, "Scale", &m_localScale.x, 3);
  }

private:
  // 自分以下の子全てに、ワールド行列更新フラグをONにする
  void SetChanged() {
    // ワールド行列の変更が必要フラグをONにする
    m_matrixNeedUpdate = true;

    // 子もセットする(再帰)
    for (auto &&child : m_children) {
      // すでに変更フラグがONの子は、スキップする(こいつ以下もONになっているため)
      if (child->m_matrixNeedUpdate)
        continue;

      child->SetChanged();
    }
  }

private:
  // ローカル座標
  KdVector3 m_localPosition;
  // ローカル回転
  KdQuaternion m_localRotation;
  // ローカル拡大
  KdVector3 m_localScale = {1, 1, 1};

  //---------------
  // 階層構造時
  //---------------
  // 計算済みワールド行列
  mutable KdMatrix m_calcedWorldMatrix;

  // ワールド行列変更必要フラグ
  // これがONの時は、ワールド行列を再計算する必要がある
  mutable bool m_matrixNeedUpdate = true;

public:
  // 階層構造にする場合、親への参照
  KdTransform *m_parent = nullptr;
  // 階層構造にする場合、子への参照配列
  std::vector<KdTransform *> m_children;
};

//===============================================================
//
// 幾何計算・当たり判定ヘルパー
//
//===============================================================
namespace KdMath
{
    float PointToTriangleDistance(
        const KdVector3& p,
        const KdVector3& a,
        const KdVector3& b,
        const KdVector3& c);
    // レイと三角形の交差判定（Möller–Trumbore）
        // 戻り値：true = ヒット
        // t = レイ原点からの距離
        // u,v = バリセントリック座標
    bool RayTriangle(
        const KdVector3& rayPos,
        const KdVector3& rayDir,
        const KdVector3& v0,
        const KdVector3& v1,
        const KdVector3& v2,
        float& t, float& u, float& v);
   
    // 点 P から線分 (A-B) への最近接点を求める
    KdVector3 ClosestPointOnSegmentToPoint(const KdVector3& A, const KdVector3& B, const KdVector3& P);

    // 2つの線分間の最近接点を求める (c1:線分1上の点, c2:線分2上の点)
    void ClosestPointsBetweenTwoSegments(const KdVector3& p1, const KdVector3& p2, const KdVector3& p3, const KdVector3& p4, KdVector3& c1, KdVector3& c2);

    // 点 P から三角形 (v0-v1-v2) への最近接点を求める
    KdVector3 ClosestPointOnTriangle(const KdVector3& p, const KdVector3& v0, const KdVector3& v1, const KdVector3& v2);

    // 線分 (p1-p2) から三角形 (v0-v1-v2) への最近接点を求める
    void ClosestPointOnSegmentToTriangle(const KdVector3& p1, const KdVector3& p2, const KdVector3& v0, const KdVector3& v1, const KdVector3& v2, KdVector3& outClosestOnSegment, KdVector3& outClosestOnTriangle);

    // 三角形 (v0-v1-v2) と Box (ワールド行列 world, オフセット bOffset, 範囲 bExtents) の交差判定
    bool CheckTriangleVsBox(const KdVector3& v0, const KdVector3& v1, const KdVector3& v2, const KdMatrix& boxWorld, const KdVector3& bOffset, const KdVector3& bExtents, KdVector3& outPush);
    // 軽量版（あらかじめボックスローカル空間 [原点がボックス中心] に変換された頂点を使用する）
    bool CheckTriangleVsBox(const KdVector3& p0, const KdVector3& p1, const KdVector3& p2, const KdVector3& bExtents, KdVector3& outPushLocal);

    // 球 (中心 cSphereWorld, 半径 radius) と Box (ワールド行列 world, オフセット bOffset, 範囲 bExtents) の交差判定
    bool CheckSphereVsBox(const KdVector3& cSphereWorld, float radius, const KdVector3& bOffset, const KdVector3& bExtents, const KdMatrix& boxWorld, KdVector3& outPush);
    // 三角形の法線（正規化済み）を返す
    KdVector3 TriangleNormal(
        const KdVector3& a,
        const KdVector3& b,
        const KdVector3& c);
    // ============================================================
    // ★ 角度・回転関連ユーティリティ
    // ============================================================

    // 角度(度数)を -180〜180 の範囲に正規化する
    float NormalizeAngleDeg(float angleDeg);

    // 角度(度数)を現在値から目標値へ、最大変化量(maxDeltaDeg)以内で近づける
    // 例: MoveTowardsAngleDeg(10.0f, 170.0f, 5.0f) → 15.0f を返す
    float MoveTowardsAngleDeg(float currentDeg, float targetDeg, float maxDeltaDeg);

    // ヨー・ピッチを個別に最大角度でクランプしながら、現在の向きベクトルを
    // 目標方向へ近づけたベクトルを返す(3D空間での回転、飛行機等向け)
    // outYawDeg / outPitchDeg には計算後の角度(度数)が格納される
    KdVector3 RotateDirTowards3D(const KdVector3& currentDir, const KdVector3& targetDir, float maxDeltaDeg, float* outYawDeg = nullptr, float* outPitchDeg = nullptr);
    // ============================================================
    // ★ 飛行体向け：現在の向きから目標方向へ、最大角度でクランプしながら
    //    ヨー・ピッチ・バンク(ロール)を合成した回転を計算する
    // ============================================================
    // currentForward : 現在の前方向ベクトル(正規化不要)
    // desiredDir     : 目標の前方向ベクトル(正規化不要)
    // maxAnglePerFrame : ヨー・ピッチの1回あたり最大変化角度(度)
    // bankAmount     : 旋回量に応じたバンク(ロール)の強さ係数
    // maxRollDeg     : バンク角の最大値(度)
    // outYawDeg / outPitchDeg : 計算後のヨー・ピッチ角度(度)を受け取りたい場合に使用(nullptr可)
    Math::Quaternion CalcFlightRotation(
        const Math::Vector3& currentForward,
        const Math::Vector3& desiredDir,
        float maxAnglePerFrame,
        float bankAmount,
        float maxRollDeg = 45.0f,
        float* outYawDeg = nullptr,
        float* outPitchDeg = nullptr);
    // ============================================================
  // ★ 方向ベクトルから回転(Quaternion)を求める(LookRotation)
  // ============================================================
  // dir : 向かせたい前方向ベクトル
  // up  : 基準の上方向ベクトル(デフォルトはワールドY軸)
    Math::Quaternion LookRotationFromDir(const Math::Vector3& dir, const Math::Vector3& up = Math::Vector3(0, 1, 0));
}
