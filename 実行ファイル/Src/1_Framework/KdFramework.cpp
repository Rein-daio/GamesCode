#include "KdFramework.h"
#include "KdPerfProbe.h"
#include "KdFrameGovernor.h"
#include "KdGameSettingsMenu.h"

#include "Editor/KdEditorData.h"

KdFramework* KdFramework::s_instance = nullptr;

void KdFramework::Initialize(void* hWnd)
{
	m_windowHandle = (HWND)hWnd;
#ifdef _EDITOR_MODE_
	//===================================================================
	// imgui初期化
	//===================================================================
	// Setup Dear ImGui context
	IMGUI_CHECKVERSION();
	ImGui::CreateContext();

	// Setup Dear ImGui style
	//ImGui::StyleColorsDark();
	ImGui::StyleColorsClassic();

	// Setup Platform/Renderer bindings
	ImGui_ImplWin32_Init(hWnd);
	ImGui_ImplDX11_Init(D3D.GetDev().Get(), D3D.GetDevContext().Get());

	#include "imgui/ja_glyph_ranges.h"
	ImGuiIO& io = ImGui::GetIO();
	ImFontConfig config;
	config.MergeMode = true;
	io.Fonts->AddFontDefault();
	// 日本語対応
	io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\msgothic.ttc", 13.0f, &config, glyphRangesJapanese);

	// ImGuiウィンドウのフロートに対応
	io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
	// ImGuiのドッキング有効
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
#endif


	//===================================================================
	// 
	// アセットローダーの設定
	// 
	//===================================================================

	// テクスチャロード処理
	KdResourceManager::GetInstance().RegisterAssetLoadFunction(
		"Texture",
		[](const std::string& filename) -> std::shared_ptr<KdObject>
		{
			auto tex = std::make_shared<KdTexture>();
			if (tex->Load(filename) == false)return nullptr;
			return tex;
		}
	);

	// 3Dモデルロード処理
	KdResourceManager::GetInstance().RegisterAssetLoadFunction(
		"Model",
		[](const std::string& filename) -> std::shared_ptr<KdObject>
		{
			auto model = std::make_shared<KdModel>();
			if (model->Load(filename) == false)return nullptr;
			return model;
		}
	);

	// アニメーションデータロード処理
	KdResourceManager::GetInstance().RegisterAssetLoadFunction(
		"Animation",
		[](const std::string& filename) -> std::shared_ptr<KdObject>
		{
			auto anim = std::make_shared<KdAnimation>();
			if (anim->Load(filename) == false)return nullptr;
			return anim;
		}
	);

	// フォントデータロード処理
	KdResourceManager::GetInstance().RegisterAssetLoadFunction(
		"Font",
		[](const std::string& filename) -> std::shared_ptr<KdObject>
		{
			auto font = std::make_shared<KdFont>();
			if (font->Load(filename) == false)return nullptr;
			return font;
		}
	);
	// サウンドデータロード処理
	KdResourceManager::GetInstance().RegisterAssetLoadFunction(
		"Sound",
		[](const std::string& filename) -> std::shared_ptr<KdObject>
		{
			auto sound = std::make_shared<KdSound>();
			if (sound->Load(filename) == false)return nullptr;
			return sound;
		}
	);
	//===================================================================
	// 
	// アセットマネージャ
	// 
	//===================================================================
	KdAssetManager::GetInstance().Initialize();
	KdAssetManager::GetInstance().CreateMetaFileForAllAssets(); // 初回Metaファイル作成
	KdAssetManager::GetInstance().CreateRuntimeData(); // 実行時データ作成
	KdAudioManager::GetInstance().Init();
	//===================================================================

	// シーン作成
	m_scene = std::make_shared<KdScene>();
	m_scene->Initialize();

	// レンダリングデータ初期化
	m_renderingData.Initialize();
	//===================================================================


	// エディター関係の初期化 (非エディタ時でも設定読込とシーンロードのみ実行される)
	KdEditorData::GetInstance().Initialize();

	// 時間
	KdTime::GetInstance().Initialize();

	// 簡易ポリゴン
	KdPolygon::InitShader();

	// デバッグ描画初期化
	KdDebugDrawer::GetInstance().Initialize();
}

