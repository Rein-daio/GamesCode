#pragma once

#include "Component/KdModelRendererComponent.h"
#include <unordered_map>
#include "KdGameObject.h"
#include "KdTime.h"
#include "KdPerfProbe.h"

//=========================================================================
//
// KdScene : シーン管理クラス
//
// ゲーム内の「今存在している全GameObject」をツリー構造(m_rootObject)で
// 保持し、毎フレームの Update / LateUpdate をまとめて呼び出す役割を持つ。
//
// 大まかな1フレームの流れ：
//   1. CollectGameObjects() : 木構造から「有効なGameObject」を平らなリストに集める
//   2. Update()             : 集めたGameObject全部のコンポーネントUpdate()を呼ぶ
//   3. LateUpdate()         : 同様にLateUpdate()を呼ぶ
//
//=========================================================================
class KdScene : public KdObject
{
public:

	//=====================================================================
	// GameObjectの取得・生成
	//=====================================================================

	// 指定GUIDのPrefabアセットから、新しいGameObjectを生成する
	std::shared_ptr<KdGameObject> Instatiate(const std::string& guid);

	// 名前でGameObjectを検索する（見つからなければnullptr）
	// ※ツリーを毎回辿って探すので、頻繁に呼ぶ処理には向かない。
	//   ゲーム開始時のセットアップ等、呼び出し回数が少ない場面で使うこと。
	KdGameObject* Find(const std::string& objectName);

	// シーンのルートGameObjectを取得する
	std::shared_ptr<KdGameObject> GetRootObject() { return m_rootObject; }

	// CollectGameObjects() で収集済みのGameObject一覧を取得する
	const std::vector<KdGameObject*>& GetCollectedObjects() const { return m_collectedObjects; }

	//=====================================================================
	// 初期化・解放
	//=====================================================================

	// シーンの初期設定（RootGameObject/UnloadRootの生成）
	void Initialize()
	{
		m_rootObject = std::make_shared<KdGameObject>();
		m_rootObject->Initialize("Root");

		if (m_unloadObject == nullptr)
		{
			// シーンをまたいで生き残らせたいGameObject専用の入れ物
			m_unloadObject = std::make_shared<KdGameObject>();
			m_unloadObject->Initialize("UnloadRoot");
		}
		
	}

	// シーンを空の状態にしてから、改めて初期化する
	void CreateNew()
	{
		Release();
		Initialize();
		m_sceneGuid = "";
	}

	// 1フレーム分の収集結果をクリアする（CollectGameObjects()の前に呼ぶ）
	void ResetFrameData()
	{
		m_collectedObjects.clear();
	}

	//=====================================================================
	// GameObjectの収集（毎フレーム呼ばれる）
	//=====================================================================

	// GameObjectツリー全体を辿り、現在有効(Enable)なものだけを
	// m_collectedObjects へ平らなリストとして集める。
	//
	// ※ m_unloadObject（シーン間で保持し続けるオブジェクト群）は、
	//   今のシーンが「Result.scene」かどうかで収集するタイミングを
	//   前後させている（結果画面ではUnloadObjectを後ろに描画したい等の理由）。
	void CollectGameObjects()
	{
		const bool isResultScene =
			KdAssetManager::GetInstance().GetFilePathWithGuid(GetSceneGuid())
			.find("Result.scene") != std::string::npos;

		if (m_unloadObject != nullptr && !isResultScene)
		{
			// 通常シーン：UnloadObject → Root の順で収集
			m_unloadObject->Collect(m_collectedObjects);
		}

		m_rootObject->Collect(m_collectedObjects);

		if (m_unloadObject != nullptr && isResultScene)
		{
			// リザルトシーン：Root → UnloadObject の順で収集
			m_unloadObject->Collect(m_collectedObjects);
		}
		
	}
	// シーン切り替え時に、保持オブジェクトのReStartを呼ぶ
	void RestartUnloadObjects()
	{
		if (!m_unloadObject) return;

		for (auto& obj : m_unloadObject->GetChildren())
		{
			if (!obj || obj->IsDestroy()) continue;

			const auto& components = obj->GetComponentList();

			for (const auto& comp : components)
			{
				if (!comp) continue;

				comp->ReStart();
			}
		}
	}
	// 収集リストへGameObjectを直接追加する（特殊なケース用）
	void AddGameObjectToCollection(KdGameObject* obj)
	{
		m_collectedObjects.push_back(obj);
	}

