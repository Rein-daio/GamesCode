#pragma once


#include "Component/KdTransformComponent.h"

class KdScene;

//=============================================================
// 
// GameObject
// 
//=============================================================
class KdGameObject final : public KdObject
{
public:

	KdGameObject() {}

	// 名前設定
	void SetName(const std::string& name) { m_name = name; }
	// 名前取得
	const std::string& GetName() const { return m_name; }

	// 有効フラグ設定
	void SetEnable(bool enable) { m_enable = enable; }
	// 有効フラグ取得
	bool IsEnable() const { return m_enable; }

	// 保存対象フラグ設定
	void SetSerializable(bool serializable) { m_isSerializable = serializable; }
	// 保存対象フラグ取得
	bool IsSerializable() const { return m_isSerializable; }

	// Guid取得
	const KdGuid& GetGuid() const { return m_guid; }

	// Transform取得
	std::shared_ptr<KdTransformComponent> GetTransform() const { return std::static_pointer_cast<KdTransformComponent>(m_components[0]); }

	// 自分や自分の子たち対象に、有効なGameObjectをgameObjectListへ登録する
	void Collect(std::vector<KdGameObject*>& gameObjectList);

	// 初期設定
	void Initialize(const std::string& name);

	// 自分と子供のAwakeを呼び出す
	void CallAwake();
	// 自分と子供のPostDeserializeを呼び出す
	void CallPostDeserialize();

	// ファイルからGameObjectを生成する(Awakeも実行される)
	static std::shared_ptr<KdGameObject> CreateFromFile(const std::string& filepath);

	//===============================
	//
	// コンポーネント
	//
	//===============================

	// コンポーネントリスト取得
	const std::vector<std::shared_ptr<KdComponent>>& GetComponentList() const { return m_components; }

	// コンポーネント追加
	template<class T>
	std::shared_ptr<T> AddComponent()
	{
		auto comp = std::make_shared<T>();

		// オーバーライド確認
		if constexpr (&T::Awake != &KdComponent::Awake) comp->SetFuncFlag(KdComponent::FuncFlag_Awake);
		if constexpr (&T::Start != &KdComponent::Start) comp->SetFuncFlag(KdComponent::FuncFlag_Start);

		AddComponent(comp);
		
		if (comp->CheckFuncFlag(KdComponent::FuncFlag_Awake))
		{
			comp->Awake();
		}
		
		return comp;
	}
	// コンポーネント追加(クラス名を指定)
	std::shared_ptr<KdComponent>AddComponent(const std::string& className, bool callAwake = true);

	// コンポーネント追加
	void AddComponent(const std::shared_ptr<KdComponent>& comp);

	// 指定型のコンポーネント取得
	template<class T>
	std::shared_ptr<T> GetComponent()
	{
		// 検索
		for (auto&& comp : m_components)
		{
			// ダウンキャストで型判定
			auto p = std::dynamic_pointer_cast<T>(comp);
			if (p)return p;
		}
		return nullptr;
	}
	//指定型のコンポーネントを削除する
	template<class T>
	void RemoveComponent()
	{
		m_components.erase(
			std::remove_if(m_components.begin(), m_components.end(),
				[](const std::shared_ptr<KdComponent>& comp)
				{
					return std::dynamic_pointer_cast<T>(comp) != nullptr;
				}),
			m_components.end());
	}
	// 指定型のコンポーネント取得(子を含む)
	template<class T>
	std::shared_ptr<T> GetComponentInChildren()
	{
		auto comp = GetComponent<T>();
		if (comp != nullptr) return comp;

		// 子を検索する
		for (auto&& child : m_children)
		{
			comp = child->GetComponentInChildren<T>();
			if (comp != nullptr) return comp;
		}

		return nullptr;
	}

