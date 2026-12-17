#pragma once



// ゲームに使用するAsset管理でゲーム外で動作する部分の実装

class KdAssetManager
{
public:
	struct AssetProperty
	{
		std::string guid = "";
		std::string FileName = "";
		std::string FilePath = "";
		std::string Type = "";		// アセットの種類（Texture, Shader等）
	};

public:
	void Initialize();
	void Editor_ImGui();

	// アセットフォルダ内を検索して、対応しているAssetにメタファイルを作っていく
	// すでにメタファイルがある場合は無視
	void CreateMetaFileForAllAssets();

	// 作成したメタファイルをすべて削除する
	void DeleteAllMetaFiles();

	// 実行中に使用するデータの作成
	void CreateRuntimeData();

	// 指定されたパスのアセットを認識し、必要に応じてメタファイルを作成して GUID を返す
	std::string RegisterAsset(const std::string& filePath);

	// Guidから現在のファイルパスを取得する
	const std::string& GetFilePathWithGuid(const std::string& guid);

	// ファイルパスからGuidを取得する
	const std::string& GetGuidWithFilePath(const std::string& filePath);

	// 選択中のアセット情報
	const AssetProperty* GetSelectedAsset() const {return m_selAsset;}

	// Guidからアセット情報
	const AssetProperty* GetAssetProperty(const std::string& guid) const 
	{
		if(m_assets.find(guid) == m_assets.end()){return nullptr;}
		return &( m_assets.at(guid) );
	}

	// 指定されたタイプのアセット一覧を取得
	std::vector<const AssetProperty*> GetAssetsByType(const std::string& type) const;

	// Metaファイルとセットになっているものだけ、指定のフォルダにコピーする
	void CopyAssets(const std::string& outPath = "../../Assets/") const;
	void CopyAssetsKeepFolders(const std::string& outPath = "../../実行データ/") const;

	// 実行ファイルと依存関係をコピーする
	void CopyExecutable(const std::string& outPath) const;
	
	// アセットの階層構造用ノード
	struct AssetNode
	{
		std::map<std::string, AssetNode> children;
		std::vector<AssetProperty*> assets;

		void Clear()
		{
			children.clear();
			assets.clear();
		}
	};

private:
	// 対応している拡張子かどうか調べる
	bool IsSupportedAsset(const std::filesystem::path& filepath);

	// １つのAssetに対してMetaファイルを作成する
	nlohmann::json CreateMetaData(const std::filesystem::path& srcFile);

	// アセットツリーの更新
	void RefreshAssetTree();

	std::vector<std::string> m_supportedExtensions; // 対応しているファイル拡張子
	
	std::string m_assetsFilePath = "./Assets/"; // アセットが入っているフォルダ
	std::string m_metafileExtension = ".kdfwmeta"; // 作成するメタファイルの拡張子

	std::map<std::string, AssetProperty> m_assets; // 管理しているアセットデータ

	// キャッシュされたツリー構造
	AssetNode m_rootNode;

	// エディター操作
	AssetProperty* m_selAsset = nullptr;
public:
	// ★ ソースコード上で定義されたプレハブ（実ファイルを介さない）を登録する
	//    name    : 識別用の一意なキー（アセットパスの代わり）
	//    factory : 実体（KdModel等）を生成する関数。登録済みなら呼ばれない
	// 戻り値は発行されたGUID（失敗時は空文字）
	std::string RegisterRuntimePrefab(const std::string& name, std::function<std::shared_ptr<void>()> factory);

	// 登録済みランタイムプレハブの取得（型はテンプレートで指定）
	template<typename T>
	std::shared_ptr<T> GetRuntimePrefab(const std::string& name)
	{
		auto it = m_runtimePrefabs.find(name);
		if (it == m_runtimePrefabs.end()) { return nullptr; }
		return std::static_pointer_cast<T>(it->second.instance);
	}

private:
	struct RuntimePrefabEntry
	{
		std::string guid;
		std::shared_ptr<void> instance;
	};
	std::map<std::string, RuntimePrefabEntry> m_runtimePrefabs; // コード側定義のプレハブキャッシュ
//-------------------------------
// シングルトン
//-------------------------------
private:
	KdAssetManager(){}

public:
	static KdAssetManager& GetInstance() {
		static KdAssetManager instance;
		return instance;
	}
};