#include "KdExplodePieceComponent.h"
#include "KdGameObject.h"
#include "Component/KdTransformComponent.h"
#include"1_Framework/KdFramework.h"
#include"1_Framework/Component/KdComponent.h"
#include"0_App/Scripts/System/MapSystem.h"
#include"0_App/Scripts/System/VoxelManager.h"
void KdExplodePieceComponent::Start()
{
    auto scene = KdFramework::GetInstance().GetScene();
    if (!scene) return;

    // 破片1個ごとに Find を3回走らせると、破壊時に数百個×全シーン探索になり FPS が落ちる。
    // 同じシーン内では結果を共有キャッシュから取り出す。
    struct SharedRefs
    {
        std::weak_ptr<KdScene> scene;
        KdGameObject* map = nullptr;
        KdGameObject* player = nullptr;
        float bottomY = -1000.0f;
        KdVector2 mapX = { -1000.0f, 1000.0f };
        KdVector2 mapZ = { -1000.0f, 1000.0f };
        std::weak_ptr<VoxelManager> voxelManager;
        bool valid = false;
    };
    static SharedRefs s_refs;
    const bool sameScene = s_refs.valid && !s_refs.scene.owner_before(scene) && !scene.owner_before(s_refs.scene);
    if (sameScene)
    {
        if (auto vm = s_refs.voxelManager.lock())
        {
            m_mapModel = s_refs.map;
            m_player = s_refs.player;
            m_mapBottomY = s_refs.bottomY;
            m_mapX = s_refs.mapX;
            m_mapZ = s_refs.mapZ;
            m_voxelManager = vm;
            return;
        }
    }

    m_mapModel = scene->Find("Map");

    
        if (auto mapSysObj = m_mapModel)
        {
            auto mapSys = mapSysObj->GetComponent<MapSystem>();

            if (mapSys)
            {
                m_mapBottomY = mapSys->GetBottomY()+25.0f;
				m_mapX = mapSys->GetMapX();
				m_mapZ = mapSys->GetMapZ();
            }
        }
		m_player = scene->Find("Player");
        {
            auto voxelManagerObj = scene->Find("VoxelManager");
            if (voxelManagerObj)
            {
                m_voxelManager = voxelManagerObj->GetComponent<VoxelManager>();
            }
            else
            {
                m_voxelManager = nullptr;
            }
        }

    // 必要な参照が全部そろった時だけキャッシュ（未準備の状態を固定しない）
    if (m_mapModel && m_player && m_voxelManager && m_mapBottomY > -999.0f)
    {
        s_refs.scene = scene;
        s_refs.map = m_mapModel;
        s_refs.player = m_player;
        s_refs.bottomY = m_mapBottomY;
        s_refs.mapX = m_mapX;
        s_refs.mapZ = m_mapZ;
        s_refs.voxelManager = m_voxelManager;
        s_refs.valid = true;
    }
}
void KdExplodePieceComponent::Update()
{
    auto owner = GetGameObject();
    if (!owner) return;
    float dt = KdTime::GetInstance().GetDeltaTime();
    auto trans = owner->GetTransform();
    if (!trans) return;
    KdMatrix newRot = trans->GetWorldMatrix();
    const KdMatrix currentRot = trans->GetWorldMatrix();
    if (!GetGameObject()->GetComponent<KdVoxelAttractComponent>())
   /* {
        if (auto anim=voxel->GetAnim())
        {
            if(!anim->IsStarted("Suck"))
            {
                const KdMatrix currentRot = trans->GetWorldMatrix();
                float rx = KdRandom::GetFloat(-180.0f, 180.0f);
                KdMatrix rotX = KdMatrix::CreateRotationX(90);
                KdMatrix rotY = KdMatrix::CreateRotationY(rx);
                KdMatrix rotZ = KdMatrix::CreateRotationZ(0);
                KdMatrix deltaRot = rotZ * rotY * rotX;
                KdMatrix newRot = deltaRot * currentRot * dt;
                trans->SetRotation(newRot.GetRotation());
            }
        }
       
    }
    else*/
    {
     
        if (m_angularVelocity.LengthSquared() > 0.0001f)
        {
            // Angular velocity is expressed in degrees per second.
            const KdMatrix rotX = KdMatrix::CreateRotationX(m_angularVelocity.x * dt /** KdDeg2Rad*/);
            const KdMatrix rotY = KdMatrix::CreateRotationY(m_angularVelocity.y * dt /** KdDeg2Rad*/);
            const KdMatrix rotZ = KdMatrix::CreateRotationZ(m_angularVelocity.z * dt /** KdDeg2Rad*/);
            newRot = rotZ * rotY * rotX * currentRot;
        }
    }
 
    auto attract = GetGameObject()->GetComponent<KdVoxelAttractComponent>();
    if (attract &&attract->GetTarget())
    {
        return;
    }

    // --- 重力 ---
    
    {
        m_velocity.y -= 39.8f * dt;
    }
   
    // --- 位置更新 ---
    KdVector3 pos = trans->GetPosition();
    KdVector3 scale= trans->GetScale();
    pos += m_velocity * dt;
    if (pos.x<m_mapX.x || pos.x > m_mapX.y)
    {
       /* pos.x *= 0.8f;*/
        m_velocity.x *= -0.99f;
           
    }
    if (pos.z<m_mapZ.x || pos.z > m_mapZ.y)
    {
        ///*pos.z *= 0.8f;*/
		m_velocity.z *= -0.99f;
    }
    if (pos.y < m_mapBottomY+((scale.x+scale.y+scale.z)/3)*2.0f)
    {
        pos.y = m_mapBottomY + ((scale.x + scale.y + scale.z) / 3) * 2.0f;

        // 反発なし
        m_velocity.y *= -0.75f;

        // 滑り摩擦
        m_velocity.x *= 0.92f;
        m_velocity.z *= 0.92f;

        // 回転摩擦
        m_angularVelocity.x *= 0.90f;
        m_angularVelocity.y *= 0.90f;
        m_angularVelocity.z *= 0.90f;

        if (fabs(m_velocity.x) < 0.01f) m_velocity.x = 0;
        if (fabs(m_velocity.z) < 0.01f) m_velocity.z = 0;
        if (m_angularVelocity.LengthSquared() < 0.0001f) m_angularVelocity = {};
    }
    trans->SetPosition(pos);
    
    if (m_angularVelocity.LengthSquared() > 0.0001f)
    {
        trans->SetRotation(newRot.GetRotation());
    }
    // --- 寿命 ---
    m_lifeTime -= dt;
    if (m_lifeTime <= 0.0f)
    {
        if (m_voxelManager)
        {
            m_voxelManager->ReleaseVoxel(owner);
        }
        else
        {
            owner->Destroy(); // 返却先が無いまま残り続けないように片付ける
        }
       
        return;
    }
}

