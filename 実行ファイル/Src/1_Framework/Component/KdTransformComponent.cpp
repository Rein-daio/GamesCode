#include "KdTransformComponent.h"

#include "KdGameObject.h"

#include "KdFramework.h"

#include "CoreSystem.h"

#include "Editor/KdEditorData.h"

SetClassAssembly(KdTransformComponent, "Component");

// ローカル行列取得
KdMatrix KdTransformComponent::GetLocalMatrix() const
{
	// 座標、回転、拡大から行列を作成
	return	DirectX::XMMatrixScalingFromVector(m_localScale) *
			DirectX::XMMatrixRotationQuaternion(m_localRotation) *
			DirectX::XMMatrixTranslationFromVector(m_localPosition);
}

// ワールド行列取得
const KdMatrix& KdTransformComponent::GetWorldMatrix() const
{
	// 行列更新必要フラグがONなら、計算を行う
	if (m_matrixNeedUpdate)
	{
		// 親と合成(親を無視しない場合)
		if (m_ignoreParent == false)
		{
			auto parent = GetGameObject()->GetParent();
			if (parent != nullptr)
			{
				m_calcedWorldMatrix = GetLocalMatrix() * parent->GetTransform()->GetWorldMatrix();
			}
			else
			{
				m_calcedWorldMatrix = GetLocalMatrix();
			}
		}
		else
		{
			m_calcedWorldMatrix = GetLocalMatrix();
		}

		m_matrixNeedUpdate = false;
	}

	// 計算済みの行列を返す
	return m_calcedWorldMatrix;
}

// ワールド座標セット
void KdTransformComponent::SetPosition(const KdVector3& pos)
{
	KdMatrix m = KdMatrix::CreateTranslation(pos);

	// ローカルに変換
	if (m_ignoreParent == false)
	{
		auto parent = GetGameObject()->GetParent();
		if (parent != nullptr)
		{
			m *= parent->GetTransform()->GetWorldMatrix().Invert();
		}
	}

	SetLocalPosition(m.Translation());
}

void KdTransformComponent::SetScale(const KdVector3& scale)
{
	KdMatrix m = KdMatrix::CreateScale(scale);

	// ローカルに変換
	if (m_ignoreParent == false)
	{
		auto parent = GetGameObject()->GetParent();
		if (parent != nullptr)
		{
			m *= parent->GetTransform()->GetWorldMatrix().Invert();
		}
	}

	SetLocalScale(m.Scale());
}

// ワールド回転セット
void KdTransformComponent::SetRotation(const KdQuaternion& rotation)
{
	KdMatrix m = KdMatrix::CreateFromQuaternion(rotation);

	// ローカルに変換
	if (m_ignoreParent == false)
	{
		auto parent = GetGameObject()->GetParent();
		if (parent != nullptr)
		{
			m *= parent->GetTransform()->GetWorldMatrix().Invert();
		}
	}

	SetLocalRotation(KdQuaternion::CreateFromRotationMatrix(m));
}

// ローカル行列をセット
void KdTransformComponent::SetLocalMatrix(const KdMatrix& mLocal)
{
	// 拡大、回転、座標に分割
	DirectX::XMVECTOR s, r, t;
	DirectX::XMMatrixDecompose(&s, &r, &t, mLocal);

	m_localScale = s;
	m_localRotation = r;
	m_localPosition = t;

	// 変更をマーク
	SetChanged();

}

// ワールド行列をセット
void KdTransformComponent::SetWorldMatrix(const KdMatrix& mWorld)
{
	m_calcedWorldMatrix = mWorld;

	// ローカルに変換
	if (m_ignoreParent == false)
	{
		auto parent = GetGameObject()->GetParent();
		if (parent != nullptr)
		{
			KdMatrix mLocal = m_calcedWorldMatrix * parent->GetTransform()->GetWorldMatrix().Invert();
			SetLocalMatrix(mLocal);
		}
		else
		{
			SetLocalMatrix(m_calcedWorldMatrix);
		}
	}
	else
	{
		SetLocalMatrix(m_calcedWorldMatrix);
	}
}

//=====================================
// 
// 座標変換
// 
//=====================================
// ローカル座標 → ワールド座標
KdVector3 KdTransformComponent::TransformPoint(const KdVector3& localPos) const
{
	return KdVector3::Transform(localPos, GetWorldMatrix());
}