	//=====================================================================
	// 毎フレームの更新処理
	//=====================================================================

	// 収集済み全GameObjectのUpdate()を呼び出す。
	//
	// ★ パフォーマンス上の注意：
	//   「全GameObjectが初期化済みか？」を判定する m_Build は、
	//   必ずこの関数の“ループに入る前に1回だけ”計算すること。
	//   もしコンポーネントのループ内で毎回 CheckAllObjectsInitialized() を
	//   呼んでしまうと、GameObject数×コンポーネント数×GameObject数 という
	//   O(N²) の重い処理になってしまう（過去に実際に発生した不具合）。
	//
	//   また、m_Build は一度trueになっても固定(sticky)にしてはいけない。
	//   ポーズ画面を開いた時など、シーン中に新しく未初期化のGameObjectが
	//   増える場面があり、その間は「他のGameObjectのUpdateを止める」ための
	//   フリーズ機構としてこの判定を使っているため、毎フレーム再評価が必要。
	void Update()
	{
		float dt = KdTime::GetInstance().GetDeltaTime();

		// HeavyUpdate（重い処理・低頻度呼び出し用）は1秒に1回だけ実行する
		m_heavyTimer += dt;
		bool doHeavy = false;
		if (m_heavyTimer >= 1.0f)
		{
			doHeavy = true;
			m_heavyTimer = 0.0f;
		}

		// ★ ループの外で、このフレームにつき1回だけ再計算する（stickyにしない）
		m_Build = CheckAllObjectsInitialized();

		for (auto&& gameObj : m_collectedObjects)
		{
			// 破棄予約済み（このフレームに Destroy された）オブジェクトは処理しない。
			// ※ Start() で重い処理（非同期ボクセル化など）が始まるのを防ぐ
			if (gameObj->IsDestroy()) continue;

			// ★ コンポーネントの Update 中に、同じオブジェクトへ AddComponent / RemoveComponent
			//   （VoxelManager のプール返却など）されても壊れないよう、
			//   範囲 for ではなくインデックスで回し、実行中のコンポーネントは shared_ptr で生存を保証する。
			//   （範囲 for のままだと、vector の再確保/削除で反復子が無効になり読み取りアクセス違反になる）
			const auto& components = gameObj->GetComponentList();
			for (size_t compIndex = 0; compIndex < components.size(); ++compIndex)
			{
				const std::shared_ptr<KdComponent> comp = components[compIndex];
				if (!comp)
				{
					continue;
				}
				// まだStart()が呼ばれていなければ、ここで呼ぶ
				comp->TryStart();

				// ロード画面／ポーズ画面配下のオブジェクトは、
				// 全体の初期化状況に関係なく常にUpdateしてよい
				if (!m_Build && IsUnderLoad(gameObj))
				{
					{ KD_PERF(typeid(*comp).name()); comp->Update(); }
					continue;
				}

				// 全GameObjectの初期化が完了していれば、通常通り全部Update
				if (m_Build)
				{
					{ KD_PERF(typeid(*comp).name()); comp->Update(); }
					continue;
				}

				// まだ初期化中：初期化担当コンポーネントだけUpdateする
				if (!gameObj->IsInit())
				{
					if (comp->IsInitComponent())
					{
						{ KD_PERF(typeid(*comp).name()); comp->Update(); }
					}
				}
			}
		}

		// 1秒に1回だけ、全コンポーネントのHeavyUpdate()を呼ぶ
		if (doHeavy)
		{
			for (auto&& gameObj : m_collectedObjects)
			{
				if (gameObj->IsDestroy()) continue;
				const auto& components = gameObj->GetComponentList();
				for (size_t compIndex = 0; compIndex < components.size(); ++compIndex)
				{
					const std::shared_ptr<KdComponent> comp = components[compIndex];
					if (comp && m_Build)
					{
						{ KD_PERF(typeid(*comp).name()); comp->HeavyUpdate(); }
					}
				}
			}
		}
	}