void KdExplodePieceComponent::LateUpdate()
{
    auto obj = GetGameObject();
    if (!obj) return;

    auto col = obj->GetComponent<KdColliderComponent>();
    if (!col) return;

    if (m_isVisualEffect)
    {
        col->SetEnable(false);
        return;
    }

    auto attract = obj->GetComponent<KdVoxelAttractComponent>();
    if (attract)
    {
        col->SetEnable(false);
        return;
    }

    if (!m_player) return;

    const KdVector3 myPos = obj->GetTransform()->GetPosition();
    const KdVector3 playerPos = m_player->GetTransform()->GetPosition();

    // XZ平面のみ
    float dx = myPos.x - playerPos.x;
    float dz = myPos.z - playerPos.z;

    float distSq = dx * dx + dz * dz;

    float EnableRange = m_SuckPos;
    float DisableRange = m_SuckPos+10.0f;

    float enableSq = EnableRange * EnableRange;
    float disableSq = DisableRange * DisableRange;

    bool isEnable = col->IsEnable(); // エンジン側に存在するなら

    if (!isEnable)
    {
        // OFF → ON
        if (distSq <= enableSq)
        {
            col->SetEnable(true);
        }
    }
    else
    {
        // ON → OFF
        if (distSq >= disableSq)
        {
            col->SetEnable(false);
        }
    }
}
