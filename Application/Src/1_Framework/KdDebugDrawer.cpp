#include "KdDebugDrawer.h"
#include "KdFramework.h"
#include "2_CoreSystem/Graphics/KdPolygon.h"

KdDebugDrawer* KdDebugDrawer::s_instance = nullptr;

void KdDebugDrawer::Initialize()
{
	// 単位球の作成 (半径1.0)
	m_sphereShape = std::make_shared<KdPrimitiveRenderer::SphereShape>();
	m_sphereShape->SetRadius(1.0f);
	m_spherePoly = std::make_shared<KdPolygon>();
	m_spherePoly->Initialize();
	m_sphereShape->CreateVertex(m_spherePoly);

	// 単位箱の作成 (各軸の半径0.5 = 1.0x1.0x1.0の立方体)
	m_boxShape = std::make_shared<KdPrimitiveRenderer::BoxShape>();
	m_boxShape->SetExtents({ 0.5f, 0.5f, 0.5f });
	m_boxPoly = std::make_shared<KdPolygon>();
	m_boxPoly->Initialize();
	m_boxShape->CreateVertex(m_boxPoly);

	// 単位カプセルの作成 (半径1.0, 高さ4.0)
	m_capsuleShape = std::make_shared<KdPrimitiveRenderer::CapsuleShape>();
	m_capsuleShape->SetRadius(1.0f);
	m_capsuleShape->SetHeight(4.0f);
	m_capsulePoly = std::make_shared<KdPolygon>();
	m_capsulePoly->Initialize();
	m_capsuleShape->CreateVertex(m_capsulePoly);

	// ライン用のポリゴン (動的に作成するため初期化のみ)
	m_linePoly = std::make_shared<KdPolygon>();
	m_linePoly->Initialize();
}