void KdFramework::Resize(int w, int h)
{
	// D3Dリサイズ
	D3D.Resize(w, h);

	// レンダリング用リソースの再作成
	m_renderingData.m_resultTex = std::make_shared<KdRenderTexture>();
	m_renderingData.m_resultTex->CreateRenderTexture(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, 1, nullptr, DXGI_FORMAT_UNKNOWN);

#ifdef _EDITOR_MODE_
	// エディターデータの解像度更新
	KdEditorData::GetInstance().m_ScreenW = (uint32_t)w;
	KdEditorData::GetInstance().m_screenH = (uint32_t)h;

	if (KdEditorData::GetInstance().m_screenData)
	{
		KdEditorData::GetInstance().m_screenData->Resize(w, h);
	}
#endif

	// 2D用正投影行列の更新 (固定の仮想解像度ベースにして、ウィンドウリサイズ時にクリップされずスケールするようにする)
	float virtualW = 1920.0f;
	float virtualH = 1080.0f;
	GRAPHICSDATA.m_cbPerUI->EditCB().mP = DirectX::XMMatrixOrthographicOffCenterLH(0.0f, virtualW, virtualH, 0.0f, 0.0f, 1.0f);
	GRAPHICSDATA.m_cbPerUI->EditCB().mScreenRes = { virtualW, virtualH };
	GRAPHICSDATA.m_cbPerUI->EditCB().mColor = { 1, 1, 1, 1 }; // デフォルト色
	GRAPHICSDATA.m_cbPerUI->WriteWorkData();
}

KdVector2 KdFramework::GetGameMousePos()
{
	float rawMouseX = 0.0f;
	float rawMouseY = 0.0f;
	// エディタモード時は ImGui のマウス座標を使用（m_gameViewPos と原点を完全一致させる）
	if (KdEditorData::GetInstance().m_editorMode)
	{
		ImVec2 mp = ImGui::GetMousePos();
		rawMouseX = mp.x;
		rawMouseY = mp.y;
	}
	else
	{
		// 通常ゲーム実行時は Windows クライアント座標を使用
		auto& input = KdInput::GetInstance();
		auto& mouseState = input.GetMouseState();
		rawMouseX = (float)mouseState.x;
		rawMouseY = (float)mouseState.y;
	}
	ImVec2 viewPos = KdEditorData::GetInstance().m_gameViewPos;
	ImVec2 viewSize = KdEditorData::GetInstance().m_gameViewSize;
	if (viewSize.x <= 0 || viewSize.y <= 0) return { rawMouseX, rawMouseY };
	// Game View 内の相対位置から 1920x1080 座標へ変換
	float gameX = (rawMouseX - viewPos.x) / viewSize.x * 1920.0f;
	float gameY = (rawMouseY - viewPos.y) / viewSize.y * 1080.0f;
	return { gameX, gameY };
}

KdFramework::~KdFramework()
{
	// エディター設定の保存 (非エディタ時でもLastSceneGuid保存のために必要)
	KdEditorData::GetInstance().SaveConfig();

#ifdef _EDITOR_MODE_
	// imgui解放
	ImGui_ImplDX11_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
#endif

}

