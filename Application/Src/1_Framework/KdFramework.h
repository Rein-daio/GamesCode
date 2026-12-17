#pragma once

#include "CoreSystem.h"

// ImGui
#define IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_PLACEMENT_NEW

#include "imgui/imgui.h"

#include "imgui/imgui_internal.h"

#include "imgui/imgui_impl_win32.h"
#include "imgui/imgui_impl_dx11.h"
#include "imgui/imgui_stdlib.h"

#include "imgui/ImGuizmo.h"



// 
#include "KdTime.h"
#include "KdInput.h"

// GameObject、コンポーネント
#include "KdGameObject.h"
#include "KdScene.h"
#include "Component/KdComponent.h"
#include "Component/KdTransformComponent.h"
#include "Component/KdModelRendererComponent.h"
#include "Component/KdCameraComponent.h"
#include "Component/KdLightComponent.h"
#include "Component/KdScriptComponent.h"
#include "Component/KdAnimationComponent.h"
#include "Component/KdColliderComponent.h"
#include "Component/KdBreakableComponent.h"
#include "Component/KdVoxelizerComponent.h"
#include "Component/KdVoxelAttractComponent.h"
#include "Component/KdSoundComponent.h"
#include "Component/KdExplodePieceComponent.h"


#include "Component/UI/KdSpriteImage.h"
#include "Component/UI/KdTextComponent.h"

// ログ出力
#include "./Editor/KdEditorData.h"
#include "KdDebugDrawer.h"

// 描画関連
#include "KdScreenData.h"
#include "KdRenderSettings.h"

// 判定反応用
#include "KdReceiver.h"

// 
#include "../2_CoreSystem/ResourceManager/KdRefAsset.h"

#include"KdSound.h"

#include"KdTween.h"

#include "1_Framework/KdGameSettings.h"


//=========================================================
// 
// KD Framework
// 
//=========================================================
class KdFramework
{
public:

	// シーン取得
	std::shared_ptr<KdScene> GetScene() { return m_scene; }

	// シーン変更
	void ChangeScene(const std::shared_ptr<KdScene>& scene)
	{

		m_scene = scene;
		
	}
	//void SetObjectToScene()
	//{
	//	if (!m_scene) return;

	//	auto newRoot = m_scene->GetRootObject(); // ★ 要: KdSceneにこのgetterがあるか確認
	//	if (!newRoot) return;

	//	for (auto& obj : m_persistentObjects)
	//	{
	//		if (!obj) continue;

	//		// ★ 新しいシーンのルートの子として付け替える
	//		obj->SetParent(newRoot, false);
	//	}

	//	// ★ 親子構造が変わったので、検索用マップを作り直す
	//	m_scene->UpdateObjectMap();
	//}
	
	void Initialize(void* hWnd);
	~KdFramework();

//	void Release();

	void Update();

	// リサイズ
	void Resize(int w, int h);
	const std::vector<KdCameraComponent*>& GetCameraComponent() const
	{
		return m_renderingData.m_cameras;
	}
	void SceneTransitionReservation(const std::string& guid)
	{
		m_next = guid;
	}
	// ウィンドウマウス座標を1920x1080のゲーム画面座標系に変換する
	KdVector2 GetGameMousePos();

private:
	std::string m_next = "";


public:

	//==================================
	// レンダリング用のデータ
	//==================================
	class RenderingData
	{
	public:

		// 現在の描画先画面への参照
		std::shared_ptr<KdScreenData>		m_currentScreenData;

		// カメラComponent収集用
		std::vector<KdCameraComponent*>		m_cameras;
		// ライトComponent収集用
		std::vector<KdLightComponent*>		m_lights;

		// 最終画像
		std::shared_ptr<KdRenderTexture>	m_resultTex;

		void Initialize()
		{
			m_resultTex = std::make_shared<KdRenderTexture>();
			m_resultTex->CreateRenderTexture(D3D.GetWidth(), D3D.GetHeight(), DXGI_FORMAT_R8G8B8A8_UNORM, 1, nullptr, DXGI_FORMAT_UNKNOWN);
		}

		void ResetFrameData()
		{
			m_cameras.clear();
			m_lights.clear();
			m_currentScreenData = nullptr;
		}
	};


	// レンダリングデータ
	RenderingData		m_renderingData;

