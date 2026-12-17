#include "KdAssetManager.h"
#include "Editor\KdEditorData.h"

void KdAssetManager::Initialize()
{
	// 対応する拡張子を登録
	m_supportedExtensions.clear();
	m_supportedExtensions.push_back(".gltf");
	m_supportedExtensions.push_back(".fbx");
	m_supportedExtensions.push_back(".obj");
	m_supportedExtensions.push_back(".png");
	m_supportedExtensions.push_back(".jpg");
	m_supportedExtensions.push_back(".tga");
	m_supportedExtensions.push_back(".dds");
	m_supportedExtensions.push_back(".hlsl");
	m_supportedExtensions.push_back(".cso");
	m_supportedExtensions.push_back(".kdanim");
	m_supportedExtensions.push_back(".kdfont"); // フォントデータ
	m_supportedExtensions.push_back(".scene");
	m_supportedExtensions.push_back(".prefab");
	m_supportedExtensions.push_back(".Sound");
	m_supportedExtensions.push_back(".wav");

	// データ更新
	CreateMetaFileForAllAssets();
	CreateRuntimeData(); // 起動時にデータを構築する
}

void KdAssetManager::Editor_ImGui()
{
	if( ImGui::TreeNode(u8"リソース一覧") )
	{
		if (ImGui::Button(u8"Metaファイル全再構築 (Rebuild)"))
		{
			DeleteAllMetaFiles();
			CreateMetaFileForAllAssets();
			CreateRuntimeData();
		}
		if (ImGui::Button(u8"Metaファイル一括作成 (Scan/Create)"))
		{
			CreateMetaFileForAllAssets();
			CreateRuntimeData();
		}
		ImGui::Separator();

		// 再帰的にツリーを描画するラムダ関数
		auto DrawNode = [&](const std::string& name, const AssetNode& node, const std::string& tabName, auto& self) -> void
		{
			// 子ノードの中に、このタブのフィルタに一致するアセットが一つでもあるか確認（空のフォルダを表示しないため）
			auto HasMatchingAsset = [&](const AssetNode& n, const std::string& filter, auto& checkSelf) -> bool
			{
				if (filter == "All") return true;
				for (auto* a : n.assets) { if (a->Type == filter) return true; }
				for (auto& c : n.children) { if (checkSelf(c.second, filter, checkSelf)) return true; }
				return false;
			};

			if (!HasMatchingAsset(node, tabName, HasMatchingAsset)) return;

			bool nodeOpen = true;
			// 名前が空（ルート用）の場合はTreeNodeを作らずそのまま中身を描画する
			if (!name.empty())
			{
				nodeOpen = ImGui::TreeNodeEx(name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
			}

			if (nodeOpen)
			{
				// フォルダ（子ノード）を描画
				for (auto& child : node.children)
				{
					self(child.first, child.second, tabName, self);
				}
				// ファイル（アセット）を描画
				for (auto* asset : node.assets)
				{
					// Allタブ以外の場合、Typeが一致しないファイルを除外する
					if (tabName != "All" && asset->Type != tabName) { continue; }

					bool sel = (m_selAsset && m_selAsset->guid == asset->guid);
					if (ImGui::Selectable(asset->FileName.c_str(), sel))
					{
						m_selAsset = asset;
					}
				}
				if (!name.empty())
				{
					ImGui::TreePop();
				}
			}
		};

		// タブバーを作成
		if (ImGui::BeginTabBar("AssetTabs"))
		{
			// カテゴリごとにタブを作成
			static std::vector<std::string> tabNames = { "All", "Model", "Texture", "Shader", "Animation", "Font", "Scene", "Prefab", "Sound", "Unknown" };

			for (const auto& tabName : tabNames)
			{
				if (ImGui::BeginTabItem(tabName.c_str()))
				{
					// キャッシュされたツリーを描画
					DrawNode("", m_rootNode, tabName, DrawNode);

					ImGui::EndTabItem();
				}
			}
			ImGui::EndTabBar();
		}

		ImGui::TreePop();
	}
}

void KdAssetManager::CreateMetaFileForAllAssets()
{
	// 指定フォルダ以下をクロール
	for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(m_assetsFilePath))
	{
		// 通常ファイルかどうか 管理対象の拡張子かどうか
		if( entry.is_regular_file() && IsSupportedAsset( entry.path() ) )
		{
			std::string filePath = entry.path().string();

			// メタファイル名
			std::filesystem::path metafilePath = entry.path();
			metafilePath.replace_filename(entry.path().filename().string() + m_metafileExtension);

			// メタファイルがあるかどうか
			if (std::filesystem::exists(metafilePath) == false)
			{
				KdEditorData::GetInstance().m_logWindow.AddLog(u8"Metaファイル新規作成：%s", filePath.c_str());
				std::ofstream metaFile(metafilePath);

				// メタデータの作成と出力
				metaFile << CreateMetaData(entry.path());
			}
		}
	}
}

