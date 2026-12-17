#include "KdCameraComponent.h"

#include "KdFramework.h"

SetClassAssembly(KdCameraComponent, "Component");


inline KdCameraComponent::KdCameraComponent()
{
	m_screenData = std::make_shared<KdScreenData>();
	m_screenData->Initialize();
}

KdMatrix KdCameraComponent::GetCameraMatrix() const
{
	return GetGameObject()->GetTransform()->GetWorldMatrix();
}
KdMatrix KdCameraComponent::GetUIMatrix() const
{
	return GetGameObject()->GetTransform()->GetWorldMatrix();
}

KdMatrix KdCameraComponent::GetProjMatrix() const
{
	float w = float(m_screenData->GetScreenWidth());
	float h = float(m_screenData->GetScreenHeight());

	

	// 通常の透視投影
	float aspect = m_screenData->GetScreenAspect();
	return DirectX::XMMatrixPerspectiveFovLH(
		m_proj_FOV * KdDeg2Rad,
		aspect,
		m_proj_NearAndFar.x,
		m_proj_NearAndFar.y
	);
}

void KdCameraComponent::Update()
{
	KdFramework::GetInstance().m_renderingData.m_cameras.push_back(this);
}

void KdCameraComponent::WriteCameraCBuffer()
{
	// グローバルなデバッグ表示設定を更新
	GRAPHICSDATA.m_isDebugRenderingEnabled = m_debugDisplay;

	// カメラの定数バッファにデータをセット
	GRAPHICSDATA.m_cbPerCamera->EditCB().SetDatas(GetCameraMatrix(), GetProjMatrix());

	GRAPHICSDATA.m_cbPerCamera->WriteWorkData();
}

void KdCameraComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Checkbox(u8"デバッグ表示", &m_debugDisplay);

	if (ImGui::CollapsingHeader(u8"視野設定", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat(u8"視野角", &m_proj_FOV, 1, 1, 179);
		ImGui::DragFloat2(u8"範囲", &m_proj_NearAndFar.x, 0.1f, 0.01f, 5000);
		if (m_proj_NearAndFar.y < m_proj_NearAndFar.x)
		{
			m_proj_NearAndFar.y = m_proj_NearAndFar.x + 0.01f;
		}
	}
}
bool KdCameraComponent::WorldToScreen(const KdVector3& worldPos, KdVector2& outScreen) const
{
	// 1. 行列取得
	KdMatrix view = GetUIViewMatrix();
	KdMatrix proj = GetUIProjMatrix();

	// 2. ワールド → クリップ座標
	DirectX::XMVECTOR pos = DirectX::XMVectorSet(worldPos.x, worldPos.y, worldPos.z, 1.0f);
	pos = DirectX::XMVector3Transform(pos, view);
	pos = DirectX::XMVector3Transform(pos, proj);

	// 3. 同次座標 w で割る（NDC）
	float x = DirectX::XMVectorGetX(pos);
	float y = DirectX::XMVectorGetY(pos);
	float w = DirectX::XMVectorGetW(pos);

	if (w == 0) return false;

	x /= w;
	y /= w;

	// 4. NDC → スクリーン座標
	float screenW = float(m_screenData->GetScreenWidth());
	float screenH = float(m_screenData->GetScreenHeight());

	outScreen.x = (x * 0.5f + 0.5f) * screenW;
	outScreen.y = (-y * 0.5f + 0.5f) * screenH;

	return true;
}

KdMatrix KdCameraComponent::GetUIProjMatrix() const
{
	float w = static_cast<float>(m_screenData->GetScreenWidth());
	float h = static_cast<float>(m_screenData->GetScreenHeight());

	return DirectX::XMMatrixOrthographicOffCenterLH(
		0, w,
		h, 0,
		0.0f, 1.0f
	);
}

KdMatrix KdCameraComponent::GetUIViewMatrix() const
{
	return DirectX::XMMatrixIdentity();
}


DirectX::BoundingFrustum KdCameraComponent::GetFrustum() const
{
	DirectX::BoundingFrustum fr;
	// 射影行列から視錐台を作成
	DirectX::BoundingFrustum::CreateFromMatrix(fr, GetProjMatrix());
	// カメラのワールド行列でワールド座標系へ変換
	fr.Transform(fr, GetCameraMatrix());
	return fr;
}
