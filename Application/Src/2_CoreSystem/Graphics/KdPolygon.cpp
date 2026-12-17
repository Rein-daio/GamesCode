#include "KdPolygon.h"

KdPolygon::KdPolygon()
{
}

KdPolygon::~KdPolygon()
{
	Release();
}

void KdPolygon::InitShader()
{
	auto shader = KdShaderManager::GetInstance().GetShader("Unlit");

	if (shader == nullptr)
	{
		shader = std::make_shared<KdShader>();

		shader->LoadShaderAndSetPass("Assets/Shader/UnlitShader", "PrimitiveShader.hlsl",
			KdShader::PassTags::Forward, "Default", "VS", "PS", "");

		KdShaderManager::GetInstance().AddShader("Unlit", shader);
	}
}

void KdPolygon::Initialize()
{
	Release();

	// シェーダーが存在しない場合は読み込み
	InitShader();

	auto shader = KdShaderManager::GetInstance().GetShader("Unlit");
	if (shader)
	{
		m_material = shader->CreateMaterial();
	}

	// 初期表示として四角形を作成（ユーザーの AddVertex による自由変更を妨げない）
	AddVertex({ -0.5f,  0.5f, 0.0f }, { 0.0f, 0.0f });
	AddVertex({  0.5f,  0.5f, 0.0f }, { 1.0f, 0.0f });
	AddVertex({ -0.5f, -0.5f, 0.0f }, { 0.0f, 1.0f });
	AddVertex({  0.5f, -0.5f, 0.0f }, { 1.0f, 1.0f });
}

void KdPolygon::Release()
{
	m_vertexBuffer.Release();
	m_vertices.clear();
	m_isDirty = true;
}

void KdPolygon::AddVertex(const KdVector3& pos, const KdVector2& uv, unsigned int color)
{
	m_vertices.push_back({ pos, uv, color });
	m_isDirty = true;
}

void KdPolygon::Draw(DrawType type, KdMaterial* pMaterial)
{
	if (m_vertices.empty()) return;

	// バッファが未作成、または更新されている場合はGPUへ転送
	if (m_isDirty || !m_vertexBuffer.IsCreated())
	{
		WriteBuffer();
	}

	KdMaterial* drawMat = (pMaterial != nullptr) ? pMaterial : m_material.get();
	if (drawMat == nullptr) { return; }

	drawMat->SetToDevice(0); // シェーダーとマテリアルをセット

	// 頂点バッファをセット（フレームワークの自動レイアウトに合わせて構成）
	// Slot0: Position, Slot1: UV, Slot4: Color
	uint32_t strides[5] = { sizeof(Vertex), sizeof(Vertex), 0, 0, sizeof(Vertex) };
	uint32_t offsets[5] = { 0, sizeof(KdVector3), 0, 0, sizeof(KdVector3) + sizeof(KdVector2) };
	
	ID3D11Buffer* buffers[5] = { 
		m_vertexBuffer.GetBuffer().Get(), 
		m_vertexBuffer.GetBuffer().Get(),
		nullptr,
		nullptr,
		m_vertexBuffer.GetBuffer().Get() 
	};
	D3D.GetDevContext()->IASetVertexBuffers(0, 5, buffers, strides, offsets);

	// トポロジー設定
	if (type == DrawType::triangle)
	{
		D3D.GetDevContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
	}
	else if (type == DrawType::line)
	{
		D3D.GetDevContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
	}

	// 描画実行
	D3D.GetDevContext()->Draw((UINT)m_vertices.size(), 0);
}

void KdPolygon::WriteBuffer()
{
	if (m_vertices.empty()) return;

	uint32_t bufSize = sizeof(Vertex) * (uint32_t)m_vertices.size();
	
	// 十分なバッファがある場合
	if (m_vertexBuffer.IsCreated() && m_vertexBuffer.GetBufferSize() >= bufSize)
	{
		m_vertexBuffer.WriteData(m_vertices.data(), bufSize);
	}
	else
	{
		// 新規作成
		D3D11_SUBRESOURCE_DATA srd = {};
		srd.pSysMem = m_vertices.data();
		m_vertexBuffer.Create(D3D11_BIND_VERTEX_BUFFER, bufSize, D3D11_USAGE_DEFAULT, 0, &srd);
	}

	m_isDirty = false;
}