// 実行データ用に必要データを抜き出す
void KdAssetManager::CopyAssets(const std::string& outPath) const
{
	// コピー元と先が同じ
	if(outPath == m_assetsFilePath){return;}

	// 吐き出し先フォルダ
	std::filesystem::path outDir(outPath);
	// すでに出力先があるか
	if (std::filesystem::exists(outDir) == true)
	{
		// 一旦削除
		std::filesystem::remove_all(outDir);
	}
	// 出力先ディレクトリ作成
	std::filesystem::create_directories(outDir);

	// 1. Assetsフォルダを構造を維持してまるごとコピー
	if (std::filesystem::exists(m_assetsFilePath))
	{
		for (auto& entry : std::filesystem::recursive_directory_iterator(m_assetsFilePath))
		{
			auto relPath = std::filesystem::relative(entry.path(), m_assetsFilePath);
			auto destPath = outDir / relPath;

			if (entry.is_directory())
			{
				std::filesystem::create_directories(destPath);
			}
			else
			{
				// フィルタリング: .blend など開発用ファイルを除外
				std::string ext = entry.path().extension().string();
				if (ext == ".blend" || ext == ".blend1" || ext == ".import") continue;

				std::filesystem::create_directories(destPath.parent_path());
				std::filesystem::copy_file(entry.path(), destPath, std::filesystem::copy_options::overwrite_existing);
			}
		}
	}

	// 2. システムシェーダーなどの追加コピー（開発環境パスから出力環境パスへ）
	struct BulkCopyInfo { std::string src; std::string dst; };
	std::vector<BulkCopyInfo> bulkCopies = {
		{ "Src/2_CoreSystem/Graphics/Shader", "System/Shader" }
	};

	for (auto&& info : bulkCopies)
	{
		std::filesystem::path srcPath = info.src;
		if (std::filesystem::exists(srcPath))
		{
			std::filesystem::path fullDstPath = outDir / info.dst;
			std::filesystem::create_directories(fullDstPath.parent_path());
			std::filesystem::copy(srcPath, fullDstPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing);
		}
	}
}

// 実行ファイルと依存関係をコピーする
void KdAssetManager::CopyExecutable(const std::string& outPath) const
{
	std::filesystem::path outDir(outPath);
	if (!std::filesystem::exists(outDir))
	{
		std::filesystem::create_directories(outDir);
	}

	// 実行ファイルの名前 (プロジェクト名がApplicationなので通常はApplication.exe)
	std::string exeName = "Application.exe";

	// ビルド後の出力ディレクトリ (x64/Releaseが一般的)
	// プロジェクト構成に合わせて複数のパス候補を探す
	std::vector<std::filesystem::path> buildDirCandidates = {
		"../x64/Release",			// エディタ実行時 (Applicationフォルダから)
		"./x64/Release",			// ルートから
		"../../x64/Release",		// プロジェクト構造の深さに応じて
		"../../../x64/Release"
	};

	std::filesystem::path buildDir = "";
	for (const auto& candidate : buildDirCandidates)
	{
		if (std::filesystem::exists(candidate / exeName))
		{
			buildDir = candidate;
			break;
		}
	}

	if (!buildDir.empty())
	{
		// コピー対象リスト
		std::vector<std::string> targets = {
			exeName,
			"assimp-vc142-mt.dll",
			"xaudio2_9redist.dll"
		};

		for (const auto& target : targets)
		{
			std::filesystem::path src = buildDir / target;
			std::filesystem::path dst = outDir / target;

			if (std::filesystem::exists(src))
			{
				std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing);
				KdEditorData::GetInstance().m_logWindow.AddLog(u8"ファイルのコピーに成功: %s", target.c_str());
			}
			else
			{
				KdEditorData::GetInstance().m_logWindow.AddLog(u8"警告: コピー元ファイルが見つかりません: %s", target.c_str());
			}
		}
	}
	else
	{
		KdEditorData::GetInstance().m_logWindow.AddLog(u8"エラー: ビルドディレクトリが見つかりません: %s", buildDir.string().c_str());
	}

	// kdeditor.config のコピー (現在シーン保持用)
	if (std::filesystem::exists("kdeditor.config"))
	{
		std::filesystem::copy_file("kdeditor.config", outDir / "kdeditor.config", std::filesystem::copy_options::overwrite_existing);
		KdEditorData::GetInstance().m_logWindow.AddLog(u8"ファイルをコピーしました: kdeditor.config");
	}
}

