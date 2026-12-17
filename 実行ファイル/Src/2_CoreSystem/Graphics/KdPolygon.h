#pragma once

#include "CoreSystem.h"
#include "KdBuffer.h"

class KdMaterial;

// ポリゴン・ライン等の頂点データ管理クラス
class KdPolygon
{
public:
	// 描画タイプ
	enum class DrawType
	{
		triangle,	// 三角ポリゴン(TRIANGLESTRIP)
		line,		// ラインポリゴン(LINESTRIP)
	};

	struct Vertex
	{
		KdVector3 pos;
		KdVector2 uv;
		unsigned int color = 0xFFFFFFFF;
	};
	
	KdPolygon();
	~KdPolygon();

	// グローバル初期化（シェーダーのプリロード）
	static void InitShader();

	// インスタンス初期化（デフォルト形状の作成）
	void Initialize();
	void Release();

	// 頂点追加
	void AddVertex(const KdVector3& pos, const KdVector2& uv, unsigned int color = 0xFFFFFFFF);

	// 描画
	void Draw(DrawType type = DrawType::triangle, KdMaterial* pMaterial = nullptr);
	// 互換性用
	void Draw(KdMaterial* pMaterial) { Draw(DrawType::triangle, pMaterial); }

private:
	void CreateShader() {};

	// バッファ転送
	void WriteBuffer();

	KdBuffer m_vertexBuffer;
	std::vector<Vertex> m_vertices;
	std::shared_ptr<KdMaterial> m_material = nullptr;

	bool m_isDirty = true;
};
