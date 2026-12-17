#include "KdRigidBodyComponent.h"
#include "KdCollider2DComponent.h"
#include "KdTransformComponent.h"
#include "../KdGameObject.h"
#include "imgui/imgui.h"

SetClassAssembly(KdRigidBodyComponent, "Component/Math");

void KdRigidBodyComponent::LateUpdate()
{
    auto owner = GetGameObject();
    if (!m_enable || !owner) return;
    auto transform = owner->GetTransform();
    if (!transform) return;

    // Resolve each collider using the position corrected by previous colliders.
    // This also supports multiple colliders without adding identical pushes twice.
    for (const auto& component : owner->GetComponentList())
    {
        if (!component || !component->IsEnable()) continue;
        KdVector3 push = {};
        if (auto collider = std::dynamic_pointer_cast<KdCollider2DComponent>(component))
        {
            if (collider->HitCheck(m_collisionMask)) push = collider->GetPushBack();
        }
        else if (auto collider = std::dynamic_pointer_cast<KdColliderComponent>(component))
        {
            if (collider->HitCheck(m_collisionMask)) push = collider->GetPushBack();
        }
        if (push.LengthSquared() > 0)
        {
            // Collision results are in world space; SetPosition handles parents.
            transform->SetPosition(transform->GetPosition() + push);
        }
    }
}

void KdRigidBodyComponent::Editor_ImGui()
{
    KdComponent::Editor_ImGui();
    if (ImGui::TreeNode("Collision Mask"))
    {
        auto toggle = [&](const char* label, UINT tag)
        {
            bool enabled = (m_collisionMask & tag) != 0;
            if (ImGui::Checkbox(label, &enabled))
            {
                if (enabled) m_collisionMask |= tag;
                else m_collisionMask &= ~tag;
            }
        };
        toggle("Character", CollisionTags::Character);
        toggle("StageObject", CollisionTags::StageObject);
        if (ImGui::Button("All")) m_collisionMask = CollisionTags::All;
        ImGui::SameLine();
        if (ImGui::Button("None")) m_collisionMask = 0;
        ImGui::TreePop();
    }
}

void KdRigidBodyComponent::Deserialize(const nlohmann::json& json)
{
    KdComponent::Deserialize(json);
    m_collisionMask = CollisionTags::All;
    KdJsonUtility::GetValue(json, "CollisionMask", &m_collisionMask);
}

void KdRigidBodyComponent::Serialize(nlohmann::json& json) const
{
    KdComponent::Serialize(json);
    json["CollisionMask"] = m_collisionMask;
}