	// 指定型のコンポーネントを全て取得
	// ・result		… 見つかったコンポーネントが全てここに入る 
	// ・withChild	… 子GameObjectも検索する？
	template<class T>
	void GetComponents(std::vector<std::shared_ptr<T>>& result)
	{
		// 検索
		for (auto&& comp : m_components)
		{
			// ダウンキャストで型判定
			auto p = std::dynamic_pointer_cast<T>(comp);
			if (p != nullptr) 
				result.push_back(p);
		}
	}

	// 指定型のコンポーネントを全て取得
	// ・result		… 見つかったコンポーネントが全てここに入る 
	// ・withChild	… 子GameObjectも検索する？
	template<class T>
	void GetComponentsInChildren(std::vector<std::shared_ptr<T>>& result)
	{
		// 検索
		for (auto&& comp : m_components)
		{
			// ダウンキャストで型判定
			auto p = std::dynamic_pointer_cast<T>(comp);
			if (p != nullptr)
				result.push_back(p);
		}
		// 子も検索する
		for (auto&& child : m_children)
		{
			child->GetComponentsInChildren(result);
		}
	}

	// 指定型のコンポーネント取得(親方向を含む)
	template<class T>
	std::shared_ptr<T> GetComponentInParent()
	{
		auto comp = GetComponent<T>();
		if (comp != nullptr) return comp;

		auto parent = m_parent.lock();
		if (parent == nullptr) return nullptr;

		return parent->GetComponentInParent<T>();
	}
	
	
	//===============================
	// 
	// 階層構造
	// 
	//===============================

	// 親取得
	std::shared_ptr<KdGameObject> GetParent() const { return m_parent.lock(); }
	void SetParent(const std::shared_ptr<KdGameObject>& newParent, bool worldPositionStays, const std::shared_ptr<KdGameObject>& targetChild = nullptr);

	// 子リスト取得
	const std::list<std::shared_ptr<KdGameObject>>& GetChildren() { return m_children; }
	std::shared_ptr<KdGameObject> FindChildByName(const std::string& name);


	//===============================
	// 
	// Serialize / Deserialize
	// 
	//===============================
	// JSONデータから、クラスの内容を設定
	void Deserialize(const nlohmann::json& jsonObj);
	// このクラスの内容をJSONデータ化する
	void Serialize(nlohmann::json& outJson) const;


	// このGameObjectのGuidを新しく生成する
	// ・recursive	… 子GameObjectも再帰的にGuidを生成し直すか？
	void GenerateNewGuid(bool recursive = true);

	//===============================
	// Editor
	//===============================
	void Editor_ImGui();
	bool IsInit() { return m_initDone; }
	//bool IsBackLoad() { return m_isBackLoad; }
	void StartInit() { m_initDone=false; }
	void EndInit() { m_initDone=true; }
private:
	bool m_initDone = true;  // ★ 初期化完了フラグ
	// 固有ID
	KdGuid									m_guid;

	// 名前
	std::string								m_name = "GameObject";

	// 有効フラグ
	bool									m_enable = true;

	// 保存対象フラグ
	bool									m_isSerializable = true;
	// バックロードするかどうかのフラグ
	//bool									m_isBackLoad = false;


	// コンポーネントリスト
	std::vector<std::shared_ptr<KdComponent>>		m_components;

	// 子リスト
	std::list<std::shared_ptr<KdGameObject>>		m_children;
	// 親のポインタ
	std::weak_ptr<KdGameObject>						m_parent;
};


// KdGameObject参照用
class KdRefGameObject
{
public:
	bool SetFromGuid(const std::string& guidStr);
	std::shared_ptr<KdGameObject> GetGameObject(){return m_refGameObject.lock();}

	void Deserialize(const std::string& dataName, const nlohmann::json& jsonObj);
	void Serialize(const std::string& dataName, nlohmann::json& outJson) const;

	void Link(KdScene* scene = nullptr);

	void Editor_ImGui(const std::string& label = u8"GameObject");

private:
	KdGuid                      m_targetGuid;
	std::string                 m_targetName; // GUIDで解決できない場合の名前検索用
	std::weak_ptr<KdGameObject> m_refGameObject;
	
};