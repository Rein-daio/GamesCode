#pragma once
#include "../KdComponent.h"
// 単体動作を管理するコンポーネント

// Tweenコンポーネントと描画コンポーネントを繋ぐためのインターフェース
class ITweenMaterialTarget
{
public:
	virtual ~ITweenMaterialTarget() = default;

	// 操作対象のマテリアルリストを返す
	virtual std::vector<std::shared_ptr<KdMaterial>> GetTweenMaterials() = 0;

	virtual std::string GetBaseColorValueName() const { return "g_testColor"; }
	virtual int GetUsePassIdx() const { return 0; }
};

class KdTweenComponent : public KdComponent
{
public:
	virtual void Awake() override { KdComponent::Awake();};
	virtual void Update() override;
	virtual void Draw() {}
	virtual void Editor_ImGui() override;
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	// 外部からの操作用
	void Play() { m_isPlaying = true; m_progress = 0.0f; }
	void Pause() { m_isPlaying = false; }
	void Stop() { m_isPlaying = false; m_progress = 0.0f; }

	// 補間が完了しているかどうか
	bool IsEnd() const {return (m_isPlaying == false && m_progress >= m_lifespan && m_loop == false);}

protected:
	float m_lifespan = 1.0f; // このTweenの時間
	bool m_loop = false; // ループするかどうか

	// Runtime
	bool m_isPlaying = false; // 再生中かどうか
	float m_progress = 0; // 進行具合
};

class KdTransformTween : public KdTweenComponent
{
public:
	virtual void Awake() override;
	virtual void Update() override ;
	virtual void Draw() {}
	virtual void Editor_ImGui() override;
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;
protected:
	// 拡縮
	KdVector3 m_vStartScale = {1,1,1};
	KdVector3 m_vEndScale = {1,1,1};
	KdEase::EaseType m_scaleEaseType = KdEase::EaseType::Linear;
};

// 色変化用のTween　受け取る側はITweenMaterialTargetを継承する
class KdColorTween : public KdTweenComponent
{
public:
	virtual void Awake() override;
	virtual void Start() override;
	virtual void Update() override;
	virtual void Draw() {}
	virtual void Editor_ImGui() override;
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	// 現在のColorを取得する用（将来のシェーダー渡し等に備えて）
	const Math::Color& GetCurrentColor() const { return m_currentColor; }

protected:
	// カラー
	Math::Color m_startColor = {1.0f, 1.0f, 1.0f, 1.0f};
	Math::Color m_endColor = {1.0f, 1.0f, 1.0f, 1.0f};
	Math::Color m_currentColor = {1.0f, 1.0f, 1.0f, 1.0f};
	KdEase::EaseType m_colorEaseType = KdEase::EaseType::Linear;

	// マテリアル連携
	ITweenMaterialTarget* m_pTargetInterface = nullptr;
	std::weak_ptr<KdMaterial> m_targetMaterial;
	std::string m_targetValueName = "g_testColor";
	int m_passIdx = 0;
};

// 複数のTweenを一括操作するためのコンポーネント
class KdTweenController : public KdComponent
{
public:
	virtual void Awake() override { KdComponent::Awake(); }
	virtual void Start() override;
	virtual void Update() override;
	virtual void Editor_ImGui() override;
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	void PlayAll();
	void PauseAll();
	void StopAll();

private:
	bool m_includeChildren = false; // 子供や孫のTweenも対象に含めるか
	bool m_playOnStart = false; // Start関数で開始を呼び出すか
	bool m_destroyOnEnd = false; // 再生が終了したら自身を削除するか

	bool m_isEditorStarted = false; // エディタから再生命令がされたか
};