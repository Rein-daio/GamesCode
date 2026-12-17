// KdGameLoader.h
#pragma once
#include "KdGameObject.h"
#include "KdFramework.h"
class KdGameLoaderComponent : public KdComponent
{
public:
    void Start()override;
    void Update()override;

    float GetProgress() const { return m_progress; }
    bool CheckVoxelizerAllDone();
    
private:
    std::future<void> m_future;
    std::atomic<bool> m_done = false;
    std::atomic<float> m_progress = 0.0f;

    void LoadAll();  // ”ñ“¯Šú‚ÅÀs‚³‚ê‚é
};