	KdCameraComponent* FindCamera()
	{
		const auto& cameras = m_renderingData.m_cameras;
		if (cameras.empty()) return nullptr;

		// 1. PlayerCamera を探す
		for (auto* cam : cameras)
		{
			if (cam->GetGameObject() && cam->GetGameObject()->GetName() == "PlayerCamera")
			{
				return cam;
			}
		}

		// 2. なければ最初のカメラを返す
		return cameras[0];

		return nullptr;
	}
	/*void AddPersistentObject(const std::shared_ptr<KdGameObject>& obj)
	{
		for (const auto& l : m_persistentObjects)
		{
			if (obj==l) { return; }
		}
		m_persistentObjects.push_back(obj);
	}

	const std::vector<std::shared_ptr<KdGameObject>>& GetPersistentObjects() const
	{
		return m_persistentObjects;
	}*/

private:

	// シーン
	std::shared_ptr<KdScene>		m_scene;
	/*std::vector<std::shared_ptr<KdGameObject>> m_persistentObjects;*/
	// FPS表示用
	HWND	m_windowHandle = nullptr;
	float	m_fpsTimer = 0;
	int		m_frameCount = 0;
	// シーン切り替え後のReStart実行待ち
	bool m_needRestart = false;

//-------------------------------
// シングルトン
//-------------------------------
private:

	static KdFramework* s_instance;

	KdFramework() {
	}

public:
	static void CreateInstance()
	{
		if (s_instance != nullptr)return;
		s_instance = new KdFramework();
	}
	static void DeleteInstance()
	{
		if (s_instance == nullptr)return;
		delete s_instance;
	}
	static KdFramework& GetInstance() {
		return *s_instance;
	}
	static bool HasInstance() {
		return s_instance != nullptr;
	}
};
class ThreadPool {
public:
	ThreadPool(size_t threads = std::thread::hardware_concurrency()) {
		for (size_t i = 0; i < threads; i++) {
			workers.emplace_back([this] {
				while (true) {
					std::function<void()> task;

					{   // ロック
						std::unique_lock<std::mutex> lock(this->queueMutex);
						this->condition.wait(lock, [this] {
							return this->stop || !this->tasks.empty();
							});
						if (this->stop && this->tasks.empty()) return;
						task = std::move(this->tasks.front());
						this->tasks.pop();
					}

					task();
				}
				});
		}
	}

	template<class F>
	auto enqueue(F&& f) -> std::future<decltype(f())> {
		using RetType = decltype(f());
		auto task = std::make_shared<std::packaged_task<RetType()>>(std::forward<F>(f));

		{
			std::unique_lock<std::mutex> lock(queueMutex);
			tasks.emplace([task]() { (*task)(); });
		}

		condition.notify_one();
		return task->get_future();
	}

	~ThreadPool() {
		{
			std::unique_lock<std::mutex> lock(queueMutex);
			stop = true;
		}
		condition.notify_all();
		for (auto& w : workers) w.join();
	}

private:
	std::vector<std::thread> workers;
	std::queue<std::function<void()>> tasks;

	std::mutex queueMutex;
	std::condition_variable condition;
	bool stop = false;
	
};
class KdThreadPool {
public:
	static KdThreadPool& GetInstance() {
		static KdThreadPool instance;
		return instance;
	}

	template<class F>
	auto Enqueue(F&& f) -> std::future<decltype(f())> {
		using Ret = decltype(f());

		auto task = std::make_shared<std::packaged_task<Ret()>>(std::forward<F>(f));

		{
			std::unique_lock<std::mutex> lock(m_mutex);
			m_tasks.emplace([task]() { (*task)(); });
		}

		m_cv.notify_one();
		return task->get_future();
	}

private:
	KdThreadPool(size_t threads = std::thread::hardware_concurrency()) {
		for (size_t i = 0; i < threads; i++) {
			m_workers.emplace_back([this]() {
				while (true) {
					std::function<void()> job;

					{
						std::unique_lock<std::mutex> lock(m_mutex);
						m_cv.wait(lock, [this]() {
							return m_stop || !m_tasks.empty();
							});

						if (m_stop && m_tasks.empty()) return;

						job = std::move(m_tasks.front());
						m_tasks.pop();
					}

					job();
				}
				});
		}
	}

	~KdThreadPool() {
		{
			std::unique_lock<std::mutex> lock(m_mutex);
			m_stop = true;
		}
		m_cv.notify_all();
		for (auto& w : m_workers) w.join();
	}

	std::vector<std::thread> m_workers;
	std::queue<std::function<void()>> m_tasks;

	std::mutex m_mutex;
	std::condition_variable m_cv;
	bool m_stop = false;
	
};


#include "Component/KdRefComponent.h"