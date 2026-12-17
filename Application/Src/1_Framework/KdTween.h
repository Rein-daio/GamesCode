// KdTween.h
#pragma once
#include "Component/KdComponent.h"
#include "KdFramework.h"
#include "Math/KdEase.h"
#include <functional>

//--------------------------------------------------------
// マテリアル Tween 対象インターフェース
//--------------------------------------------------------
class ITweenMaterialTarget
{
public:
    virtual ~ITweenMaterialTarget() = default;

    // 対象マテリアル一覧
    virtual std::vector<std::shared_ptr<KdMaterial>> GetTweenMaterials() = 0;

    // ベースカラー変数名
    virtual std::string GetBaseColorName() const { return "g_BaseColor"; }

    // 使用パス番号
    virtual int GetUsePassIdx() const { return 0; }
};

//--------------------------------------------------------
// Tween 基底コンポーネント（コールバック＋チェーン対応）
//--------------------------------------------------------
class KdTweenComponent : public KdComponent
{
public:
    KdTweenComponent() = default;
    virtual ~KdTweenComponent() = default;

    virtual void Awake() override { KdComponent::Awake(); }

    virtual void Update() override;

    virtual void Editor_ImGui() override;
    virtual void Deserialize(const nlohmann::json& jsonData) override;
    virtual void Serialize(nlohmann::json& outJson) const override;

    virtual bool IsInitComponent() const { return true; }

    // 再生制御
    void Play();
    void RePlay() { m_isPlaying = true; }
    void Pause() { m_isPlaying = false; }
    void Stop()
    {
        m_isPlaying = false;
        m_progress = 0.0f;
    }
    void End() { m_loop = false; }

    bool IsEnd() const
    {
        return (!m_isPlaying &&
            m_progress >= m_lifespan &&
            m_loop == false);
    }

    bool GetLoop() const { return m_loop; }
    bool GetPlay() const { return m_isPlaying; }

    // 設定系
    void SetDuration(float sec) { m_lifespan = sec; }
    void SetLoop(bool loop) { m_loop = loop; }

    // コールバック
    void SetOnStart(const std::function<void()>& cb) { m_onStart = cb; }
    void SetOnUpdate(const std::function<void(float)>& cb) { m_onUpdate = cb; }
    void SetOnComplete(const std::function<void()>& cb) { m_onComplete = cb; }

    // チェーン
    void Then(const std::shared_ptr<KdTweenComponent>& next) { m_next = next; }

protected:
    float m_lifespan = 1.0f;   // Tween の持続時間
    bool  m_loop = false;  // ループ
    bool  m_End = false;
    float m_lifeAlf = 1.0f;
    bool  m_isPlaying = false;  // 再生中か？
    float m_progress = 0.0f;   // 経過時間

    // コールバック
    std::function<void()>      m_onStart;
    std::function<void(float)> m_onUpdate;
    std::function<void()>      m_onComplete;

    // チェーン先
    std::shared_ptr<KdTweenComponent> m_next;
};

//--------------------------------------------------------
// Transform Tween
//--------------------------------------------------------
enum TransTween
{
    none = 0x00,
    scale = 0x01,
    pos = 0x02,
    rot = 0x04,
};

class KdTransformTween : public KdTweenComponent
{
public:
    virtual void Awake() override { KdTweenComponent::Awake(); }
    virtual void Update() override;

    virtual void UpdateScale(float par);
    virtual void UpdateTrans(float par);
    virtual void UpdateRot(float par);

    virtual void Editor_ImGui() override;
    virtual void Deserialize(const nlohmann::json& jsonData) override;
    virtual void Serialize(nlohmann::json& outJson) const override;

    void SetIsAllTrans()
    {
        if ((m_transTween & (TransTween::pos | TransTween::scale | TransTween::rot)) ==
            (TransTween::pos | TransTween::scale | TransTween::rot))
        {
            m_isAllTrans = true;
        }
        else
        {
            m_isAllTrans = false;
        }
    }

    // コードから設定しやすいヘルパ
    void SetPosition(const KdVector3& s, const KdVector3& e)
    {
        m_StartTrans = s;
        m_EndTrans = e;
        m_transTween = static_cast<TransTween>(m_transTween | TransTween::pos);
    }
    void SetScale(const KdVector3& s, const KdVector3& e)
    {
        m_StartScale = s;
        m_EndScale = e;
        m_transTween = static_cast<TransTween>(m_transTween | TransTween::scale);
    }
    void SetRotationDeg(const KdVector3& s, const KdVector3& e)
    {
        m_StartRot = s;
        m_EndRot = e;
        m_transTween = static_cast<TransTween>(m_transTween | TransTween::rot);
    }

