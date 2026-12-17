#include "KdFramework.h"
#include "PlayerCamera.h"
#include "CameraZoon.h"
#include "../Character/Player.h"

SetClassAssembly(PlayerCamera, "Component/Script/Camera");

namespace
{
	constexpr float kMouseSensitivity = 0.01f;  // マウス移動量に対する水平回転感度
	constexpr float kFullRotationDeg  = 360.0f; // 1周の角度（度）。回転角のラップ範囲に使用
	constexpr float kScaleAxisCount   = 3.0f;   // スケール平均を取る軸数（X/Y/Z）
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void PlayerCamera::Awake()
{
	KdComponent::Awake();
}

void PlayerCamera::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// 実カメラ「MainCamera」を検索・設定
	m_mainCameraObject = scene->Find("MainCamera");
}

void PlayerCamera::Update()
{
	KdComponent::Update();
	ProcessMouseInput();
}

void PlayerCamera::LateUpdate()
{
	KdComponent::LateUpdate();
	UpdateCameraTransform();
}

//=========================================================
// 内部処理
//=========================================================
void PlayerCamera::ProcessMouseInput()
{
	const auto& mouse = KdInput::GetInstance().GetMouseState();
	if (mouse.positionMode == DirectX::Mouse::MODE_ABSOLUTE)
	{
		return;
	}

	m_rotationAngleYDeg += static_cast<float>(mouse.x) * 0.25f/*kMouseSensitivity*/;

	// -360度〜360度の範囲にラップ
	if (m_rotationAngleYDeg < -kFullRotationDeg)
	{
		m_rotationAngleYDeg += kFullRotationDeg;
	}
	else if (m_rotationAngleYDeg > kFullRotationDeg)
	{
		m_rotationAngleYDeg -= kFullRotationDeg;
	}
}

void PlayerCamera::UpdateCameraTransform()
{
	auto pivotTransform = GetGameObject()->GetTransform();
	if (!pivotTransform) return;

	auto targetObject = m_targetObject.GetGameObject();
	if (!targetObject) return;

	auto targetTransform = targetObject->GetTransform();
	if (!targetTransform) return;

	const KdVector3 targetPosition = targetTransform->GetPosition();

	// プレイヤースケールからカメラ距離の係数を算出（最小サイズ保証付き）
	const KdVector3 targetScale = targetTransform->GetScale();
	const float averageScale = (targetScale.x + targetScale.y + targetScale.z) / kScaleAxisCount;
	const float sizeFactor = std::max(averageScale, m_minSizeFactor);

	// ピボット位置をターゲット位置に追従
	pivotTransform->SetPosition(targetPosition);

	// 水平回転行列を作成
	const KdMatrix playerRotationY = KdMatrix::CreateRotationY(DirectX::XMConvertToRadians(m_rotationAngleYDeg));

	// CameraZoon からアングルオフセットを取得
	auto cameraZoon = GetGameObject()->GetComponent<CameraZoon>();
	if (!cameraZoon || !m_mainCameraObject) return;

	const KdVector3 zoomRotation = cameraZoon->GetRotationOffsetEuler();
	const KdMatrix zoomRotationX = KdMatrix::CreateRotationX(DirectX::XMConvertToRadians(zoomRotation.x));
	const KdMatrix zoomRotationY = KdMatrix::CreateRotationY(DirectX::XMConvertToRadians(zoomRotation.y));
	const KdMatrix zoomRotationZ = KdMatrix::CreateRotationZ(DirectX::XMConvertToRadians(zoomRotation.z));

	// 回転の合成 (ZoomX -> PlayerY -> ZoomY -> ZoomZ)
	const KdMatrix finalRotation = zoomRotationX * playerRotationY * zoomRotationY * zoomRotationZ;

	// スケール補正付き位置オフセットを算出
	const KdVector3 zoomOffset = cameraZoon->GetPositionOffset();
	m_shiftOffset = zoomOffset * sizeFactor;

	KdVector3 rotatedOffset;
	KdVector3::Transform(m_shiftOffset, finalRotation, rotatedOffset);

	// 実カメラ「MainCamera」に最終位置と回転を適用
	auto cameraTransform = m_mainCameraObject->GetTransform();
	if (cameraTransform)
	{
		cameraTransform->SetPosition(targetPosition + rotatedOffset);
		cameraTransform->SetRotation(KdQuaternion::CreateFromRotationMatrix(finalRotation));
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void PlayerCamera::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Text(u8"現在の適用値: (%.2f, %.2f, %.2f)", m_shiftOffset.x, m_shiftOffset.y, m_shiftOffset.z);
	ImGui::DragFloat(u8"回転角度Y", &m_rotationAngleYDeg, 0.01f);
	ImGui::DragFloat(u8"回転角度X", &m_rotationAngleXDeg, 0.01f);
	ImGui::DragFloat(u8"サイズ追従の強さ", &m_sizeFollowMul, 0.01f, 0.0f, 10.0f);
	ImGui::DragFloat(u8"最小サイズ係数", &m_minSizeFactor, 0.01f, 0.01f, 10.0f);
	m_targetObject.Editor_ImGui(u8"追従するオブジェクト");
}

void PlayerCamera::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	KdJsonUtility::GetValue(jsonData, "m_rotangleY", &m_rotationAngleYDeg);
	m_targetObject.Deserialize("m_targetObject", jsonData);
}

void PlayerCamera::PostDeserialize()
{
	m_targetObject.Link();
}

void PlayerCamera::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	outJson["m_rotangleY"] = m_rotationAngleYDeg;
	m_targetObject.Serialize("m_targetObject", outJson);
}
