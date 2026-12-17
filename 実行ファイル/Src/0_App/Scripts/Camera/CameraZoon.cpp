#include "KdFramework.h"
#include "CameraZoon.h"

#include <algorithm>
#include <cmath>

SetClassAssembly(CameraZoon, "Component/Script/Camera");

namespace
{
	const KdVector3 kNormalPositionOffset = { -3.0f, 10.0f, -12.5f };
	const KdVector3 kNormalRotationOffset = { 22.5f, 0.0f, 0.0f };

	const KdVector3 kBrackPositionOffset = { -3.0f, 10.0f, -12.5f };
	const KdVector3 kBrackRotationOffset = { 22.5f, 0.0f, 0.0f };

	bool IsZeroVector(const KdVector3& v)
	{
		return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f;
	}

	void ApplyDefaultIfEmpty(
		CameraZoon::ModePreset& preset,
		const KdVector3& position,
		const KdVector3& rotation)
	{
		if (IsZeroVector(preset.positionOffset) &&
			IsZeroVector(preset.rotationOffset))
		{
			preset.positionOffset = position;
			preset.rotationOffset = rotation;
		}
	}
}

void CameraZoon::Awake()
{
	KdComponent::Awake();
}

void CameraZoon::Start()
{
	KdComponent::Start();

	InitializeDefaultPresets();

	const int modeIndex = std::clamp(
		static_cast<int>(m_currentMode),
		0,
		static_cast<int>(CameraMode::End) - 1);

	m_blendedPositionOffset = m_presets[modeIndex].positionOffset;
	m_blendedRotationOffset = m_presets[modeIndex].rotationOffset;

	m_shakeTimer = 0.0f;
	m_shakeCooldown = 0.0f;
	m_shakePositionOffset = { 0.0f, 0.0f, 0.0f };
	m_shakeRotationOffset = { 0.0f, 0.0f, 0.0f };

	UpdateFinalOffsets();
}

void CameraZoon::Update()
{
	KdComponent::Update();

	const float deltaTime = std::max(
		0.0f,
		KdTime::GetInstance().GetDeltaTime());

	m_shakeCooldown = std::max(0.0f, m_shakeCooldown - deltaTime);

	UpdateModeBlend(deltaTime);
	UpdateShake(deltaTime);
	UpdateFinalOffsets();
}

void CameraZoon::LateUpdate()
{
	KdComponent::LateUpdate();
}

void CameraZoon::SetMode(CameraMode mode)
{
	const int modeIndex = std::clamp(
		static_cast<int>(mode),
		0,
		static_cast<int>(CameraMode::End) - 1);

	m_currentMode = static_cast<CameraMode>(modeIndex);
}

void CameraZoon::StartDestroyShake(float strength, float duration)
{
	if (m_reduceMotion) return;
	if (m_shakeCooldown > 0.0f) return;
	if (strength <= 0.0f || duration <= 0.0f) return;

	m_shakeStrength = std::clamp(strength, 1.0f, 3.0f);
	m_shakeDuration = std::clamp(duration, 0.5f, 1.5f);
	m_shakeTimer = m_shakeDuration;
	m_shakeElapsed = 0.0f;
	m_shakeCooldown = 0.15f;

	// 揺れごとに位相と強さを少し変える
	m_shakePhaseX = KdRandom::GetFloat(-6.2831853f, 6.2831853f);
	m_shakePhaseY = KdRandom::GetFloat(-6.2831853f, 6.2831853f);
	m_shakeRandomScale = KdRandom::GetFloat(2.5f, 5.0f);
}
void CameraZoon::UpdateModeBlend(float deltaTime)
{
	const int modeIndex = std::clamp(
		static_cast<int>(m_currentMode),
		0,
		static_cast<int>(CameraMode::End) - 1);

	const auto& target = m_presets[modeIndex];

	const float blendRate = std::clamp(
		m_blendSpeed * deltaTime,
		0.0f,
		1.0f);

	m_blendedPositionOffset = KdVector3::Lerp(
		m_blendedPositionOffset,
		target.positionOffset,
		blendRate);

	m_blendedRotationOffset = KdVector3::Lerp(
		m_blendedRotationOffset,
		target.rotationOffset,
		blendRate);
}