    void SetEasePos(KdEase::EaseType e) { PlayEaseTrans = e; }
    void SetEaseScale(KdEase::EaseType e) { PlayEaseScale = e; }
    void SetEaseRot(KdEase::EaseType e) { PlayEaseRot = e; }

protected:
    KdVector3 m_StartScale = {};
    KdVector3 m_EndScale = {};
    KdVector3 m_StartTrans = {};
    KdVector3 m_EndTrans = {};
    KdVector3 m_StartRot = {};
    KdVector3 m_EndRot = {};

    KdEase::EaseType PlayEaseScale = KdEase::Linear;
    KdEase::EaseType PlayEaseTrans = KdEase::Linear;
    KdEase::EaseType PlayEaseRot = KdEase::Linear;

    TransTween m_transTween = TransTween::scale;
    bool       m_isAllTrans = false;
};

//--------------------------------------------------------
// DelayItem / PendingDelayItem
//--------------------------------------------------------
struct DelayItem
{
    int  LoadIndex = 1;      // 優先度（フェーズ）
    bool isPlay = false;
    float time = 0.2f;
    std::shared_ptr<KdTweenComponent> tween;
};

struct PendingDelayItem
{
    int         LoadIndex = 1;
    float       time = 0.0f;
    std::string guid;
    int         occurrence = 0; // 同一 GUID 内で何番目の Tween か(0 始まり)
};

//--------------------------------------------------------
// Tween Controller
//--------------------------------------------------------
class KdTweenController : public KdComponent
{
public:
    virtual void Awake() override { KdComponent::Awake(); }
    virtual void Start() override;
    virtual void Update() override;
    virtual void Editor_ImGui() override;
    virtual void Deserialize(const nlohmann::json& jsonData) override;
    virtual void PostDeserialize() override;
    virtual void Serialize(nlohmann::json& outJson) const override;

    void PlayAll();
    void PauseAll();
    void StopAll();
    void RegisterDelayItems();
    std::shared_ptr<KdTweenComponent> FindTweenByGuid(const std::string& guid, int occurrence);
    void CheckFazeEnd();
    void PlayFazeAll(int faze);
    void PlayFaze(int faze);
    void PauseFaze(int faze);
    void StopFaze(int faze);
    void EndFaze(int faze);
    void PlayFazeDelay();

    // 状態取得
    bool IsAllFinished() const { return m_end; }
    bool IsAllPlaying()  const { return m_play; }
    int  GetCurrentFaze() const { return faze; }
    int  GetNextFaze()    const { return faze + 1; }

private:
    bool m_includeChildren = false;

    bool m_play = false;
    bool m_loop = false;
    bool m_end = false;
    bool m_start = false;
    bool m_destroy = false;

    int   faze = 1;
    int   fazeMax = 1;
    float m_timer = 0.0f;

    std::vector<DelayItem>        m_delayQueue;
    std::vector<PendingDelayItem> m_pendingDelayItems;
};

//--------------------------------------------------------
// Color Tween
//--------------------------------------------------------
class KdColorTween : public KdTweenComponent
{
public:
    virtual void Awake() override;
    virtual void Start() override;
    virtual void Update() override;

    virtual void Editor_ImGui() override;
    virtual void Deserialize(const nlohmann::json& jsonData) override;
    virtual void Serialize(nlohmann::json& outJson) const override;

    // 設定ヘルパ
    void SetColors(const Math::Color& s, const Math::Color& e)
    {
        m_startColor = s;
        m_endColor = e;
    }
    void SetEase(KdEase::EaseType e)
    {
        ColorEaseType = e;
    }
    void SetTarget(const std::shared_ptr<KdMaterial>& mat,
        const std::string& varName,
        int passIdx)
    {
        m_targetMaterial = mat;
        m_targetColorName = varName;
        m_targetPassIdx = passIdx;
    }

protected:
    ITweenMaterialTarget* m_target = nullptr;
    std::weak_ptr<KdMaterial>  m_targetMaterial;
    std::string                m_targetColorName = "g_testColor";
    int                        m_targetPassIdx = 0;

    Math::Color m_startColor = { 1,1,1,1 };
    Math::Color m_endColor = { 1,1,1,1 };
    Math::Color m_currentColor = { 1,1,1,1 };

    KdEase::EaseType ColorEaseType = KdEase::Linear;
};
