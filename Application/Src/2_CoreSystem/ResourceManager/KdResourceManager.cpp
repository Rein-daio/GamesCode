#include "KdResourceManager.h"
#include "KdAssetManager.h"
bool EndsWith(const std::string& str, const std::string& suffix)
{
	if (str.size() < suffix.size()) return false;
	return std::equal(suffix.rbegin(), suffix.rend(), str.rbegin());
}

std::shared_ptr<KdObject> KdResourceManager::LoadAssetWithGuid(const std::string& guid)
{
	auto* prop = KdAssetManager::GetInstance().GetAssetProperty(guid);
	if (!prop) { return nullptr; }

	// 既に読み込み済みなら、それを返す。
	auto it = m_loadedAssetMap.find(prop->FilePath);
	if (it != m_loadedAssetMap.end())
	{
		return it->second;
	}

	// メモリ上にキャッシュされているType情報から、読み込み関数を選択
	auto itFound = m_loadFunctions.find(prop->Type);
	if (itFound != m_loadFunctions.end())
	{
		// 読み込み実行
		auto loadedAsset = itFound->second(prop->FilePath);
		if (loadedAsset != nullptr)
		{
			// 読み込み済みへ登録
			m_loadedAssetMap[prop->FilePath] = loadedAsset;
			return loadedAsset;
		}
	}

	// 旧アセットでTypeがUnknownなどの場合、従来のロード処理（総当たりなど）へパスを投げる
	return LoadAsset(prop->FilePath);
}

std::shared_ptr<KdObject> KdResourceManager::LoadAsset(const std::string& assetPath)
{
	// 既に読み込み済みなら、それを返す。
	{
		auto it = m_loadedAssetMap.find(assetPath);
		if (it != m_loadedAssetMap.end())
		{
			return (*it).second;
		}
	}
	// OSM はメタファイルを使わない
	if (EndsWith(assetPath, ".osm.pbf")) {
		auto itFound = m_loadFunctions.find("osm");
		if (itFound != m_loadFunctions.end()) {
			auto loaded = itFound->second(assetPath);
			if (loaded) {
				m_loadedAssetMap[assetPath] = loaded;
				return loaded;
			}
		}
	}

	// メタファイルがある場合は、情報取得
	nlohmann::json metaData;
	std::ifstream ifs(assetPath + ".kdfwmeta");
	if (ifs)
	{
		// メタファイル読み込み
		ifs >> metaData;

		// ファイルタイプから、適切な読み込み関数を実行する
		std::string type = metaData["Type"].get<std::string>();

		// Typeから、読み込み処理を選択
		auto itFound = m_loadFunctions.find(type);
		if (itFound == m_loadFunctions.end())return nullptr;

		// 読み込み実行
		auto loadedAsset = itFound->second(assetPath);
		if (loadedAsset != nullptr)
		{
			// 読み込み済みへ登録
			m_loadedAssetMap[assetPath] = loadedAsset;

			return loadedAsset;
		}
	}
	else
	{
		// メタファイル情報がないなら、総あたりで読み込み関数を実行
		for (auto&& func : m_loadFunctions)
		{
			// 読み込み実行
			auto loadedAsset = func.second(assetPath);
			if (loadedAsset != nullptr)
			{
				// 読み込み済みへ登録
				m_loadedAssetMap[assetPath] = loadedAsset;

				return loadedAsset;
			}
		}
	}



	return nullptr;
}
