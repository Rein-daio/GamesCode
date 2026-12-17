#pragma once

#include <string>
#include <unordered_map>
#include <functional>
#include <memory>
//================================================
// 
// クラス登録
// ・ここにクラスを登録することで、クラス名(文字列)からインスタンスを生成することが可能になる
// 
//================================================
class KdClassAssembly
{
public:

	struct Node
	{
		std::string Tag;
		std::function<void* ()> CreateProc;
		unsigned int FuncFlags = 0;
	};

	// 拡張用アダプター
	// Framework側のKdComponentなど、CoreSystemが関知しないクラスの処理を注入するために使用
	template<class T, class Enable = void>
	struct Adaptor
	{
		static void Check(Node& node) {}
		static void Setup(const std::shared_ptr<T>& instance, const Node& node) {}
	};

	// クラス名からクラスインスタンスを生成する(shared_ptr)
	template<class T>
	static std::shared_ptr<T> MakeShared(const std::string& className)
	{
		const auto& assemblies = GetAssemblies();
		auto it = assemblies.find(className);
		if (it != assemblies.end())
		{
			// インスタンスを生成する
			auto instance = std::shared_ptr<T>((T*)it->second.CreateProc());

			// アダプター経由でセットアップ(KdComponentのフラグ設定など)
			Adaptor<T>::Setup(instance, it->second);

			return instance;
		}
		return nullptr;
	}

	// クラスマップ取得
	static std::unordered_map<std::string, Node>& GetAssemblies()
	{
		static std::unordered_map<std::string, Node> assemblies;
		return assemblies;
	}

public:
	// クラス登録用クラス
	template<class T>
	class Reflection
	{
	public:
		Reflection(const std::string& className, const std::string& tag)
		{
			// クラス名をキーに、クラス生成関数を登録する
			Node node;
			node.Tag = tag;
			node.CreateProc = CreateInstance;

			// アダプター経由でチェック(KdComponentのオーバーライド確認など)
			Adaptor<T>::Check(node);

			GetAssemblies()[className] = node;
		}
		// インスタンス生成関数
		static void* CreateInstance() { return new T(); }
	};
};

// クラス登録マクロ(cppに書く)
#define SetClassAssembly(className, tag) \
namespace className##Assembly \
{ \
	static KdClassAssembly::Reflection<className> reflection(#className, tag); \
}