// KdTween.cpp
#include "KdTween.h"
#include "Editor/KdEditorData.h"


//--------------------------------------------------------
// 共通 EaseType コンボ
//--------------------------------------------------------
static bool DrawEaseTypeCombo(const char* label, KdEase::EaseType& current)
{
    static const char* easeNames[] = {
        "Linear",
        "InQuad",
        "OutQuad",
        "OutBack",
        "OutWeeb",
        "OutFast"
    };
    int ease = static_cast<int>(current);
    if (ImGui::Combo(label, &ease, easeNames, IM_ARRAYSIZE(easeNames)))
    {
        current = static_cast<KdEase::EaseType>(ease);
        return true;
    }
    return false;
}

//--------------------------------------------------------
// KdTweenComponent
//--------------------------------------------------------
void KdTweenComponent::Update()
{
    KdComponent::Update();
    if (!m_isPlaying) return;

    float dt = KdTime::GetInstance().GetDeltaTime();
    m_progress += dt;

    float t = (m_lifespan > 0.0f) ? (m_progress / m_lifespan) : 1.0f;
    if (t > 1.0f) t = 1.0f;

    if (m_onUpdate) m_onUpdate(t);

    if (m_progress >= m_lifespan)
    {
        if (!m_loop)
        {
            m_isPlaying = false;
            m_progress = m_lifespan;
        }
        else
        {
            m_progress -= m_lifespan;
        }

        if (!m_isPlaying)
        {
            if (m_onComplete) m_onComplete();
            if (m_next)       m_next->Play();
        }
    }
}

void KdTweenComponent::Play()
{
    m_isPlaying = true;
    m_progress = 0.0f;
    m_End = false;
    if (m_onStart) m_onStart();
}

void KdTweenComponent::Editor_ImGui()
{
    KdComponent::Editor_ImGui();

    if (ImGui::Button(u8"Play")) { Play(); }
    ImGui::SameLine();
    if (ImGui::Button(u8"RePlay")) { RePlay(); }
    ImGui::SameLine();
    if (ImGui::Button(u8"Pause")) { Pause(); }
    ImGui::SameLine();
    if (ImGui::Button(u8"Stop")) { Stop(); }
    ImGui::SameLine();
    ImGui::Checkbox(u8"Loop", &m_loop);

    if (m_isPlaying)
    {
        float dummy = m_progress;
        ImGui::SliderFloat(u8"", &dummy, 0.0f, m_lifespan);
    }
    else
    {
        ImGui::SliderFloat(u8"", &m_progress, 0.0f, m_lifespan);
    }
    ImGui::DragFloat(u8"Lifespan", &m_lifespan, 0.01f, 0.0f, 100.0f);
}

void KdTweenComponent::Deserialize(const nlohmann::json& jsonData)
{
    KdComponent::Deserialize(jsonData);
    if (jsonData.contains("m_lifespan"))
    {
        m_lifespan = jsonData["m_lifespan"];
    }
    if (jsonData.contains("m_loop"))
    {
        m_loop = jsonData["m_loop"];
    }
}

void KdTweenComponent::Serialize(nlohmann::json& outJson) const
{
    KdComponent::Serialize(outJson);
    outJson["m_lifespan"] = m_lifespan;
    outJson["m_loop"] = m_loop;
}

//--------------------------------------------------------
// KdTransformTween
//--------------------------------------------------------
void KdTransformTween::Update()
{
    // ベースの時間管理
    KdTweenComponent::Update();

    if (m_lifespan <= 0.0f) return;
    float par = m_progress / m_lifespan;

    if (m_transTween & TransTween::scale)
    {
        UpdateScale(par);
    }
    if (m_transTween & TransTween::pos)
    {
        UpdateTrans(par);
    }
    if (m_transTween & TransTween::rot)
    {
        UpdateRot(par);
    }
}

void KdTransformTween::UpdateScale(float par)
{
    float p = KdEase::Ease(PlayEaseScale, par);
    auto vLerpScale = KdVector3::Lerp(m_StartScale, m_EndScale, p);

    auto gameObject = GetGameObject();
    if (!gameObject) return;
    auto trans = gameObject->GetTransform();
    if (!trans) return;

    trans->SetLocalScale(vLerpScale);
}

