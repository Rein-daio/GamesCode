#include "KdPrimitiveRenderer.h"
#include "Editor/KdEditorData.h"
#include "2_CoreSystem/Graphics/KdPolygon.h"

SetClassAssembly(KdPrimitiveRenderer, "Component");

bool KdPrimitiveRenderer::LineShape::CreateVertex
                    (std::shared_ptr<KdPolygon> poly)
{
    if( poly == nullptr ){return false;}
    // ラインになっているかどうか
    if( IsEstablished() == false){return false;}
    // すでに最新の状態
    if( m_isCreated == true ){return false;}

    // 頂点の作成--------------------------->
    poly->Release(); // ポリゴンデータの破棄

    // 登録最初の点 = 原点(0,0,0)スタート
    poly->AddVertex(
        KdVector3(0,0,0), KdVector2(0, 0), m_color);

    // ２点目以降は登録されている点全て
    for(auto& p : m_points)
    {
        poly->AddVertex( p, KdVector2(0, 0), m_color );
    }
    // <---------------------------頂点の作成

    m_isCreated = true; // 最新の状態になったフラグ
    return true;
}

bool KdPrimitiveRenderer::LineShape::IsEstablished()
{
    // 点として登録されていない
    if (m_points.size() <= 0 ){ return false; }

    return true;
}

// ライン描画のエディタ用設定
void KdPrimitiveRenderer::LineShape::Editor_ImGui()
{
    // 現在のポイント一覧
    if( ImGui::TreeNode("Points") )
    {
        int cnt = 0;
        for(auto& p : m_points)
        {
            ImGui::Text("%f,%f,%f", p.x, p.y, p.z);
        }
        ImGui::TreePop();
    }

    // ポイントの新規追加
    static KdVector3 vDir = { 0, 0, 1};
    static float length = 1.0f;
    ImGui::DragFloat3(u8"伸ばす方向", &vDir.x, 0.01f);
    ImGui::DragFloat(u8"伸ばす長さ", &length, 0.01f);
    if( ImGui::Button(u8"新規ポイント作成") )
    {
        AddPoint( vDir, length);
    }
}

UINT KdPrimitiveRenderer::LineShape::AddPoint(const KdVector3& dir, float length)
{
    // 新規ポイントを登録してよいか
    if( dir.Length() <= 0 ){return (UINT)m_points.size();}
    if( length <= 0){ return (UINT)m_points.size(); }

    // 開始地点 = 登録された最後のポイント
    KdVector3 vStart = {0,0,0};
    if(m_points.size() > 0)
    {
        vStart = *(m_points.end() - 1); // 登録された最後の要素
    }

    // 追加する場所を計算
    auto d = dir;
    d.Normalize();
    KdVector3 vEnd = vStart + (d * length);
    m_points.push_back(vEnd);

    // 次の描画で頂点の作成
    ReCreate();

    // 現在の頂点数を返す
    return (UINT)m_points.size();
}

void KdPrimitiveRenderer::Start()
{
	// 既にデシリアライズ等で生成されている場合は初期化しない
	if (m_polygon == nullptr)
	{
		m_polygon = std::make_shared<KdPolygon>();
		m_polygon->Initialize();
	}
}

void KdPrimitiveRenderer::PreDraw()
{
    if( m_enable == false )     {return;}
    if( m_polygon == nullptr)   {return;}
    if( m_shape == nullptr)     {return;}
    if( m_shape->IsEstablished() == false){return;}

    // 何らかの変更があった場合は頂点を作成
    m_shape->CreateVertex(m_polygon);

    // 描画登録
    KdFramework::GetInstance().m_renderingData.
        m_currentScreenData->m_drawList.push_back(this);
}

void KdPrimitiveRenderer::Draw(bool opaque, KdShader::PassTags passTag)
{
	if (!GRAPHICSDATA.m_isDebugRenderingEnabled) return;

	// 影用の描画
	if (passTag == KdShader::PassTags::ShadowCaster)
	{
		return;
	}

    // 描画場所設定
    KdMatrix mW = GetGameObject()->GetTransform()->GetWorldMatrix();
    
    // 図形ごとのローカルオフセットを適用
    if (m_shape)
    {
        mW = KdMatrix::CreateTranslation(
            m_shape->m_localOffset.x, 
            m_shape->m_localOffset.y, 
            m_shape->m_localOffset.z) * mW;
    }

    GRAPHICSDATA.m_cbPerDraw->EditCB().mW = mW;
    GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

    // 描画
    m_polygon->Draw(KdPolygon::DrawType::line);
}