void CameraZoon::UpdateShake(float deltaTime)
{
	if (m_reduceMotion || m_shakeTimer <= 0.0f)
	{
		m_shakeTimer = 0.0f;
		m_shakePositionOffset = { 0.0f, 0.0f, 0.0f };
		m_shakeRotationOffset = { 0.0f, 0.0f, 0.0f };
		return;
	}

	m_shakeElapsed += deltaTime;
	m_shakeTimer = std::max(0.0f, m_shakeTimer - deltaTime);

	if (m_shakeTimer <= 0.0f)
	{
		m_shakePositionOffset = { 0.0f, 0.0f, 0.0f };
		m_shakeRotationOffset = { 0.0f, 0.0f, 0.0f };
		return;
	}

	// 揺れの終わりに向けて二乗で減衰させる
	const float fade = m_shakeTimer / m_shakeDuration;
	const float amount = fade * fade * m_shakeStrength;

	// 小さな位置揺れだけにする。回転の揺れは画面酔いへの配慮から使わない
	m_shakePositionOffset = {
		std::sin(m_shakeElapsed * 18.0f) * 0.08f * amount,
		std::sin(m_shakeElapsed * 13.0f) * 0.04f * amount,
		0.0f
	};

	m_shakeRotationOffset = { 0.0f, 0.0f, 0.0f }; 
	
}

void CameraZoon::UpdateFinalOffsets()
{
	m_finalPositionOffset =
		m_blendedPositionOffset + m_shakePositionOffset;

	m_finalRotationOffset =
		m_blendedRotationOffset + m_shakeRotationOffset;
}

void CameraZoon::InitializeDefaultPresets()
{
	ApplyDefaultIfEmpty(
		m_presets[static_cast<int>(CameraMode::Normal)],
		kNormalPositionOffset,
		kNormalRotationOffset);

	ApplyDefaultIfEmpty(
		m_presets[static_cast<int>(CameraMode::Brack)],
		kBrackPositionOffset,
		kBrackRotationOffset);
}

void CameraZoon::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Separator();
	ImGui::DragFloat(
		u8"モード遷移速度",
		&m_blendSpeed,
		0.1f,
		0.1f,
		20.0f);

	ImGui::Checkbox(u8"カメラ揺れを軽減", &m_reduceMotion);

	const char* modeNames[] = { "Normal", "Brack" };
	int currentModeIndex = static_cast<int>(m_currentMode);

	if (ImGui::Combo(
		u8"現在のモード",
		&currentModeIndex,
		modeNames,
		IM_ARRAYSIZE(modeNames)))
	{
		SetMode(static_cast<CameraMode>(currentModeIndex));
	}

	ImGui::Separator();

	for (int i = 0; i < IM_ARRAYSIZE(modeNames); ++i)
	{
		ImGui::PushID(i);

		if (ImGui::CollapsingHeader(modeNames[i]))
		{
			ImGui::DragFloat3(
				u8"位置オフセット",
				&m_presets[i].positionOffset.x,
				0.1f);

			ImGui::DragFloat3(
				u8"角度オフセット",
				&m_presets[i].rotationOffset.x,
				0.1f);
		}

		ImGui::PopID();
	}
}

void CameraZoon::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	KdJsonUtility::GetValue(jsonData, "BlendSpeed", &m_blendSpeed);

	// 古いセーブデータに項目がなければ、既定値 false のまま
	if (jsonData.contains("ReduceMotion"))
	{
		m_reduceMotion = jsonData["ReduceMotion"].get<bool>();
	}

	if (!jsonData.contains("Presets")) return;

	const auto& presetsJson = jsonData["Presets"];
	const int modeCount = static_cast<int>(CameraMode::End);

	for (int i = 0;
		i < modeCount && i < static_cast<int>(presetsJson.size());
		++i)
	{
		KdJsonUtility::GetArray(
			presetsJson[i],
			"Pos",
			&m_presets[i].positionOffset.x,
			3);

		KdJsonUtility::GetArray(
			presetsJson[i],
			"Rot",
			&m_presets[i].rotationOffset.x,
			3);
	}
}

void CameraZoon::PostDeserialize()
{
}

void CameraZoon::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["BlendSpeed"] = m_blendSpeed;
	outJson["ReduceMotion"] = m_reduceMotion;

	nlohmann::json presetsJson = nlohmann::json::array();

	for (int i = 0; i < static_cast<int>(CameraMode::End); ++i)
	{
		nlohmann::json presetJson;

		presetJson["Pos"] = KdJsonUtility::CreateArray(
			&m_presets[i].positionOffset.x,
			3);

		presetJson["Rot"] = KdJsonUtility::CreateArray(
			&m_presets[i].rotationOffset.x,
			3);

		presetsJson.push_back(presetJson);
	}

	outJson["Presets"] = presetsJson;
}