void KdTransformTween::UpdateTrans(float par)
{
    float p = KdEase::Ease(PlayEaseTrans, par);
    KdVector3 pos = KdVector3::Lerp(m_StartTrans, m_EndTrans, p);

    auto gameObject = GetGameObject();
    if (!gameObject) return;
    auto trans = gameObject->GetTransform();
    if (!trans) return;

    trans->SetLocalPosition(pos);
}

void KdTransformTween::UpdateRot(float par)
{
    float p = KdEase::Ease(PlayEaseRot, par);
    KdVector3 rotDeg = KdVector3::Lerp(m_StartRot, m_EndRot, p);

    KdVector3 rotRad = {
        DirectX::XMConvertToRadians(rotDeg.x),
        DirectX::XMConvertToRadians(rotDeg.y),
        DirectX::XMConvertToRadians(rotDeg.z)
    };

    DirectX::SimpleMath::Quaternion q =
        DirectX::SimpleMath::Quaternion::CreateFromYawPitchRoll(
            rotRad.y,  // Yaw
            rotRad.x,  // Pitch
            rotRad.z   // Roll
        );

    auto gameObject = GetGameObject();
    if (!gameObject) return;
    auto trans = gameObject->GetTransform();
    if (!trans) return;

    trans->SetLocalRotation(q);
}

