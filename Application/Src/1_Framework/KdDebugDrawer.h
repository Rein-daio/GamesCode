#pragma once

#include "Component/KdPrimitiveRenderer.h"

//=========================================================
// デバッグ描画システム (シングルトン)
//=========================================================
class KdDebugDrawer
{
public:
	// 各図形のリクエストデータ
	struct DebugShape
	{
		enum Type { Line, Sphere, Box, Capsule };
		Type		m_type;
		KdMatrix	m_matrix;
		KdColor		m_color;
		float		m_lifeTime;		// 残存時間
		bool		m_ignoreDepth;	// 最前面表示

		// Line専用
		KdVector3	m_p1, m_p2;
	};

	//-------------------------------------
	// 図形追加メソッド
	//-------------------------------------
	// ライン (始点, 終点, 色, 生存時間, 最前面)
	void AddDebugLine(const KdVector3& p1, const KdVector3& p2, const KdColor& color = {1,1,1,1}, float duration = 0.0f, bool ignoreDepth = false);
	// 球 (座標, 半径, 色, 生存時間, 最前面)
	void AddDebugSphere(const KdVector3& pos, float radius, const KdColor& color = {1,1,1,1}, float duration = 0.0f, bool ignoreDepth = false);
	// 箱 (中心座標, サイズ(各軸の半径), 回転, 色, 生存時間, 最前面)
	void AddDebugBox(const KdVector3& pos, const KdVector3& extents, const KdQuaternion& rotation = {0,0,0,1}, const KdColor& color = {1,1,1,1}, float duration = 0.0f, bool ignoreDepth = false);
	// 箱 (トランスフォーム行列, サイズ(各軸の半径), 色, 生存時間, 最前面)
	void AddDebugBox(const KdMatrix& world, const KdVector3& extents, const KdColor& color = {1,1,1,1}, float duration = 0.0f, bool ignoreDepth = false);
	// カプセル (中心座標, 半径, 高さ, 回転, 色, 生存時間, 最前面)
	void AddDebugCapsule(const KdVector3& pos, float radius, float height, const KdQuaternion& rotation = {0,0,0,1}, const KdColor& color = {1,1,1,1}, float duration = 0.0f, bool ignoreDepth = false);
	void AddDebugRect2D(float left, float top, float width, float height, const KdColor& color, float duration)
	{
		// 2D → 3D変換（Z=0 に固定）
		KdVector3 p0(left, top, 0); // 左上
		KdVector3 p1(left + width, top, 0); // 右上
		KdVector3 p2(left, top + height, 0); // 左下
		KdVector3 p3(left + width, top + height, 0); // 右下

		AddDebugLine(p0, p1, color, duration, true);
		AddDebugLine(p1, p3, color, duration, true);
		AddDebugLine(p3, p2, color, duration, true);
		AddDebugLine(p2, p0, color, duration, true);
	}

	//-------------------------------------
	// システム管理
	//-------------------------------------
	void Initialize();
	void Update(float dt);
	void Draw();
	void Clear(); // 即時クリア

private:
	// 描画用の内部形状インスタンス
	std::shared_ptr<KdPrimitiveRenderer::SphereShape>	m_sphereShape;
	std::shared_ptr<KdPrimitiveRenderer::BoxShape>		m_boxShape;
	std::shared_ptr<KdPrimitiveRenderer::CapsuleShape>	m_capsuleShape;
	
	// 図形ごとの共通ポリゴン（単位形状）
	std::shared_ptr<KdPolygon>	m_spherePoly;
	std::shared_ptr<KdPolygon>	m_boxPoly;
	std::shared_ptr<KdPolygon>	m_capsulePoly;
	
	// ライン描画用 (ラインは動的に頂点が変わる)
	std::shared_ptr<KdPolygon>	m_linePoly;

	// リクエストバッファ
	std::vector<DebugShape>		m_drawRequests;

//-------------------------------
// シングルトン
//-------------------------------
private:
	KdDebugDrawer() {}
	static KdDebugDrawer* s_instance;

public:
	static KdDebugDrawer& GetInstance() {
		if (s_instance == nullptr) s_instance = new KdDebugDrawer();
		return *s_instance;
	}

	static void DeleteInstance() {
		if (s_instance) {
			delete s_instance;
			s_instance = nullptr;
		}
	}
};

#define KdDebug KdDebugDrawer::GetInstance()