// ローカル方向 → ワールド方向 (回転のみ)
KdVector3 KdTransformComponent::TransformDirection(const KdVector3& localDir) const
{
	return KdVector3::TransformNormal(localDir, GetWorldMatrix());
}

// ワールド座標 → ローカル座標
KdVector3 KdTransformComponent::InverseTransformPoint(const KdVector3& worldPos) const
{
	return KdVector3::Transform(worldPos, GetWorldMatrix().Invert());
}

// ワールド方向 → ローカル方向 (回転のみ)
KdVector3 KdTransformComponent::InverseTransformDirection(const KdVector3& worldDir) const
{
	return KdVector3::TransformNormal(worldDir, GetWorldMatrix().Invert());
}

//=====================================
// 
// 便利機能
// 
//=====================================
// 指定したターゲット位置を向くように回転
void KdTransformComponent::LookAt(const KdVector3& targetPos, const KdVector3& up)
{
	KdMatrix mLookAt = KdMatrix::CreateLookAt(GetPosition(), targetPos, up);
	
	// View行列の逆行列がWorld行列になる
	SetWorldMatrix(mLookAt.Invert());
}

void KdTransformComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	KdMatrix mWorld = GetWorldMatrix();

	//-------------------------------
	// 数値入力
	//-------------------------------
	KdVector3 pos;
	KdVector3 angles;
	KdVector3 scale;
	KdMatrix mLocal = GetLocalMatrix();
	
	ImGuizmo::DecomposeMatrixToComponents(&mLocal._11, &pos.x, &angles.x, &scale.x);

	// 座標
	if (ImGui::DragFloat3(u8"座標", &pos.x, 0.01f))
	{
		SetLocalPosition(pos);
	}

	// 回転(オイラー角)
	if (ImGui::DragFloat3(u8"回転", &angles.x, 1))
	{
		// 回転角度からクォータニオンへ
		KdMatrix m;
		ImGuizmo::RecomposeMatrixFromComponents(&KdVector3::Zero.x, &angles.x, &KdVector3::One.x, &m._11);
		SetLocalRotation(KdQuaternion::CreateFromRotationMatrix(m));
	}

	// 拡大
	if (ImGui::DragFloat3(u8"拡大", &scale.x, 0.01f))
	{
		SetLocalScale(scale);
	}

	//-------------------------------
	// マニピュレータ
	//-------------------------------
	if (KdEditorData::GetInstance().m_editorMode && KdEditorData::GetInstance().m_editorCamera && KdEditorData::GetInstance().m_editorCamera->GetDebugDisplay())
	{
		KdMatrix mView = KdEditorData::GetInstance().m_editorCamera->GetCameraMatrix().Invert();
		KdMatrix mProj = KdEditorData::GetInstance().m_editorCamera->GetProjMatrix();

		ImGuiViewport* main_viewport = ImGui::GetMainViewport();
		ImGuizmo::SetDrawlist(ImGui::GetBackgroundDrawList(main_viewport));
		ImGuizmo::SetRect(main_viewport->Pos.x, main_viewport->Pos.y, main_viewport->Size.x, main_viewport->Size.y);
		ImGuizmo::Manipulate(&mView._11, &mProj._11, KdEditorData::GetInstance().GizmoOperation, KdEditorData::GetInstance().GizmoMode, &mWorld._11);

		if (ImGuizmo::IsUsing())
		{
			SetWorldMatrix(mWorld);
		}
	}
}

void KdTransformComponent::SetBillboard(const KdVector3& cameraPos)
{
	// 自分のワールド位置
	KdVector3 pos = GetWorldMatrix().Translation();

	// カメラ方向（水平のみ）
	KdVector3 dir = cameraPos - pos;
	dir.y = 0.0f;

	if (dir.LengthSquared() < 0.0001f) return;
	dir.Normalize();

	// Y軸回転
	float yaw = std::atan2(dir.x, dir.z);

	KdQuaternion q = {0,yaw,0,1};
		

	SetRotation(q);
}

void KdTransformComponent::SetChanged()
{
	m_matrixNeedUpdate = true;

	// 子もセット
	for (auto&& gameObj : GetGameObject()->GetChildren())
	{
		// すでに変更フラグがONの子は、スキップする(こいつ以下もONになっているため)
		if (gameObj->GetTransform()->m_matrixNeedUpdate)continue;

		gameObj->GetTransform()->SetChanged();
	}
}