void KdTransformTween::Editor_ImGui()
{
    KdTweenComponent::Editor_ImGui();

    if (ImGui::TreeNodeEx(u8"ALLTrans", ImGuiTreeNodeFlags_DefaultOpen))
    {
        if (ImGui::Checkbox(u8"All", &m_isAllTrans))
        {
            if (m_isAllTrans)
            {
                m_transTween = static_cast<TransTween>(
                    TransTween::scale | TransTween::pos | TransTween::rot);
            }
            else
            {
                m_transTween = TransTween::none;
            }
        }

        bool useScale = (m_transTween & TransTween::scale) == TransTween::scale;
        bool usePos = (m_transTween & TransTween::pos) == TransTween::pos;
        bool useRot = (m_transTween & TransTween::rot) == TransTween::rot;

        bool changed = false;
        if (ImGui::Checkbox(u8"Scale", &useScale))
        {
            if (useScale) m_transTween = static_cast<TransTween>(m_transTween | TransTween::scale);
            else          m_transTween = static_cast<TransTween>(m_transTween & ~TransTween::scale);
            changed = true;
        }
        if (ImGui::Checkbox(u8"Position", &usePos))
        {
            if (usePos) m_transTween = static_cast<TransTween>(m_transTween | TransTween::pos);
            else        m_transTween = static_cast<TransTween>(m_transTween & ~TransTween::pos);
            changed = true;
        }
        if (ImGui::Checkbox(u8"Rotation", &useRot))
        {
            if (useRot) m_transTween = static_cast<TransTween>(m_transTween | TransTween::rot);
            else        m_transTween = static_cast<TransTween>(m_transTween & ~TransTween::rot);
            changed = true;
        }

        if (changed)
        {
            SetIsAllTrans();
        }

        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx(u8"Scale Tween", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat3(u8"Start Scale", &m_StartScale.x, 0.01f);
        ImGui::DragFloat3(u8"End Scale", &m_EndScale.x, 0.01f);
        DrawEaseTypeCombo(u8"Ease Type##Scale", PlayEaseScale);
        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx(u8"Translation Tween", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat3(u8"Start Position", &m_StartTrans.x, 0.01f);
        ImGui::DragFloat3(u8"End Position", &m_EndTrans.x, 0.01f);
        DrawEaseTypeCombo(u8"Ease Type##Trans", PlayEaseTrans);
        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx(u8"Rotation Tween", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::DragFloat3(u8"Start Rotation", &m_StartRot.x, 0.01f);
        ImGui::DragFloat3(u8"End Rotation", &m_EndRot.x, 0.01f);
        DrawEaseTypeCombo(u8"Ease Type##Rot", PlayEaseRot);
        ImGui::TreePop();
    }
}

void KdTransformTween::Deserialize(const nlohmann::json& jsonData)
{
    KdTweenComponent::Deserialize(jsonData);

    if (jsonData.contains("m_StartScale"))
    {
        auto a = jsonData["m_StartScale"];
        m_StartScale = { a[0], a[1], a[2] };
    }
    if (jsonData.contains("m_EndScale"))
    {
        auto a = jsonData["m_EndScale"];
        m_EndScale = { a[0], a[1], a[2] };
    }
    if (jsonData.contains("EaseTypeScale"))
    {
        PlayEaseScale = static_cast<KdEase::EaseType>(jsonData["EaseTypeScale"].get<int>());
    }

    if (jsonData.contains("m_StartTrans"))
    {
        auto a = jsonData["m_StartTrans"];
        m_StartTrans = { a[0], a[1], a[2] };
    }
    if (jsonData.contains("m_EndTrans"))
    {
        auto a = jsonData["m_EndTrans"];
        m_EndTrans = { a[0], a[1], a[2] };
    }
    if (jsonData.contains("EaseTypeTrans"))
    {
        PlayEaseTrans = static_cast<KdEase::EaseType>(jsonData["EaseTypeTrans"].get<int>());
    }

    if (jsonData.contains("m_StartRot"))
    {
        auto a = jsonData["m_StartRot"];
        m_StartRot = { a[0], a[1], a[2] };
    }
    if (jsonData.contains("m_EndRot"))
    {
        auto a = jsonData["m_EndRot"];
        m_EndRot = { a[0], a[1], a[2] };
    }
    if (jsonData.contains("EaseTypeRot"))
    {
        PlayEaseRot = static_cast<KdEase::EaseType>(jsonData["EaseTypeRot"].get<int>());
    }
    if (jsonData.contains("transTween"))
    {
        m_transTween = static_cast<TransTween>(jsonData["transTween"].get<int>());
    }
    if (jsonData.contains("m_isAllTrans"))
    {
        m_isAllTrans = jsonData["m_isAllTrans"];
    }
}

void KdTransformTween::Serialize(nlohmann::json& outJson) const
{
    KdTweenComponent::Serialize(outJson);

    outJson["m_StartScale"] = { m_StartScale.x, m_StartScale.y, m_StartScale.z };
    outJson["m_EndScale"] = { m_EndScale.x,   m_EndScale.y,   m_EndScale.z };
    outJson["EaseTypeScale"] = static_cast<int>(PlayEaseScale);

    outJson["m_StartTrans"] = { m_StartTrans.x, m_StartTrans.y, m_StartTrans.z };
    outJson["m_EndTrans"] = { m_EndTrans.x,   m_EndTrans.y,   m_EndTrans.z };
    outJson["EaseTypeTrans"] = static_cast<int>(PlayEaseTrans);

    outJson["m_StartRot"] = { m_StartRot.x, m_StartRot.y, m_StartRot.z };
    outJson["m_EndRot"] = { m_EndRot.x,   m_EndRot.y,   m_EndRot.z };
    outJson["EaseTypeRot"] = static_cast<int>(PlayEaseRot);

    outJson["transTween"] = static_cast<int>(m_transTween);
    outJson["m_isAllTrans"] = m_isAllTrans;
}

//--------------------------------------------------------
// KdTweenController
//--------------------------------------------------------
SetClassAssembly(KdTransformTween, "Component/Tween");
SetClassAssembly(KdTweenController, "Component/Tween");
SetClassAssembly(KdColorTween, "Component/Tween");

void KdTweenController::Start()
{
    KdComponent::Start();
    if (m_start)
    {
        PlayAll();
    }
}

void KdTweenController::Update()
{
    KdComponent::Update();
    if (m_play)
    {
        CheckFazeEnd();
        PlayFazeDelay();
    }
}

void KdTweenController::Editor_ImGui()
{
    KdComponent::Editor_ImGui();

    if (ImGui::TreeNodeEx(u8"ALLEffect", ImGuiTreeNodeFlags_DefaultOpen))
    {
        ImGui::Checkbox("Children", &m_includeChildren);
        ImGui::Checkbox(u8"開始実行", &m_start);
        ImGui::Checkbox(u8"破棄フラグ", &m_destroy);
        ImGui::Checkbox(u8"ループフラグ", &m_loop);

        if (ImGui::Button(u8"PlayALL")) { PlayAll(); }
        if (ImGui::Button(u8"PauseALL")) { PauseAll(); }
        if (ImGui::Button(u8"StopALL")) { StopAll(); }
        if (ImGui::Button(u8"PlayFaze")) { PlayFaze(faze); }
        if (ImGui::Button(u8"PauseFaze")) { PauseFaze(faze); }
        if (ImGui::Button(u8"StopFaze")) { StopFaze(faze); }
        if (ImGui::Button(u8"オブジェクト登録"))
        {
            RegisterDelayItems();
        }
        ImGui::TreePop();
    }

    if (ImGui::TreeNodeEx(u8"DelayQueue", ImGuiTreeNodeFlags_DefaultOpen))
    {
        int index = 0;
        for (auto& item : m_delayQueue)
        {
            std::string label = "Item " + std::to_string(index);
            if (ImGui::TreeNode(label.c_str()))
            {
                ImGui::Checkbox("isPlay", &item.isPlay);
                ImGui::DragFloat("time", &item.time, 0.01f);
                ImGui::DragInt("LoadIndex", &item.LoadIndex, 1);

                if (item.tween)
                {
                    auto tween = item.tween;
                    auto go = tween->GetGameObject();
                    if (go)
                    {
                        ImGui::Text("GameObject: %s", go->GetName().c_str());
                    }
                    ImGui::Text("Tween Type: %s", tween->GetClassName().c_str());
                }
                else
                {
                    ImGui::Text("tween = null");
                }

                ImGui::TreePop();
            }
            ++index;
        }

        ImGui::TreePop();
    }
}

void KdTweenController::Deserialize(const nlohmann::json& jsonData)
{
    KdComponent::Deserialize(jsonData);
    if (jsonData.contains("Children"))   m_includeChildren = jsonData["Children"];
    if (jsonData.contains("m_start"))    m_start = jsonData["m_start"];
    if (jsonData.contains("m_loop"))     m_loop = jsonData["m_loop"];
    if (jsonData.contains("m_destroy"))  m_destroy = jsonData["m_destroy"];

   
    m_pendingDelayItems.clear();

    if (jsonData.contains("DelayQueue"))
    {
        const auto& arr = jsonData["DelayQueue"];
        for (const auto& obj : arr)
        {
            PendingDelayItem pending;
            pending.time = obj.value("time", 0.0f);
            pending.LoadIndex = obj.value("LoadIndex", 1);
            pending.guid = obj.value("tween", "");
            pending.occurrence = obj.value("tweenOccurrence", 0);
            m_pendingDelayItems.push_back(pending);
        }
    }
}

void KdTweenController::PostDeserialize()
{
    if (m_pendingDelayItems.empty())
    {
        return;
    }
    m_delayQueue.clear();
    for (auto& pending : m_pendingDelayItems)
    {
        auto tween = FindTweenByGuid(pending.guid, pending.occurrence);
        if (tween)
        {
            m_delayQueue.push_back({ pending.LoadIndex, false, pending.time, tween });
        }
    }
    m_pendingDelayItems.clear();
}

void KdTweenController::Serialize(nlohmann::json& outJson) const
{
    KdComponent::Serialize(outJson);
    outJson["Children"] = m_includeChildren;
    outJson["m_start"] = m_start;
    outJson["m_destroy"] = m_destroy;
    outJson["m_loop"] = m_loop;

    std::vector<std::shared_ptr<KdTweenComponent>> tweens;
    auto game = GetGameObject();
    if (game)
    {
        if (m_includeChildren)
            game->GetComponentsInChildren<KdTweenComponent>(tweens);
        else
            game->GetComponents<KdTweenComponent>(tweens);
    }

    nlohmann::json arr = nlohmann::json::array();
    for (auto& item : m_delayQueue)
    {
        nlohmann::json obj;
        obj["time"] = item.time;
        obj["LoadIndex"] = item.LoadIndex;

        if (item.tween)
        {
            auto go = item.tween->GetGameObject();
            if (go)
            {
                std::string guid = go->GetGuid().ToString();
                obj["tween"] = guid;

                int occurrence = 0;
                for (auto& t : tweens)
                {
                    if (t == item.tween) break;
                    auto tGo = t->GetGameObject();
                    if (tGo && tGo->GetGuid().ToString() == guid)
                    {
                        ++occurrence;
                    }
                }
                obj["tweenOccurrence"] = occurrence;
            }
        }
        arr.push_back(obj);
    }
    outJson["DelayQueue"] = arr;
}

void KdTweenController::PlayAll()
{
    RegisterDelayItems();

    faze = 1;
    m_play = true;

    PlayFazeAll(faze);
}

void KdTweenController::PauseAll()
{
    auto game = GetGameObject();
    if (!game) return;

    std::vector<std::shared_ptr<KdTweenComponent>> tweens;
    if (m_includeChildren)
        game->GetComponentsInChildren<KdTweenComponent>(tweens);
    else
        game->GetComponents<KdTweenComponent>(tweens);

    for (auto& t : tweens)
    {
        t->Pause();
    }
    m_play = false;
}

void KdTweenController::StopAll()
{
    auto game = GetGameObject();
    if (!game) return;

    std::vector<std::shared_ptr<KdTweenComponent>> tweens;
    if (m_includeChildren)
        game->GetComponentsInChildren<KdTweenComponent>(tweens);
    else
        game->GetComponents<KdTweenComponent>(tweens);

    for (auto& t : tweens)
    {
        t->Stop();
    }
    m_play = false;
}

void KdTweenController::RegisterDelayItems()
{
    std::vector<std::shared_ptr<KdTweenComponent>> tweens;
    m_timer = 0.0f;

    auto game = GetGameObject();
    if (!game) return;

    if (m_includeChildren)
        game->GetComponentsInChildren<KdTweenComponent>(tweens);
    else
        game->GetComponents<KdTweenComponent>(tweens);

    float delay = 0.2f;

    std::vector<DelayItem> oldQueue = m_delayQueue;
    m_delayQueue.clear();

    for (auto& t : tweens)
    {
        auto it = std::find_if(oldQueue.begin(), oldQueue.end(),
            [&](const DelayItem& item) { return item.tween == t; });

        if (it != oldQueue.end())
        {
            m_delayQueue.push_back(*it);
        }
        else
        {
            DelayItem item;
            item.LoadIndex = 1;
            item.isPlay = false;
            item.time = delay;
            item.tween = t;
            m_delayQueue.push_back(item);
        }
    }
}

std::shared_ptr<KdTweenComponent> KdTweenController::FindTweenByGuid(const std::string& guid, int occurrence)
{
    auto game = GetGameObject();
    if (!game) return nullptr;

    std::vector<std::shared_ptr<KdTweenComponent>> tweens;
    if (m_includeChildren)
        game->GetComponentsInChildren<KdTweenComponent>(tweens);
    else
        game->GetComponents<KdTweenComponent>(tweens);

    int count = 0;
    for (auto& t : tweens)
    {
        auto go = t->GetGameObject();
        if (go && go->GetGuid().ToString() == guid)
        {
            if (count == occurrence)
            {
                return t;
            }
            ++count;
        }
    }
    return nullptr;
}

void KdTweenController::CheckFazeEnd()
{
    bool allEnd = true;

    for (auto& item : m_delayQueue)
    {
        if (fazeMax < item.LoadIndex) fazeMax = item.LoadIndex;

        if (item.LoadIndex == faze)
        {
            if (!item.tween || !item.tween->IsEnd())
            {
                allEnd = false;
                break;
            }
        }
    }

    if (!allEnd) return;

    if (fazeMax > faze)
    {
        ++faze;
        PlayFaze(faze);
    }
    else
    {
        if (m_loop)
        {
            StopFaze(faze);
            faze = 1;
            PlayFaze(faze);
            return;
        }
        m_play = false;
        m_end = true;

        if (m_destroy)
        {
            if (auto game = GetGameObject())
            {
                game->Destroy();
            }
        }
    }
}

void KdTweenController::PlayFazeAll(int faze)
{
    if (!m_play) return;

    m_timer = 0.0f;

    for (auto& item : m_delayQueue)
    {
        if (item.LoadIndex == faze)
        {
            item.isPlay = false;
        }
    }
}

void KdTweenController::PlayFaze(int faze)
{
    for (auto& item : m_delayQueue)
    {
        if (item.LoadIndex != faze) continue;
        if (item.tween)
        {
            item.tween->Play();
        }
    }
}

void KdTweenController::PauseFaze(int faze)
{
    for (auto& item : m_delayQueue)
    {
        if (item.LoadIndex != faze) continue;
        if (item.tween)
        {
            item.tween->Pause();
        }
    }
}

void KdTweenController::StopFaze(int faze)
{
    for (auto& item : m_delayQueue)
    {
        if (item.LoadIndex != faze) continue;
        if (item.tween)
        {
            item.tween->Stop();
        }
    }
}

void KdTweenController::EndFaze(int faze)
{
    for (auto& item : m_delayQueue)
    {
        if (item.LoadIndex != faze) continue;
        if (item.tween)
        {
            item.tween->End();
        }
    }
}

void KdTweenController::PlayFazeDelay()
{
    m_timer += KdTime::GetInstance().GetDeltaTime();

    for (auto& item : m_delayQueue)
    {
        if (item.LoadIndex != faze) continue;
        if (!item.tween) continue;

        if (!item.isPlay)
        {
            if (m_timer >= item.time)
            {
                item.isPlay = true;
                item.tween->Play();
            }
        }
        else
        {
            item.tween->RePlay();
        }
    }
}

//--------------------------------------------------------
// KdColorTween
//--------------------------------------------------------
void KdColorTween::Awake()
{
    KdTweenComponent::Awake();
}

void KdColorTween::Start()
{
    KdTweenComponent::Start();
    if (auto game = GetGameObject())
    {
        auto target = game->GetComponent<ITweenMaterialTarget>();
        if (target)
        {
            auto mats = target->GetTweenMaterials();
            if (!mats.empty())
            {
                m_targetMaterial = mats[0];
            }
            m_targetColorName = target->GetBaseColorName();
            m_targetPassIdx = target->GetUsePassIdx();
        }
    }
}

void KdColorTween::Update()
{
    KdTweenComponent::Update();

    if (m_lifespan <= 0.0f) return;
    float par = m_progress / m_lifespan;

    float p = KdEase::Ease(ColorEaseType, par);
    m_currentColor = Math::Color::Lerp(m_startColor, m_endColor, p);

    auto mat = m_targetMaterial.lock();
    if (mat)
    {
        mat->SetValue(m_targetPassIdx, m_targetColorName.c_str(), m_currentColor);
    }
}

void KdColorTween::Editor_ImGui()
{
    KdTweenComponent::Editor_ImGui();

    ImGui::ColorEdit4(u8"Start Color", &m_startColor.x);
    ImGui::ColorEdit4(u8"End Color", &m_endColor.x);
    DrawEaseTypeCombo(u8"Ease Type##Color", ColorEaseType);

    ImGui::Spacing();
    auto current = m_currentColor;
    ImGui::ColorEdit4(u8"Current Color", &current.x);
    ImGui::Spacing();

    if (ImGui::TreeNodeEx(u8"TargetSet", ImGuiTreeNodeFlags_DefaultOpen))
    {
        char buf[256];
        strcpy_s(buf, sizeof(buf), m_targetColorName.c_str());
        if (ImGui::InputText(u8"どの変数に値を渡すか", buf, sizeof(buf)))
        {
            m_targetColorName = buf;
        }
        ImGui::InputInt(u8"どのパスに値を渡すか", &m_targetPassIdx);
        ImGui::TreePop();
    }
}

void KdColorTween::Deserialize(const nlohmann::json& jsonData)
{
    KdTweenComponent::Deserialize(jsonData);

    if (jsonData.contains("m_startColor"))
    {
        auto a = jsonData["m_startColor"];
        m_startColor = { a[0], a[1], a[2], a[3] };
    }
    if (jsonData.contains("m_endColor"))
    {
        auto a = jsonData["m_endColor"];
        m_endColor = { a[0], a[1], a[2], a[3] };
    }
    if (jsonData.contains("ColorEaseType"))
    {
        ColorEaseType = static_cast<KdEase::EaseType>(jsonData["ColorEaseType"].get<int>());
    }
}

void KdColorTween::Serialize(nlohmann::json& outJson) const
{
    KdTweenComponent::Serialize(outJson);

    outJson["m_startColor"] = { m_startColor.x, m_startColor.y, m_startColor.z, m_startColor.w };
    outJson["m_endColor"] = { m_endColor.x,   m_endColor.y,   m_endColor.z,   m_endColor.w };
    outJson["ColorEaseType"] = static_cast<int>(ColorEaseType);
}