void KdPrimitiveRenderer::Editor_ImGui()
{
    KdComponent::Editor_ImGui();

    // 図形がまだ確定していない
    if(m_shape == nullptr)
    {
        static ShapeTypes sel = None;// 選択された図形
        // 図形の選択
        if(ImGui::BeginListBox(u8"作成する図形"))
        {
            if( ImGui::Selectable(u8"Line") )   { sel = Line; }
            if( ImGui::Selectable(u8"Sphere") ) { sel = Sphere; }
            if( ImGui::Selectable(u8"Box") )    { sel = Box; }
            if( ImGui::Selectable(u8"Capsule") ){ sel = Capsule; }
            ImGui::EndListBox();
        }
        // 新規作成ボタン
        if( sel != None && ImGui::Button(u8"図形作成") )
        {
            // 図形作成
            CreateShape(sel);
        }
    }
    // すでに図形が作成された
    else
    {
        // 表示している図形
        ImGui::Text( m_shape->GetName().c_str() );

        // ラインの色選択
        static KdVector3 color = {1,1,1};
        if( ImGui::ColorEdit3(u8"ラインの色", &color.x) )
        {
            //color(0-1) を 0xFF ZZ YY XX (0-255) に変換
            UINT nc = 
             (UINT)(color.x * 255) +
             ((UINT)(color.y * 255) << 8) +
             ((UINT)(color.z * 255) << 16) +
             (0xFF << 24);
            m_shape->SetColor(nc);
        }

        // 図形ごとの詳細設定を表示
        m_shape->Editor_ImGui();
    }
}

bool KdPrimitiveRenderer::CreateShape(ShapeTypes type)
{
    std::shared_ptr<ShapeBase> shape = nullptr;
    switch(type)
    {
    case Line:   shape = std::make_shared<LineShape>(); break;
    case Sphere: shape = std::make_shared<SphereShape>(); break;
    case Box:    shape = std::make_shared<BoxShape>(); break;
    case Capsule:shape = std::make_shared<CapsuleShape>(); break;
    }

    // 作成失敗 or まだどういう図形か指定がない
    if(shape == nullptr){return false;}

    // 描画図形として登録
    SetShape(shape);
    m_shapeType = type;// IDを記録しておく

    return true;
}

void KdPrimitiveRenderer::SetShape(std::shared_ptr<ShapeBase> shape)
{
    if(shape == nullptr){ return; }

    // 渡された図形を登録
    m_shape = shape;
    m_shape->ReCreate();
}

bool KdPrimitiveRenderer::SphereShape::CreateVertex
                                    (std::shared_ptr<KdPolygon> poly)
{
    if(poly == nullptr){return false;}
    if(m_isCreated == true){return false;}
    if(IsEstablished()== false){return false;}

    poly->Release(); // 頂点をリセット

    // Z方向へ真っ直ぐ半径分ずらした行列
    KdMatrix toZ;
    toZ = KdMatrix::CreateTranslation(0, 0, m_diameter / 2.0f);

    // １回の回転行列(360/分割数)
    KdMatrix rot[3];
    rot[0] = KdMatrix::CreateRotationX( 360.0f/ m_divisions * KdDeg2Rad);
    rot[1] = KdMatrix::CreateRotationY( 360.0f/ m_divisions * KdDeg2Rad);
    rot[2] = KdMatrix::CreateRotationZ( 360.0f/ m_divisions * KdDeg2Rad);

    // 最初の１点
    poly->AddVertex(
            KdVector3(toZ._41, toZ._42, toZ._43), KdVector2(0,0), m_color);
    // Y軸で１周
    for(int cnt = 0; cnt < m_divisions; cnt++)
    {
        toZ= toZ * rot[1];
        poly->AddVertex(KdVector3(toZ._41, toZ._42, toZ._43), KdVector2(0, 0), m_color);
    }
    // X軸で1/4周
    for (int cnt = 0; cnt < m_divisions/4; cnt++)
    {
        toZ = toZ * rot[0];
        poly->AddVertex(KdVector3(toZ._41, toZ._42, toZ._43), KdVector2(0, 0), m_color);
    }
    // Z軸で１周
    for (int cnt = 0; cnt < m_divisions; cnt++)
    {
        toZ = toZ * rot[2];
        poly->AddVertex(KdVector3(toZ._41, toZ._42, toZ._43), KdVector2(0, 0), m_color);
    }

    // X軸で3/4周
    for (int cnt = 0; cnt < m_divisions * 3/4; cnt++)
    {
        toZ = toZ * rot[0];
        poly->AddVertex(KdVector3(toZ._41, toZ._42, toZ._43), KdVector2(0, 0), m_color);
    }

    m_isCreated = true;
    return true;
}

