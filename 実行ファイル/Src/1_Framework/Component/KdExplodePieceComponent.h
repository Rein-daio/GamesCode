#pragma once
#include "Component/KdScriptComponent.h"
class KdVoxelizerComponent;
class VoxelManager;
class KdExplodePieceComponent : public KdComponent
{
public:
    KdVector3 m_velocity = {};
    KdVector3 m_angularVelocity = {};
    float     m_lifeTime = 5.0f;
    bool      m_isVisualEffect = false;
    float m_angularJitterStrength = 15.0f; // 好みに応じて調整
    float m_SuckPos = 192.0f; // 好みに応じて調整
    virtual void Start()override;
    virtual void Update() override;
    virtual void LateUpdate() override;
    //virtual void HeavyUpdate() override;
    void RandomUnitVector(KdVector3 dir) { m_velocity = dir; }
    KdGameObject* m_mapModel = nullptr;
    KdGameObject* m_player = nullptr;
    float m_mapBottomY = -1000.0f;
    KdVector2 m_mapX = { -1000.0f, 1000.0f };
    KdVector2 m_mapZ = { -1000.0f, 1000.0f };
    float m_rotSpeed = 1.0f;
    KdVoxelizerComponent* m_voxelizer = nullptr; // ★ 追加：生成元への参照(マテリアル返却用)
    int m_paletteIndex = -1; // ★ 変更：色そのものではなく、使ったパレット番号を覚えておく
    std::shared_ptr<VoxelManager> m_voxelManager;

};

