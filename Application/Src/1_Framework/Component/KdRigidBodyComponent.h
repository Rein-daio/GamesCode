#pragma once

#include "KdComponent.h"
#include "KdColliderComponent.h"

// Applies collider depenetration in LateUpdate, after collider registration.
// Attach once per GameObject. Movement itself remains controlled by scripts.
class KdRigidBodyComponent : public KdComponent
{
public:
    void LateUpdate() override;
    void Editor_ImGui() override;
    void Deserialize(const nlohmann::json& json) override;
    void Serialize(nlohmann::json& json) const override;

    void SetCollisionMask(UINT mask) { m_collisionMask = mask; }
    UINT GetCollisionMask() const { return m_collisionMask; }

private:
    UINT m_collisionMask = CollisionTags::All;
};