// 描画してよいかどうか
bool KdPrimitiveRenderer::SphereShape::IsEstablished()
{
    if(m_diameter <= 0){return false;}
    return true;
}

void KdPrimitiveRenderer::SphereShape::Editor_ImGui()
{
}

bool KdPrimitiveRenderer::BoxShape::CreateVertex(std::shared_ptr<KdPolygon> poly)
{
    if(poly == nullptr){return false;}
    if(m_isCreated == true){return false;}
    if(IsEstablished() == false){return false;}

    poly->Release(); // 頂点をリセット

    KdVector3 p[8] = {
        { m_extents.x,  m_extents.y,  m_extents.z}, // 0
        {-m_extents.x,  m_extents.y,  m_extents.z}, // 1
        {-m_extents.x, -m_extents.y,  m_extents.z}, // 2
        { m_extents.x, -m_extents.y,  m_extents.z}, // 3
        { m_extents.x,  m_extents.y, -m_extents.z}, // 4
        {-m_extents.x,  m_extents.y, -m_extents.z}, // 5
        {-m_extents.x, -m_extents.y, -m_extents.z}, // 6
        { m_extents.x, -m_extents.y, -m_extents.z}  // 7
    };

    // 一筆書きで全てのワイヤーフレームエッジを描画するインデックス順序
    int indices[] = {
        0, 1, 2, 3, 0, 4, 5, 1, 5, 6, 2, 6, 7, 3, 7, 4
    };

    for(int idx : indices)
    {
        poly->AddVertex(p[idx], KdVector2(0,0), m_color);
    }

    m_isCreated = true;
    return true;
}

bool KdPrimitiveRenderer::BoxShape::IsEstablished()
{
    return true;
}

void KdPrimitiveRenderer::BoxShape::Editor_ImGui()
{
    if (ImGui::DragFloat3(u8"サイズ", &m_extents.x, 0.01f, 0.0f)) { ReCreate(); }
}

bool KdPrimitiveRenderer::CapsuleShape::CreateVertex(std::shared_ptr<KdPolygon> poly)
{
    if (poly == nullptr) { return false; }
    if (m_isCreated == true) { return false; }
    if (IsEstablished() == false) { return false; }

    poly->Release();

    float h_cyl = m_height - (m_radius * 2.0f);
    if (h_cyl < 0) h_cyl = 0;
    float half_h = h_cyl * 0.5f;

    // 分割ごとの回転
    float delta = 360.0f / m_divisions * KdDeg2Rad;

    auto AddCircle = [&](float y) {
        for (int i = 0; i <= m_divisions; ++i) {
            float ang = i * delta;
            poly->AddVertex({ cosf(ang) * m_radius, y, sinf(ang) * m_radius }, { 0,0 }, m_color);
        }
    };

    // 下の円
    AddCircle(-half_h);
    // 上の円
    AddCircle(half_h);

    // 縦の線 4本
    for (int i = 0; i < 4; ++i) {
        float ang = i * 90.0f * KdDeg2Rad;
        float s = sinf(ang) * m_radius;
        float c = cosf(ang) * m_radius;
        poly->AddVertex({ c, -half_h, s }, { 0,0 }, m_color);
        poly->AddVertex({ c,  half_h, s }, { 0,0 }, m_color);
    }

    // 上下のキャップ (簡易的に縦の円弧を2つ描画)
    auto AddArc = [&](float y_offset, bool isTop) {
        for (int i = 0; i <= m_divisions / 2; ++i) {
            float ang = (isTop ? 0.0f : 180.0f) * KdDeg2Rad + (i * delta);
            poly->AddVertex({ cosf(ang) * m_radius, y_offset + sinf(ang) * m_radius, 0 }, { 0,0 }, m_color);
        }
        for (int i = 0; i <= m_divisions / 2; ++i) {
            float ang = (isTop ? 0.0f : 180.0f) * KdDeg2Rad + (i * delta);
            poly->AddVertex({ 0, y_offset + sinf(ang) * m_radius, cosf(ang) * m_radius }, { 0,0 }, m_color);
        }
    };

    AddArc(half_h, true);
    AddArc(-half_h, false);

    m_isCreated = true;
    return true;
}

