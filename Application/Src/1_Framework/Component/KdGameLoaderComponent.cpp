// KdGameLoader.cpp
#include "KdGameLoaderComponent.h"
#include "KdFramework.h"
SetClassAssembly(KdGameLoaderComponent, "Component");

void KdGameLoaderComponent::Start()
{
    m_future = KdThreadPool::GetInstance().Enqueue([this]() {
        LoadAll();
        });
}

void KdGameLoaderComponent::Update()
{
    if (m_done)
    {
        KdFramework::GetInstance().SceneTransitionReservation("GameScene");
        return;
    }
}

bool KdGameLoaderComponent::CheckVoxelizerAllDone()
{
    auto scene = KdFramework::GetInstance().GetScene();
    if (!scene) return false;

    for (auto& obj : scene->GetCollectedObjects())
    {
        auto vox = obj->GetComponent<KdVoxelizerComponent>();
        if (vox && !vox->IsVoxelizeDone())
        {
            return false; // まだ終わってない
        }
    }
    return true;
}

void KdGameLoaderComponent::LoadAll()
{
    // ① PBFロード
    m_progress = 0.1f;

    // ② 建物生成
    m_progress = 0.4f;

    // ③ Voxelizer（各オブジェクトが自動で開始している前提）
    m_progress = 0.7f;

    // ★★★ ここが重要：全Voxelizer完了待ち ★★★
    while (!CheckVoxelizerAllDone())
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    // ④ 完了
    m_progress = 1.0f;
    m_done = true;
}