	// 指定GameObjectが「ロード画面／ポーズ画面」の配下にあるかどうかを、
	// 親を辿って判定する（名前による簡易判定）。
	bool IsUnderLoad(KdGameObject* obj)
	{
		while (obj)
		{
			if (obj->GetName() == "Load" ||
				obj->GetName() == "PouseSet" ||
				obj->GetName() == "LoadComment")
			{
				return true;
			}

			// GetParent() は shared_ptr を返すので、生ポインタにするため .get() が必要
			obj = obj->GetParent().get();
		}
		return false;
	}

	// 収集済み全GameObjectのLateUpdate()を呼び出す。
	// ★ こちらも Update() 同様、ループの外で1回だけ m_Build を再評価する。
	//   Update()の中で新規初期化が終わったオブジェクトが出てくる可能性があるため、
	//   Update()側の結果を使い回さず、ここでも改めて計算し直している。
	void LateUpdate()
	{
		m_Build = CheckAllObjectsInitialized();

		for (auto&& gameObj : m_collectedObjects)
		{
			if (gameObj->IsDestroy()) continue;
			const auto& components = gameObj->GetComponentList();
			for (size_t compIndex = 0; compIndex < components.size(); ++compIndex)
			{
				const std::shared_ptr<KdComponent> comp = components[compIndex];
				if (comp && (m_Build || !gameObj->IsInit()))
				{
					{ KD_PERF(typeid(*comp).name()); comp->LateUpdate(); }
				}
			}
		}
	}
	// シーンの内容を全て解放する
	void Release()
	{
		m_rootObject = nullptr;
		m_collectedObjects.clear();
	}

	//=====================================================================
	// 初期化状況の問い合わせ
	//=====================================================================

	// 収集済み全GameObjectが初期化済みか？（1個でも未初期化ならfalse）
	// ※ O(収集済みGameObject数) の処理。Update/LateUpdateの外側で
	//   「1フレームにつき1回だけ」呼ぶことを想定している。
	bool CheckAllObjectsInitialized()
	{
		for (auto& obj : m_collectedObjects)
		{
			if (obj->IsDestroy()) continue; // 破棄予約済みの未初期化オブジェクトを待たない
			if (!obj->IsInit())
			{
				return false;
			}
		}
		return true;
	}

	// ロード画面系オブジェクトを除いた全GameObjectが初期化済みか？
	bool CheckAllLoadObjectsInitialized()
	{
		for (auto& obj : m_collectedObjects)
		{
			if (!obj->IsInit() &&
				obj->GetName() != "Load" &&
				obj->GetName() != "LoadComment")
			{
				return false;
			}
		}
		return true;
	}

	// まだ初期化が終わっていないGameObjectの一覧を取得する（デバッグ用途）
	std::vector<KdGameObject*> GetUninitializedObjects()
	{
		std::vector<KdGameObject*> result;

		for (auto& obj : m_collectedObjects)
		{
			if (!obj->IsInit())
			{
				result.push_back(obj);
			}
		}
		return result;
	}

	//=====================================================================
	// Serialize / Deserialize（保存・読み込み）
	//=====================================================================

	// JSONデータから、このシーンの内容を復元する
	void Deserialize(const nlohmann::json& jsonObj);

	// このシーンの内容をJSONデータへ変換する
	void Serialize(nlohmann::json& outJson) const;

	// ファイルから読み込む
	bool LoadFromFile(const std::string& filepath);

	// ファイルへ保存する
	bool SaveToFile(const std::string& filepath);

	// GUIDからシーンファイルを特定して読み込む
	bool LoadFromGuid(const std::string& guid);

