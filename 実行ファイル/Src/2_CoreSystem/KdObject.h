#pragma once

#include <string>
#include <memory>
#include <typeinfo>

//=========================================================
// 
// 全てのクラスの基底となるクラス
// 
// メモリ管理のためのスマートポインタ変換機能や、
// クラス名取得などの基本的な機能を提供します。
// 
//=========================================================
class KdObject : public std::enable_shared_from_this<KdObject>
{
public:

	virtual ~KdObject() {}

	// 削除する
	void Destroy() { m_isDestroy = true; }
	// 削除フラグ取得
	bool IsDestroy() const { return m_isDestroy; }

	template<class T>
	std::shared_ptr<T> ToSharedPtr(T* thisPtr)
	{
		return std::static_pointer_cast<T>(shared_from_this());
	}

#ifdef GetClassName
#undef GetClassName
#endif

	// クラス名取得(※環境依存)
	std::string GetClassName() const
	{
		// ※環境依存 Visual Studioのみ使用可能
		std::string name = typeid(*this).name();
		
		// "class " や "struct " を削除
		size_t pos = name.find("class ");
		if (pos != std::string::npos) {
			return name.substr(pos + 6);
		}
		pos = name.find("struct ");
		if (pos != std::string::npos) {
			return name.substr(pos + 7);
		}
		return name;
	}

private:

	// 削除フラグ
	bool									m_isDestroy = false;

};
