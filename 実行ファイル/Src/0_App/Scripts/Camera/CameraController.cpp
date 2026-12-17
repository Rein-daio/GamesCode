#include "KdFramework.h"
#include "CameraController.h"

SetClassAssembly(CameraController, "Component/Script/Camera");

//=========================================================
// ライフサイクルイベント
//=========================================================
void CameraController::Awake()
{
	KdComponent::Awake();
}

void CameraController::Start()
{
	KdComponent::Start();
}

void CameraController::Update()
{
	KdComponent::Update();

	ProcessMouseInput();
	UpdateTransform();
}

void CameraController::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// 内部処理
//=========================================================
void CameraController::ProcessMouseInput()
{
	auto& input = KdInput::GetInstance();
	const auto& mouseState = input.GetMouseState();

	// 左クリックかつ、ImGuiのUI操作中でない場合にマウス相対モード（キャプチャ）を開始
	if (input.GetMouseTracker().leftButton == DirectX::Mouse::ButtonStateTracker::PRESSED)
	{
		bool wantCapture = false;
#ifdef _EDITOR_MODE_
		if (ImGui::GetCurrentContext())
		{
			wantCapture = ImGui::GetIO().WantCaptureMouse;
		}
#endif
		if (!wantCapture)
		{
			input.GetMouse().SetMode(DirectX::Mouse::MODE_RELATIVE);
		}
	}

	// ESCキー押下でマウスロック解除
	if (input.GetKeyboardTracker().IsKeyPressed(DirectX::Keyboard::Keys::Escape))
	{
		input.GetMouse().SetMode(DirectX::Mouse::MODE_ABSOLUTE);
	}

	// 相対モード時のみ水平回転角を加算
	if (mouseState.positionMode == DirectX::Mouse::MODE_RELATIVE)
	{
		m_angleYDeg += static_cast<float>(mouseState.x) * m_rotateSpeed;
	}
}

void CameraController::UpdateTransform()
{
	auto target = m_targetObject.GetGameObject();
	if (!target) return;

	auto targetTransform = target->GetTransform();
	if (!targetTransform) return;

	// ターゲットのワールド座標を取得
	const KdVector3 targetPosition = targetTransform->GetPosition();

	// 水平回転行列を作成
	const KdMatrix rotation = KdMatrix::CreateRotationY(m_angleYDeg * KdDeg2Rad);

	// 回転後のオフセットを加算したカメラ位置を算出
	const KdVector3 cameraPosition = targetPosition + KdVector3::Transform(m_offset, rotation);

	// カメラのトランスフォームに反映
	auto transform = GetGameObject()->GetTransform();
	if (transform)
	{
		transform->SetPosition(cameraPosition);
		transform->SetRotation(KdQuaternion::CreateFromRotationMatrix(rotation));
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void CameraController::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	m_targetObject.Editor_ImGui(u8"追いかけるターゲット");

	ImGui::DragFloat3(u8"追従オフセット", &m_offset.x, 0.1f);
	ImGui::Separator();
	ImGui::DragFloat(u8"現在のY角度", &m_angleYDeg, 0.1f);
	ImGui::DragFloat(u8"回転感度", &m_rotateSpeed, 0.01f);
}

void CameraController::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	m_targetObject.Deserialize("m_refTarget", jsonData);

	KdJsonUtility::GetArray(jsonData, "Offset", &m_offset.x, 3);
	KdJsonUtility::GetValue(jsonData, "AngleY", &m_angleYDeg);
	KdJsonUtility::GetValue(jsonData, "RotateSpeed", &m_rotateSpeed);
}

void CameraController::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_targetObject.Serialize("m_refTarget", outJson);

	outJson["Offset"]      = KdJsonUtility::CreateArray(&m_offset.x, 3);
	outJson["AngleY"]      = m_angleYDeg;
	outJson["RotateSpeed"] = m_rotateSpeed;
}

void CameraController::PostDeserialize()
{
	m_targetObject.Link();
}