// ファイル名やフォルダ構成は保持したままmetaファイルとセットになっているものをコピー
void KdAssetManager::CopyAssetsKeepFolders(const std::string& outPath) const
{
	// コピー元と先が同じ
	if (outPath == m_assetsFilePath) { return; }

	// 吐き出し先フォルダ
	std::filesystem::path outDir(outPath);
	// すでに出力先があるか
	if (std::filesystem::exists(outDir) == true)
	{
		// 一旦削除
		std::filesystem::remove_all(outDir);
	}
	// 出力先ディレクトリ作成
	std::filesystem::create_directories(outDir);

	// コピー元ディレクトリをクロール
	for (auto& entry : std::filesystem::recursive_directory_iterator(m_assetsFilePath))
	{
		// メタファイルかどうか
		if (entry.path().extension().string() != m_metafileExtension){continue;}

		// メタファイルのパス
		auto metaFilePath = entry.path();
		// メタファイルからAssetファイル名を作成
		auto assetFilePath = entry.path();
		assetFilePath.replace_extension("");
		// アセットファイルが存在するか
		if (std::filesystem::exists(assetFilePath) == false) { continue; }

		// 出力先の(ファイル名を除いた)パスを作成して出力先のディレクトリを作成
		auto relativeMetaPath = std::filesystem::relative(metaFilePath, m_assetsFilePath);
		auto relativeAssetPath = std::filesystem::relative(assetFilePath, m_assetsFilePath);
		std::filesystem::path outPathPath(outPath);
		auto targetOutDir = outPathPath / relativeMetaPath;
		targetOutDir.remove_filename();
		std::filesystem::create_directories(targetOutDir);

		// メタファイルのコピー
		std::filesystem::copy_file(metaFilePath, outPathPath / relativeMetaPath);
		// Assetファイルのコピー
		std::filesystem::copy_file(assetFilePath, outPathPath / relativeAssetPath);

		// Log出力
		KdEditorData::GetInstance().m_logWindow.AddLog(u8"AssetファイルとMetaファイルのコピー:%s", assetFilePath.filename().string().c_str());
	}
}

// 渡されたパスが対応する拡張子かどうか調べる
bool KdAssetManager::IsSupportedAsset(const std::filesystem::path& filepath)
{
	// 拡張子のみを抜き出して文字列化
	std::string fileExt = filepath.extension().string();
	for (auto& ext :m_supportedExtensions)
	{
		if (fileExt == ext) { return true; }
	}
	return false;
}

