#pragma once

#include "KdComponent.h"

#include "Math/KdMath.h"

class KdTransformComponent : public KdComponent
{
public:

	//=====================================
	// 
	// データ取得系
	// 
	//=====================================

	// ローカル座標取得
	const KdVector3&		GetLocalPosition() const { return m_localPosition; }
	// ローカル回転取得
	const KdQuaternion&		GetLocalRotation() const { return m_localRotation; }
	// ローカル拡大取得
	const KdVector3&		GetLocalScale() const { return m_localScale; }

	// ワールド座標取得
	KdVector3				GetPosition() const { return GetWorldMatrix().Translation(); }
	KdVector3				GetScale() const { return GetWorldMatrix().Scale(); }
	// ワールド回転取得
	KdQuaternion			GetRotation() const { return KdQuaternion::CreateFromRotationMatrix(GetWorldMatrix()); }

	// ローカル行列取得
	KdMatrix				GetLocalMatrix() const;
	// ワールド行列取得
	const KdMatrix&			GetWorldMatrix() const;

	//=====================================
	// 
	// 方向ベクトル取得
	// 
	//=====================================
	KdVector3 GetForward() const { return GetWorldMatrix().Backward(); }	// Z軸
	KdVector3 GetUp() const { return GetWorldMatrix().Up(); }				// Y軸
	KdVector3 GetRight() const { return GetWorldMatrix().Right(); }			// X軸

	//=====================================
	// 
	// 座標変換
	// 
	//=====================================
	// ローカル座標 → ワールド座標
	KdVector3 TransformPoint(const KdVector3& localPos) const;
	// ローカル方向 → ワールド方向 (回転のみ)
	KdVector3 TransformDirection(const KdVector3& localDir) const;
	// ワールド座標 → ローカル座標
	KdVector3 InverseTransformPoint(const KdVector3& worldPos) const;
	// ワールド方向 → ローカル方向 (回転のみ)
	KdVector3 InverseTransformDirection(const KdVector3& worldDir) const;

	//=====================================
	// 
	// 便利機能
	// 
	//=====================================
	// 指定したターゲット位置を向くように回転
	void LookAt(const KdVector3& targetPos, const KdVector3& up = KdVector3::Up);

	//=====================================
	// 
	// データセット系
	// 
	//=====================================
	// ローカル座標セット
	void SetLocalPosition(const KdVector3& pos)
	{
		m_localPosition = pos;

		SetChanged();	// 変更をマーク
	}
	// ローカル回転セット
	void SetLocalRotation(const KdQuaternion& rotation)
	{
		m_localRotation = rotation;

		SetChanged();	// 変更をマーク
	}
	// ローカル拡大セット
	void SetLocalScale(const KdVector3& scale)
	{
		m_localScale = scale;

		SetChanged();	// 変更をマーク
	}

	// ワールド座標セット
	void SetPosition(const KdVector3& pos);
	void SetScale(const KdVector3& scale);
	// ワールド回転セット
	void SetRotation(const KdQuaternion& rotation);

	// ローカル行列をセット
	void SetLocalMatrix(const KdMatrix& mLocal);
	// ワールド行列をセット
	void SetWorldMatrix(const KdMatrix& mWorld);


	// 自分以下の子全てに、変更フラグをONにする
	void SetChanged();

	// 親を無視するかどうか
	void SetIgnoreParent(bool ignore) { m_ignoreParent = ignore; SetChanged(); }
	bool IsIgnoreParent() const { return m_ignoreParent; }

	//===============================
	// 
	// Serialize / Deserialize
	// 
	//===============================
	// JSONデータから、クラスの内容を設定
	virtual void Deserialize(const nlohmann::json& jsonObj)
	{
		// 継承元の関数も実行
		KdComponent::Deserialize(jsonObj);

		KdJsonUtility::GetArray(jsonObj, "Position", &m_localPosition.x, 3);
		KdJsonUtility::GetArray(jsonObj, "Rotation", &m_localRotation.x, 4);
		KdJsonUtility::GetArray(jsonObj, "Scale", &m_localScale.x, 3);

		KdJsonUtility::GetValue(jsonObj, "IgnoreParent", &m_ignoreParent);
	}

	// このクラスの内容をJSONデータ化する
	virtual void Serialize(nlohmann::json& outJson) const
	{
		// 継承元の関数も実行
		KdComponent::Serialize(outJson);

		outJson["Position"] = KdJsonUtility::CreateArray(&m_localPosition.x, 3);
		outJson["Rotation"] = KdJsonUtility::CreateArray(&m_localRotation.x, 4);
		outJson["Scale"] = KdJsonUtility::CreateArray(&m_localScale.x, 3);

		outJson["IgnoreParent"] = m_ignoreParent;
	}

	//===============================
	// Editor
	//===============================
	virtual void Editor_ImGui() override;
	void SetBillboard(const KdVector3& cameraPos);

private:

	// ローカル座標
	KdVector3			m_localPosition;
	// ローカル回転
	KdQuaternion		m_localRotation;
	// ローカル拡大
	KdVector3			m_localScale = { 1,1,1 };


	// 計算済みのワールド行列(重複計算を出来るだけ避ける用)
	mutable KdMatrix		m_calcedWorldMatrix;
	// 変更時にONになる。ONのやつは行列の再計算が必要になる。
	mutable bool			m_matrixNeedUpdate = true;

	// 親の影響を無視して計算するか？
	bool					m_ignoreParent = false;

};
