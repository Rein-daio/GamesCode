#pragma once

#include "Component/KdScriptComponent.h"
#include <vector>
#include <memory>

class MapSystem;

class RandSuckObj : public KdScriptComponent
{
public:

    RandSuckObj() = default;
    ~RandSuckObj() override = default;

    void Awake() override;
    void Start() override;
    void Update() override;
    void LateUpdate() override;
    void HeavyUpdate() override;

    void Editor_ImGui() override;
    void Deserialize(const nlohmann::json& jsonData) override;
    void Serialize(nlohmann::json& outJson) const override;
    void PostDeserialize() override;

private:

    std::vector<int> CollectValidPrefabIndices() const;

    KdVector3 CalcSpawnPosition(
        const MapSystem* mapSystem,
        const KdVector3& rootPosition,
        int spawnIndex
    ) const;

    void ApplyEmissiveColor(
        const std::shared_ptr<KdGameObject>& object
    ) const;

    /// <summary>
    /// 地面へ配置
    /// true : 次フレームも再試行
    /// false : 配置完了
    /// </summary>
    bool PlaceOnGround(
        const std::shared_ptr<KdGameObject>& object
    ) const;

private:

    int m_spawnCount = 100;

    static constexpr int kGroundCheckPerFrame = 5;

    static constexpr float kDefaultPlaceRadius = 100.0f;
    static constexpr float kDefaultRayStartHeight = 300.0f;
    static constexpr float kDefaultRayExtraRange = 50.0f;

    static constexpr float kGroundTolerance = 1.0f;

private:

    KdRefGameObject m_mapModel;

    std::vector<KdRefPrefab> m_randPrefabs;

    float m_placeRadius = kDefaultPlaceRadius;
    float m_rayStartHeight = kDefaultRayStartHeight;
    float m_rayExtraRange = kDefaultRayExtraRange;

    std::vector<std::shared_ptr<KdGameObject>> m_pendingGroundObjects;
};