// 新しいMetaファイルの内容を作成して返す
nlohmann::json KdAssetManager::CreateMetaData(const std::filesystem::path& srcFile)
{
	nlohmann::json json;

	// 新しいGUID
	KdGuid guid;
	json["GUID"] = guid.ToString();

	// ファイルの拡張子からType（種類）を推測して保存
	std::string ext = srcFile.extension().string();
	std::string typeStr = "Unknown";
	if (ext == ".png" || ext == ".jpg" || ext == ".tga" || ext == ".dds") {
		typeStr = "Texture";
	}
	else if (ext == ".cso" || ext == ".hlsl") {
		typeStr = "Shader";
	}
	else if (ext == ".gltf" || ext == ".obj" || ext == ".fbx") {
		typeStr = "Model";
	}
	else if (ext == ".kdanim") {
		typeStr = "Animation";
	}
	else if (ext == ".kdfont") {
		typeStr = "Font";
	}
	else if (ext == ".scene") {
		typeStr = "Scene";
	}
	else if (ext == ".prefab") {
		typeStr = "Prefab";
	}
	else if (ext == ".wav") {
		typeStr ="Sound";
	}

	json["Type"] = typeStr;

	return json;
}

// すべてのメタファイルを削除する
void KdAssetManager::DeleteAllMetaFiles()
{
	// Assetフォルダをクロール
	for (const std::filesystem::directory_entry& entry : std::filesystem::recursive_directory_iterator(m_assetsFilePath))
	{
		// Metaファイルじゃなかったら無視
		if (entry.path().extension().string() != m_metafileExtension) { continue; }

		// 削除
		if (std::filesystem::remove(entry.path()))
		{
			std::string filePath = entry.path().string();
			KdEditorData::GetInstance().m_logWindow.AddLog(u8"Metaファイル削除：%s", filePath.c_str());
		}
	}
}

// 実行時に使用するAssetの管理データを作成する
void KdAssetManager::CreateRuntimeData()
{
	m_assets.clear();
	m_selAsset = nullptr;

	// 指定フォルダ以下のMetaファイルをすべて検索
	for ( auto& entry : std::filesystem::recursive_directory_iterator(m_assetsFilePath) )
	{
		if( entry.is_regular_file() == false){continue;} // 通常ファイルではない
		if( entry.path().extension().string() != m_metafileExtension){continue;} // メタファイルでは無い

		// メタファイルの読み込み
		std::ifstream ifs(entry.path().string());
		if(ifs.fail() == true){continue;}
		nlohmann::json json;
		ifs >> json;

		AssetProperty p = {};

		// 現在のリソースパス
		auto resPath = entry.path();
		resPath.replace_extension(""); // メタファイルの拡張子を消す

		// 元のファイル(実体)が削除されていたら無視する
		if (std::filesystem::exists(resPath) == false) { continue; }

		// パスを正規化（区切り文字を / に統一し、./ などを整理）
		p.FilePath = resPath.lexically_normal().generic_string();

		// ファイル名だけ
		p.FileName = resPath.filename().string();

		// Type
		KdJsonUtility::GetValue(json, "Type", &p.Type);
		if (p.Type.empty()) { p.Type = "Unknown"; }

		// guid
		KdJsonUtility::GetValue(json, "GUID", &p.guid);
		if (p.guid.empty()) { continue; } // GUIDが空の場合は登録しない

		// guidをキーにして登録
		m_assets[p.guid] = p;
	}

	RefreshAssetTree();
}

void KdAssetManager::RefreshAssetTree()
{
	m_rootNode.Clear();

	for (auto& asset : m_assets)
	{
		AssetNode* current = &m_rootNode;
		std::filesystem::path p(asset.second.FilePath);

		// ベースパスからの相対パスへ変換
		auto relPath = std::filesystem::relative(p, m_assetsFilePath);

		// フォルダ階層を辿る
		for (auto& part : relPath.parent_path())
		{
			std::string folderName = part.string();
			if (folderName == "." || folderName == "..") continue;
			current = &current->children[folderName];
		}
		// アセットを追加
		current->assets.push_back(&asset.second);
	}
}