void KdFramework::Update()
{
	//.sceneのファイルパス取得
	// .sceneのファイルパス取得
	if (m_next.empty() == false)
	{
		std::string scenePath =
			KdAssetManager::GetInstance().GetFilePathWithGuid(m_next);

		if (scenePath.empty() == false)
		{
			// 新しいシーンをファイルから読み込む
			m_scene->LoadFromFile(scenePath);

			// ReStart実行待ちにする
			m_needRestart = true;

			KdEditorData::GetInstance().m_logWindow.AddLog(
				u8"予約されたシーンを読み込みました:%s",
				scenePath.c_str()
			);
		}

		// 予約をクリア
		m_next = "";
	}

	//=====================================================
	// FPS計測と表示
	//=====================================================
	if (m_windowHandle)
	{
		m_fpsTimer += KdTime::GetInstance().GetDeltaTime();
		m_frameCount++;

		if (m_fpsTimer >= 0.5f)
		{
			float fps = (float)m_frameCount / m_fpsTimer;

			char title[256];
			sprintf_s(title, "MooRvsEartH | FPS: %.2f", fps);
			SetWindowTextA(m_windowHandle, title);

			m_fpsTimer = 0.0f;
			m_frameCount = 0;
		}
	}

	//=====================================================
	// 
	// 更新処理
	// 
	//=====================================================

	m_renderingData.ResetFrameData();

	m_scene->ResetFrameData();

	// 入力更新
	KdInput::GetInstance().Update();

	// エクスポートホットキー (Ctrl + F12)
	if (KdInput::GetInstance().GetKeyboardState().IsKeyDown(DirectX::Keyboard::Keys::LeftControl) ||
		KdInput::GetInstance().GetKeyboardState().IsKeyDown(DirectX::Keyboard::Keys::RightControl))
	{
		if (KdInput::GetInstance().GetKeyboardTracker().IsKeyPressed(DirectX::Keyboard::Keys::F12))
		{
			KdEditorData::GetInstance().ExportBuild();
		}
	}

	// デバッグ描画更新
	KdDebugDrawer::GetInstance().Update(KdTime::GetInstance().GetDeltaTime());

	// オーディオ処理
	KdAudioManager::GetInstance().Update();

#ifdef _EDITOR_MODE_
	// エディターの更新処理
	KdEditorData::GetInstance().Update();
#endif

	// ゲーム内設定画面（F2）。シーンの更新停止（ポーズ）の影響を受けないよう、ここで直接更新する
	KdGameSettingsMenu::Update();

	// 当たり判定リセット
	KdColliderManager::GetInstance().Begin();

	//+++++++++++++++++++++++++++
	// GameObject 更新処理
	//+++++++++++++++++++++++++++

	// 有効なGameObjectを収集する
	{ KD_PERF("[Frame] CollectGameObjects");
	m_scene->CollectGameObjects(); }

	//=====================================================
// シーン切り替え直後のReStart処理
//=====================================================
	if (m_needRestart)
	{
		// 収集済みの全GameObjectを取得
		const auto& objects = m_scene->GetCollectedObjects();

		for (const auto& obj : objects)
		{
			if (!obj) continue;

			// オブジェクトの全コンポーネントを取得
			const auto& components = obj->GetComponentList();

			for (const auto& comp : components)
			{
				if (!comp) continue;

				// シーン切り替え直後の処理
				comp->ReStart();
			}
		}

		// 1回実行したら解除
		m_needRestart = false;
	}
	// 収集したGameObjectのUpdateを実行する
	{ KD_PERF("[Frame] Scene.Update (全コンポーネント)");
	m_scene->Update(); }

	// 収集したGameObjectのLateUpdateを実行する
	{ KD_PERF("[Frame] Scene.LateUpdate (全コンポーネント)");
	m_scene->LateUpdate(); }

	//=====================================================
	// 
	// 描画処理
	// 
	//=====================================================

	//+++++++++++++++++++++++++++
	// ゲーム画面 カメラ単位の描画(一時テクスチャへ描画)
	//+++++++++++++++++++++++++++

	// 結果テクスチャをクリア
	m_renderingData.m_resultTex->Clear();

	// カメラループ
	for (KdCameraComponent* camera : m_renderingData.m_cameras)
	{
		// 描画先の設定
		m_renderingData.m_currentScreenData = camera->GetScreenData();

		// カメラをセット
		m_renderingData.m_currentScreenData->m_camera = camera;

		// 描画実行・結果テクスチャに出力
		{ KD_PERF("[Frame] Rendering (描画全体)");
		m_renderingData.m_currentScreenData->Rendering(m_scene->GetCollectedObjects(), m_renderingData.m_resultTex); }
	}

#ifdef _EDITOR_MODE_
	// ゲームモード
	if (KdEditorData::GetInstance().m_editorMode == false)
#endif
	{

		// 結果画像をバックバッファへ
		KdShaderManager::GetInstance().m_blitShader.Draw(m_renderingData.m_resultTex.get(), D3D.GetBackBuffer().get());
	}
#ifdef _EDITOR_MODE_
	// エディターモード
	else
	{
		//+++++++++++++++++++++++++++
		// エディター用 画面描画
		//+++++++++++++++++++++++++++
		// 描画先の設定
		m_renderingData.m_currentScreenData = KdEditorData::GetInstance().m_screenData;

		// カメラをセット
		m_renderingData.m_currentScreenData->m_camera = KdEditorData::GetInstance().m_editorCamera.get();

		// 描画実行・バックバッファに直接出力
		m_renderingData.m_currentScreenData->Rendering(m_scene->GetCollectedObjects(), D3D.GetBackBuffer());

		//※カメラのゲーム画面は別ウィンドウで表示
	}
#endif


#ifdef _EDITOR_MODE_
	//=====================================================
	// 
	// ImGui処理・描画
	// 
	//=====================================================

	// バックバッファを出力バッファにする
	D3D.SetRenderTargets({ D3D.GetBackBuffer().get() }, nullptr);

	//
	// ImGui更新・描画処理
	KdEditorData::GetInstance().UpdateImGui();

	ImGui::Render();
	ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

	// ImGuiウィンドウのフロート対応
	if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
	{
		ImGui::UpdatePlatformWindows();
		ImGui::RenderPlatformWindowsDefault();
	}

	//=====================================================
#endif

	D3D.SetRenderTargets({}, nullptr);

	// BackBuffer -> 画面表示
	{ KD_PERF("[Frame] Present");
	D3D.GetSwapChain()->Present(0, 0); }
	KdFrameGovernor::Update(); // フレーム時間を見て負荷を自動調整（目標60FPS）
	KdPerf::EndFrame();

	// 時間更新
	KdTime::GetInstance().Update();

	// 
	GRAPHICSDATA.m_cbSystem->EditCB().Time = KdTime::GetInstance().GetTime();
	GRAPHICSDATA.m_cbSystem->WriteWorkData();
}