	//=====================================================================
	// エディタ表示
	//=====================================================================

	void Editor_ImGui();

	// 直前にファイルからロードされたシーンかどうか
	bool IsLastLoaded() const { return m_lastLoaded; }

	const std::string& GetSceneGuid() const { return m_sceneGuid; }
	void SetSceneGuid(const std::string& guid) { m_sceneGuid = guid; }

	//=====================================================================
	// GUIDによる検索（保存データからの復元・参照解決に使う）
	//=====================================================================

	// GUIDからGameObjectを検索する（高速：ハッシュマップ経由）
	KdGameObject* FindGameObject(const std::string& guid);

	// GUIDからComponentを検索する（高速：ハッシュマップ経由）
	KdComponent* FindComponent(const std::string& guid);

	// 全GameObjectを走査し、GUID検索用マップ(m_objectMap/m_componentMap)を作り直す
	void UpdateObjectMap();

	//=====================================================================
	// シーンをまたいで生き残らせる（DontDestroyOnLoad）
	//=====================================================================

	// 同名オブジェクトが既に登録されていた場合の扱い方
	enum DontDestroyMode
	{
		KeepOld,   // 既存のものを残し、新しい方を破棄する
		Override,  // 既存のものを破棄し、新しい方に差し替える
		Duplicate, // 名前を変えて、両方とも残す
	};

	// 指定したGameObjectを「シーンをまたいでも消えない置き場(m_unloadObject)」へ移動する。
	// ※ UnloadObjectの直下は1世代限定（孫は作らない）という制約がある。
	void DontDestroyOnLoad(const std::shared_ptr<KdGameObject>& obj,
		DontDestroyMode mode = KeepOld)
	{
		if (obj == nullptr) { return; }
		if (m_unloadObject == nullptr) { return; }

		// 同名の既存オブジェクトが無いか確認する
		for (auto&& child : m_unloadObject->GetChildren())
		{
			if (child->GetName() == obj->GetName())
			{
				switch (mode)
				{
				case KeepOld:
					// 既存を優先し、新しい方はここで捨てる
					obj->Destroy();
					return;

				case Override:
					// 既存を破棄して、新しい方を後段の処理で登録する
					child->Destroy();
					break;

				case Duplicate:
					// 名前をリネームして共存させる
					obj->SetName(obj->GetName() + "_Copy");
					break;
				}
			}
		}

		// UnloadObjectの子として登録する
		obj->SetParent(m_unloadObject, false);
	}

	const std::string& GetSceneName() const { return m_sceneName; }
	void SetSceneName(const std::string& name) { m_sceneName = name; }

private:

	// このシーンのTopに存在するGameObject（全GameObjectの親をたどるとここに行き着く）
	std::shared_ptr<KdGameObject> m_rootObject;

	// シーンをまたいで生き残らせたいGameObjectの置き場
	std::shared_ptr<KdGameObject> m_unloadObject;

	// CollectGameObjects()で収集された、「今フレーム処理対象のGameObject」一覧
	// （生ポインタの平らな配列。所有権はツリー側=shared_ptrが持っている）
	std::vector<KdGameObject*> m_collectedObjects;

	// 直前にファイルからロードされたシーンかどうか
	bool m_lastLoaded = false;

	// 「収集済み全GameObjectが初期化済みか」のキャッシュ。
	// 必ず Update()/LateUpdate() の冒頭で毎フレーム再計算すること（sticky厳禁）。
	bool m_Build = false;

	// HeavyUpdate()を呼ぶタイミングを1秒に1回に間引くためのタイマー
	float m_heavyTimer = 0.0f;

	// 現在のシーンのGUID・シーン名
	std::string m_sceneGuid = "";
	std::string m_sceneName = "";

	// GUID → GameObject の高速検索用マップ
	std::unordered_map<std::string, KdGameObject*> m_objectMap;

	// GUID → Component の高速検索用マップ
	std::unordered_map<std::string, KdComponent*> m_componentMap;
};