void KdDebugDrawer::Update(float dt)
{
	// ライフタイムの更新
	auto it = m_drawRequests.begin();
	while (it != m_drawRequests.end())
	{
		it->m_lifeTime -= dt;
		if (it->m_lifeTime < 0)
		{
			// duration=0の場合は1フレームのみ表示（Updateの冒頭で削除）
			it = m_drawRequests.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void KdDebugDrawer::Draw()
{
	if (!GRAPHICSDATA.m_isDebugRenderingEnabled) return;
	if (m_drawRequests.empty()) return;

	// 描画設定 (不透明物描画パスなどを想定)
	GRAPHICSDATA.m_bs_Alpha->SetToDevice();

	for (auto& request : m_drawRequests)
	{
		// Zテストの設定
		if (request.m_ignoreDepth)
		{
			GRAPHICSDATA.m_ds_ZDisable_ZWriteDisable->SetToDevice();
		}
		else
		{
			GRAPHICSDATA.m_ds_ZEnable_ZWriteDisable->SetToDevice();
		}

		// 定数バッファにワールド行列と色をセット
		// 注意: KdPolygon::Draw が内部でmWを上書きするため、ここではシェーダーを呼び出さず、
		// KdPolygon::Draw に任せる。ただし KdPolygon::Draw は頂点色を使うため、
		// 形状ごとに一時的に色を変更するか、シェーダー側でオーバーライドする必要がある。
		// 現状の KdPolygon::Draw(line) を流用する場合、頂点データを書き換える必要がある。

		// --- 描画の実行 ---
		KdMatrix mW = request.m_matrix;

		// KdColor(float4) を UINT(0xAABBGGRR) に変換
		UINT packedColor =
			((UINT)(request.m_color.w * 255) << 24) |
			((UINT)(request.m_color.z * 255) << 16) |
			((UINT)(request.m_color.y * 255) << 8) |
			((UINT)(request.m_color.x * 255));

		switch (request.m_type)
		{
		case DebugShape::Line:
			// ラインは始点と終点が毎回違うため、ポリゴンをその都度再構築
			m_linePoly->Release();
			m_linePoly->AddVertex(request.m_p1, { 0,0 }, packedColor);
			m_linePoly->AddVertex(request.m_p2, { 0,0 }, packedColor);
			GRAPHICSDATA.m_cbPerDraw->EditCB().mW = KdMatrix::Identity; // ワールド空間で指定されている前提
			GRAPHICSDATA.m_cbPerDraw->WriteWorkData();
			m_linePoly->Draw(KdPolygon::DrawType::line);
			break;

		case DebugShape::Sphere:
			GRAPHICSDATA.m_cbPerDraw->EditCB().mW = mW;
			GRAPHICSDATA.m_cbPerDraw->WriteWorkData();
			// 色を反映させるために、都度頂点を生成し直す
			m_spherePoly->Release();
			m_sphereShape->SetColor(packedColor);
			m_sphereShape->ReCreate();
			m_sphereShape->CreateVertex(m_spherePoly);
			m_spherePoly->Draw(KdPolygon::DrawType::line);
			break;

		case DebugShape::Box:
			GRAPHICSDATA.m_cbPerDraw->EditCB().mW = mW;
			GRAPHICSDATA.m_cbPerDraw->WriteWorkData();
			m_boxPoly->Release();
			m_boxShape->SetColor(packedColor);
			m_boxShape->ReCreate();
			m_boxShape->CreateVertex(m_boxPoly);
			m_boxPoly->Draw(KdPolygon::DrawType::line);
			break;

		case DebugShape::Capsule:
			GRAPHICSDATA.m_cbPerDraw->EditCB().mW = mW;
			GRAPHICSDATA.m_cbPerDraw->WriteWorkData();
			m_capsulePoly->Release();
			m_capsuleShape->SetColor(packedColor);
			m_capsuleShape->ReCreate();
			m_capsuleShape->CreateVertex(m_capsulePoly);
			m_capsulePoly->Draw(KdPolygon::DrawType::line);
			break;
		}
	}
}

void KdDebugDrawer::Clear()
{
	m_drawRequests.clear();
}

// 図形追加
void KdDebugDrawer::AddDebugLine(const KdVector3& p1, const KdVector3& p2, const KdColor& color, float duration, bool ignoreDepth)
{
	DebugShape req;
	req.m_type = DebugShape::Line;
	req.m_p1 = p1;
	req.m_p2 = p2;
	req.m_color = color;
	req.m_lifeTime = duration;
	req.m_ignoreDepth = ignoreDepth;
	m_drawRequests.push_back(req);
}

void KdDebugDrawer::AddDebugSphere(const KdVector3& pos, float radius, const KdColor& color, float duration, bool ignoreDepth)
{
	DebugShape req;
	req.m_type = DebugShape::Sphere;
	req.m_matrix = KdMatrix::CreateScale(radius) * KdMatrix::CreateTranslation(pos);
	req.m_color = color;
	req.m_lifeTime = duration;
	req.m_ignoreDepth = ignoreDepth;
	m_drawRequests.push_back(req);
}

void KdDebugDrawer::AddDebugBox(const KdVector3& pos, const KdVector3& extents, const KdQuaternion& rotation, const KdColor& color, float duration, bool ignoreDepth)
{
	DebugShape req;
	req.m_type = DebugShape::Box;
	// extentsは半径(0.5)に対する倍率とする
	req.m_matrix = KdMatrix::CreateScale(extents * 2.0f) * KdMatrix::CreateFromQuaternion(rotation) * KdMatrix::CreateTranslation(pos);
	req.m_color = color;
	req.m_lifeTime = duration;
	req.m_ignoreDepth = ignoreDepth;
	m_drawRequests.push_back(req);
}

void KdDebugDrawer::AddDebugBox(const KdMatrix& world, const KdVector3& extents, const KdColor& color, float duration, bool ignoreDepth)
{
	DebugShape req;
	req.m_type = DebugShape::Box;
	req.m_matrix = KdMatrix::CreateScale(extents * 2.0f) * world;
	req.m_color = color;
	req.m_lifeTime = duration;
	req.m_ignoreDepth = ignoreDepth;
	m_drawRequests.push_back(req);
}

void KdDebugDrawer::AddDebugCapsule(const KdVector3& pos, float radius, float height, const KdQuaternion& rotation, const KdColor& color, float duration, bool ignoreDepth)
{
	DebugShape req;
	req.m_type = DebugShape::Capsule;
	// 単位カプセル(R=1, H=4)に合わせたスケール
	req.m_matrix = KdMatrix::CreateScale(radius) * KdMatrix::CreateFromQuaternion(rotation) * KdMatrix::CreateTranslation(pos);
	// 高さは半径スケーリングとは別に調整が必要だが、簡易的に半径スケーリングのみとする。
	// 正確にはシェイプ自体の高さを変える必要があるため、デバッグ用として割り切る。
	req.m_color = color;
	req.m_lifeTime = duration;
	req.m_ignoreDepth = ignoreDepth;
	m_drawRequests.push_back(req);
}