bool KdPrimitiveRenderer::CapsuleShape::IsEstablished()
{
    return m_radius > 0 && m_height > 0;
}

void KdPrimitiveRenderer::CapsuleShape::Editor_ImGui()
{
	if (ImGui::DragFloat(u8"半径", &m_radius, 0.01f, 0.0f)) { ReCreate(); }
	if (ImGui::DragFloat(u8"高さ", &m_height, 0.01f, 0.0f)) { ReCreate(); }
}

void KdPrimitiveRenderer::ShapeBase::Deserialize(const nlohmann::json& jsonData)
{
	KdJsonUtility::GetValue(jsonData, "Color", &m_color);
	KdJsonUtility::GetArray(jsonData, "LocalOffset", &m_localOffset.x, 3);
}

void KdPrimitiveRenderer::ShapeBase::Serialize(nlohmann::json& outJson) const
{
	outJson["Color"] = m_color;
	outJson["LocalOffset"] = KdJsonUtility::CreateArray(&m_localOffset.x, 3);
}

void KdPrimitiveRenderer::LineShape::Deserialize(const nlohmann::json& jsonData)
{
	ShapeBase::Deserialize(jsonData);
	m_points.clear();
	auto it = jsonData.find("Points");
	if (it != jsonData.end() && it->is_array())
	{
		for (auto& pJson : *it)
		{
			KdVector3 p;
			p.x = pJson[0].get<float>();
			p.y = pJson[1].get<float>();
			p.z = pJson[2].get<float>();
			m_points.push_back(p);
		}
	}
	ReCreate();
}

void KdPrimitiveRenderer::LineShape::Serialize(nlohmann::json& outJson) const
{
	ShapeBase::Serialize(outJson);
	auto pointsJson = nlohmann::json::array();
	for (auto& p : m_points)
	{
		pointsJson.push_back(KdJsonUtility::CreateArray(&p.x, 3));
	}
	outJson["Points"] = pointsJson;
}

void KdPrimitiveRenderer::SphereShape::Deserialize(const nlohmann::json& jsonData)
{
	ShapeBase::Deserialize(jsonData);
	KdJsonUtility::GetValue(jsonData, "Diameter", &m_diameter);
	KdJsonUtility::GetValue(jsonData, "Divisions", &m_divisions);
	ReCreate();
}

void KdPrimitiveRenderer::SphereShape::Serialize(nlohmann::json& outJson) const
{
	ShapeBase::Serialize(outJson);
	outJson["Diameter"] = m_diameter;
	outJson["Divisions"] = m_divisions;
}

void KdPrimitiveRenderer::BoxShape::Deserialize(const nlohmann::json& jsonData)
{
	ShapeBase::Deserialize(jsonData);
	KdJsonUtility::GetArray(jsonData, "Extents", &m_extents.x, 3);
	ReCreate();
}

void KdPrimitiveRenderer::BoxShape::Serialize(nlohmann::json& outJson) const
{
	ShapeBase::Serialize(outJson);
	outJson["Extents"] = KdJsonUtility::CreateArray(&m_extents.x, 3);
}

void KdPrimitiveRenderer::CapsuleShape::Deserialize(const nlohmann::json& jsonData)
{
	ShapeBase::Deserialize(jsonData);
	KdJsonUtility::GetValue(jsonData, "Radius", &m_radius);
	KdJsonUtility::GetValue(jsonData, "Height", &m_height);
	KdJsonUtility::GetValue(jsonData, "Divisions", &m_divisions);
	ReCreate();
}

void KdPrimitiveRenderer::CapsuleShape::Serialize(nlohmann::json& outJson) const
{
	ShapeBase::Serialize(outJson);
	outJson["Radius"] = m_radius;
	outJson["Height"] = m_height;
	outJson["Divisions"] = m_divisions;
}

void KdPrimitiveRenderer::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	auto itType = jsonData.find("ShapeType");
	if (itType != jsonData.end())
	{
		int type = itType->get<int>();
		if (CreateShape((ShapeTypes)type))
		{
			auto itData = jsonData.find("ShapeData");
			if (itData != jsonData.end())
			{
				m_shape->Deserialize(*itData);
			}
		}
	}
}

void KdPrimitiveRenderer::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	outJson["ShapeType"] = (int)m_shapeType;
	if (m_shape)
	{
		nlohmann::json shapeData = nlohmann::json::object();
		m_shape->Serialize(shapeData);
		outJson["ShapeData"] = shapeData;
	}
}
