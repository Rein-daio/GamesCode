#pragma once

#include "Component/KdScriptComponent.h"

/// <summary>
/// カメラモード補間と破壊時のカメラ揺れを制御するコンポーネント
/// </summary>
class CameraZoon : public KdScriptComponent
{
public:
	enum class CameraMode
	{
		Normal,
		Brack,
		End
	};

	struct ModePreset
	{
		KdVector3 positionOffset = { 0.0f, 0.0f, 0.0f };
		KdVector3 rotationOffset = { 0.0f, 0.0f, 0.0f }; // オイラー角（度）
	};

	CameraZoon() = default;
	~CameraZoon() override = default;

	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	void SetMode(CameraMode mode);
	CameraMode GetMode() const { return m_currentMode; }

	/// <summary>モード補間と揺れを含む最終位置オフセット</summary>
	const KdVector3& GetPositionOffset() const { return m_finalPositionOffset; }

	/// <summary>モード補間と揺れを含む最終回転オフセット（度）</summary>
	const KdVector3& GetRotationOffsetEuler() const { return m_finalRotationOffset; }

	/// <summary>破壊時のカメラ揺れを開始する</summary>
	void StartDestroyShake(float strength = 0.25f, float duration = 0.22f);

	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	void UpdateModeBlend(float deltaTime);
	void UpdateShake(float deltaTime);
	void UpdateFinalOffsets();
	void InitializeDefaultPresets();

private:
	static constexpr float kDefaultBlendSpeed = 3.0f;

	ModePreset m_presets[static_cast<int>(CameraMode::End)];
	CameraMode m_currentMode = CameraMode::Normal;

	// モード補間後の基本オフセット
	KdVector3 m_blendedPositionOffset = { 0.0f, 0.0f, 0.0f };
	KdVector3 m_blendedRotationOffset = { 0.0f, 0.0f, 0.0f };

	// 揺れを加えた最終オフセット
	KdVector3 m_finalPositionOffset = { 0.0f, 0.0f, 0.0f };
	KdVector3 m_finalRotationOffset = { 0.0f, 0.0f, 0.0f };

	float m_blendSpeed = kDefaultBlendSpeed;

	// true の場合、揺れを再生しない
	bool m_reduceMotion = false;

	// 一時的な揺れの状態
	float m_shakeTimer = 0.0f;
	float m_shakeDuration = 0.0f;
	float m_shakeElapsed = 0.0f;
	float m_shakeStrength = 0.0f;
	float m_shakeCooldown = 0.0f;
	float m_shakePhaseX = 0.0f;
	float m_shakePhaseY = 0.0f;
	float m_shakeRandomScale = 1.0f;
	KdVector3 m_shakePositionOffset = { 0.0f, 0.0f, 0.0f };
	KdVector3 m_shakeRotationOffset = { 0.0f, 0.0f, 0.0f };
};