std::string KdAssetManager::RegisterRuntimePrefab(const std::string& name, std::function<std::shared_ptr<void>()> factory)
{
	// 既に登録済みなら再生成せず、既存GUIDを返すだけ
	auto it = m_runtimePrefabs.find(name);
	if (it != m_runtimePrefabs.end())
	{
		return it->second.guid;
	}

	if (!factory)
	{
		return "";
	}

	auto instance = factory();
	if (!instance)
	{
		KdEditorData::GetInstance().m_logWindow.AddLog(u8"ランタイムPrefab生成失敗：%s", name.c_str());
		return "";
	}

	KdGuid guid;
	RuntimePrefabEntry entry;
	entry.guid = guid.ToString();
	entry.instance = instance;
	m_runtimePrefabs[name] = entry;

	// ★ 一覧表示（Editor_ImGuiのPrefabタブなど）に出せるよう、ダミーのAssetPropertyも登録
	AssetProperty prop;
	prop.guid = entry.guid;
	prop.FileName = name;
	prop.FilePath = "<RuntimePrefab>/" + name; // 実ファイルではないことが分かるダミーパス
	prop.Type = "Prefab";
	m_assets[entry.guid] = prop;
	RefreshAssetTree();

	KdEditorData::GetInstance().m_logWindow.AddLog(u8"ランタイムPrefab登録：%s (GUID=%s)", name.c_str(), entry.guid.c_str());

	return entry.guid;
}

// Guidから現在のファイルパスを取得する
const std::string& KdAssetManager::GetFilePathWithGuid(const std::string& guid)
{
	auto it = m_assets.find(guid);
	if(it != m_assets.end())
	{
		return it->second.FilePath;
	}
	static std::string nofile = "";
	return nofile;
}

const std::string& KdAssetManager::GetGuidWithFilePath(const std::string& filePath)
{
	// 比較のために引数のパスを正規化
	std::string normPath = std::filesystem::path(filePath).lexically_normal().generic_string();

	for (auto&& pair : m_assets)
	{
		if (pair.second.FilePath == normPath)
		{
			return pair.first; // guid
		}
	}
	static std::string noguid = "";
	return noguid;
}

std::string KdAssetManager::RegisterAsset(const std::string& filePath)
{
	std::filesystem::path p(filePath);
	if (IsSupportedAsset(p) == false) return "";

	// メタファイルパス
	std::filesystem::path metaPath = p;
	metaPath.replace_filename(p.filename().string() + m_metafileExtension);

	std::string guid = "";

	// メタファイルがなければ作成
	if (std::filesystem::exists(metaPath) == false)
	{
		nlohmann::json metaJson = CreateMetaData(p);
		std::ofstream ofs(metaPath);
		if (ofs) {
			ofs << metaJson.dump(4);
		}
		KdJsonUtility::GetValue(metaJson, "GUID", &guid);
	}
	else
	{
		// あれば読み込む
		std::ifstream ifs(metaPath);
		if (ifs)
		{
			nlohmann::json metaJson;
			ifs >> metaJson;
			KdJsonUtility::GetValue(metaJson, "GUID", &guid);
		}
	}

	if (guid.empty()) return "";

	// 内部リストに登録/更新
	AssetProperty prop;
	prop.guid = guid;
	prop.FileName = p.filename().string();
	prop.FilePath = p.lexically_normal().generic_string(); // 正規化して保持

	// Type判定 (CreateMetaDataと同じロジック)
	std::string ext = p.extension().string();
	if (ext == ".png" || ext == ".jpg" || ext == ".tga" || ext == ".dds") { prop.Type = "Texture"; }
	else if (ext == ".cso" || ext == ".hlsl") { prop.Type = "Shader"; }
	else if (ext == ".gltf" || ext == ".obj" || ext == ".fbx") { prop.Type = "Model"; }
	else if (ext == ".kdanim") { prop.Type = "Animation"; }
	else if (ext == ".kdfont") { prop.Type = "Font"; }
	else if (ext == ".scene") { prop.Type = "Scene"; }
	else if (ext == ".prefab") { prop.Type = "Prefab"; }
	else if (ext == ".wav") { prop.Type = "Sound"; }
	else { prop.Type = "Unknown"; }

	m_assets[guid] = prop;

	RefreshAssetTree();

	return guid;
}

std::vector<const KdAssetManager::AssetProperty*> KdAssetManager::GetAssetsByType(const std::string& type) const
{
	std::vector<const KdAssetManager::AssetProperty*> result;
	for (auto& pair : m_assets)
	{
		if (pair.second.Type == type)
		{
			result.push_back(&pair.second);
		}
	}
	return result;
}
