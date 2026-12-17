#include "KdTextComponent.h"
#include "../../KdFramework.h"
#include "../../../2_CoreSystem/Graphics/KdGraphicsData.h"
#include "../../../2_CoreSystem/Graphics/Shader/KdShaderManager.h"
#include "../../../2_CoreSystem/ResourceManager/KdAssetManager.h"
#include "../../../2_CoreSystem/Graphics/KdFont.h"
#include "../../../2_CoreSystem/Graphics/KdPolygon.h"
#include "../../../2_CoreSystem/Math/KdMath.h"
#include "../../../2_CoreSystem/Graphics/KdDirect3D.h"
#include "../../../2_CoreSystem/Graphics/KdGraphicsData.h"
#include "../../../2_CoreSystem/ResourceManager/KdResourceManager.h"
#include "imgui/imgui.h"
#include <algorithm>
#include <fstream>

SetClassAssembly(KdTextComponent, "Component/UI");

// セッション内で最後に使用したフォントを共有する領域
std::string KdTextComponent::s_lastUsedFontGuid = "";

void KdTextComponent::Awake()
{
	// マテリアルの生成（SDFTextShaderを使用）
	if (m_material == nullptr)
	{
		auto shader = KdShaderManager::GetInstance().GetShader("SDFTextShader");
		if (shader == nullptr) { shader = KdShaderManager::GetInstance().GetShader("Unlit"); }

		if (shader)
		{
			m_material = shader->CreateMaterial();
		}
	}

	// フォントの自動割当
	if (m_font == nullptr)
	{
		// 1. セッション内で最後に選んだフォントがあればそれを使う
		if (!s_lastUsedFontGuid.empty())
		{
			SetFont(s_lastUsedFontGuid);
		}
		
		// 2. まだ何も記憶していなければ、アセットフォルダ内の最初のフォントを使う
		if (m_font == nullptr)
		{
			auto fonts = KdAssetManager::GetInstance().GetAssetsByType("Font");
			if (!fonts.empty())
			{
				SetFont(fonts[0]->guid);
			}
		}
	}

	m_vertexBuffer = std::make_unique<KdBuffer>();
	m_indexBuffer = std::make_unique<KdBuffer>();

	UpdateMesh();
}

void KdTextComponent::PreDraw()
{
	if (IsEnable() == false) { return; }
	if (!m_vertexBuffer || !m_vertexBuffer->IsCreated()) { return; }

	// UI描画リストに登録
	KdFramework::GetInstance().m_renderingData.m_currentScreenData->m_drawList.push_back(this);
}

void KdTextComponent::Draw(bool opaque, KdShader::PassTags passTag)
{
	if (passTag != KdShader::PassTags::Sprite) { return; } // TODO: 専用タグ(Text等)を作るのもあり
	if (opaque == true) { return; }
	if (!m_vertexBuffer || m_vertexCount == 0) { return; }

	KdMatrix mW = GetGameObject()->GetTransform()->GetWorldMatrix();

	// 定数バッファの更新・設定 (マテリアル側で処理される想定、またはUI用描画パイプラインから渡される)
	// UIパイプラインでは cbPerUI は事前にセットされている前提。
	
	// マテリアルのセット
	if (m_material)
	{
		// テキスト色等はマテリアルを通して渡すのが理想ですが、現状は頂点カラーかPerUIで渡すか。
		// KdSpriteImageと同様にCBPerUI等の色をセットしてもよいですが、
		// m_color と m_outlineColor はカスタムシェーダーのパラメータにしたい所です。
		// とりあえず今回はマテリアルのバッファを使わずに頂点カラーで m_color を適用します。
		
		// マテリアル適用 （設定されているg_colorTexにフォントテクスチャを入れる）
		if (m_font && m_font->GetTexture())
		{
			m_material->SetTexture(0, "g_colorTex", m_font->GetTexture());
			// サンプラーをClampに設定して隣の文字の回り込み（ノイズ）を防ぐ
			KdGraphicsData::GetInstance().m_ss_Linear_Clamp->SetToDevice(0);
		}
		
		// アウトライン情報をMaterialData経由で渡す (もし変数が存在すれば)
		m_material->SetValue(0, "OutlineWidth", m_outlineWidth);
		m_material->SetValue(0, "OutlineColor", m_outlineColor);

		if (m_material->SetToDevice(0) == false) return;
	}

	// 描画ステート設定 (Cull/Depth/Blend)
	KdGraphicsData::GetInstance().m_rs_CullNone->SetToDevice();
	KdGraphicsData::GetInstance().m_ds_ZDisable_ZWriteDisable->SetToDevice();
	KdGraphicsData::GetInstance().m_bs_Alpha->SetToDevice();

	// 行列・色の転送
	// 1. ワールド行列 (cbPerDraw: Slot 1)
	// 名前指定(Handle)ではなく直接代入を行うことで、名前のミスマッチやリフレクション未解決を完全に防ぐ
	auto& cbDraw = GRAPHICSDATA.m_cbPerDraw->EditCB();
	cbDraw.mW = mW;
	GRAPHICSDATA.m_cbPerDraw->WriteWorkData();
	GRAPHICSDATA.m_cbPerDraw->SetVS(1); 

	// 2. UI設定 (cbPerUI: Slot 10)
	// フレームワーク標準の仮想解像度(1920x1080)ベースで描画することで、ウィンドウリサイズ時にスケールするようにする
	float virtualW = 1920.0f;
	float virtualH = 1080.0f;
	
	// 正投影行列(mP)を仮想解像度から作成 (左上(0,0), 右下(W,H)の座標系)
	DirectX::XMMATRIX mUIP = DirectX::XMMatrixOrthographicOffCenterLH(0, virtualW, virtualH, 0, 0, 1.0f);

	// 直接バッファの構造体に代入
	auto& cbUI = GRAPHICSDATA.m_cbPerUI->EditCB();
	cbUI.mP = mUIP; // CBPerUI内の構造体メンバ名は「mP」
	cbUI.mColor = Math::Color(1, 1, 1, 1);
	cbUI.mScreenRes = Math::Vector2(virtualW, virtualH);

	GRAPHICSDATA.m_cbPerUI->WriteWorkData();
	GRAPHICSDATA.m_cbPerUI->SetVS(10);
	GRAPHICSDATA.m_cbPerUI->SetPS(10);

	// 頂点バッファとインデックスバッファのセット
	// 頂点バッファをセット（フレームワークの自動レイアウトに合わせて構成）
	// Slot0: Position, Slot1: UV, Slot4: Color
	uint32_t strides[5] = { sizeof(KdPolygon::Vertex), sizeof(KdPolygon::Vertex), 0, 0, sizeof(KdPolygon::Vertex) };
	uint32_t offsets[5] = { 0, sizeof(Math::Vector3), 0, 0, sizeof(Math::Vector3) + sizeof(Math::Vector2) };
	
	ID3D11Buffer* buffers[5] = { 
		m_vertexBuffer->GetBuffer().Get(), 
		m_vertexBuffer->GetBuffer().Get(),
		nullptr,
		nullptr,
		m_vertexBuffer->GetBuffer().Get() 
	};
	D3D.GetDevContext()->IASetVertexBuffers(0, 5, buffers, strides, offsets);
	D3D.GetDevContext()->IASetIndexBuffer(m_indexBuffer->GetBuffer().Get(), DXGI_FORMAT_R32_UINT, 0);

	D3D.GetDevContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// 描画実行
	D3D.GetDevContext()->DrawIndexed(m_indexCount, 0, 0);
}

void KdTextComponent::Deserialize(const nlohmann::json& jsonObj)
{
	KdRendererComponent::Deserialize(jsonObj);

	KdJsonUtility::GetValue(jsonObj, "Text", &m_text);
	KdJsonUtility::GetArray(jsonObj, "Color", &m_color.x, 4);
	KdJsonUtility::GetValue(jsonObj, "FontSize", &m_fontSize);
	KdJsonUtility::GetArray(jsonObj, "Pivot", &m_pivot.x, 2);

	KdJsonUtility::GetValue(jsonObj, "OutlineWidth", &m_outlineWidth);
	KdJsonUtility::GetArray(jsonObj, "OutlineColor", &m_outlineColor.x, 4);

	if (jsonObj.contains("FontGuid"))
	{
		m_font = KdResourceManager::GetInstance().LoadAssetWithGuid<KdFont>(jsonObj["FontGuid"].get<std::string>());
	}

	if (jsonObj.contains("Material"))
	{
		if (m_material == nullptr)
		{
			auto shader = KdShaderManager::GetInstance().GetShader("SDFTextShader");
			if (shader == nullptr) { shader = KdShaderManager::GetInstance().GetShader("Unlit"); }
			if (shader)
			{
				m_material = shader->CreateMaterial();
			}
		}

		if (m_material)
		{
			m_material->Deserialize(jsonObj["Material"]);
		}
	}

	UpdateMesh();
}

void KdTextComponent::Serialize(nlohmann::json& outJson) const
{
	KdRendererComponent::Serialize(outJson);

	outJson["Text"] = m_text;
	outJson["Color"] = KdJsonUtility::CreateArray(&m_color.x, 4);
	outJson["FontSize"] = m_fontSize;
	outJson["Pivot"] = KdJsonUtility::CreateArray(&m_pivot.x, 2);

	outJson["OutlineWidth"] = m_outlineWidth;
	outJson["OutlineColor"] = KdJsonUtility::CreateArray(&m_outlineColor.x, 4);

	if (m_font)
	{
		std::string guid = KdAssetManager::GetInstance().GetGuidWithFilePath(m_font->GetFilepath());
		if (!guid.empty())
		{
			outJson["FontGuid"] = guid;
		}
	}

	if (m_material)
	{
		nlohmann::json matJson;
		m_material->Serialize(matJson);
		outJson["Material"] = matJson;
	}
}

void KdTextComponent::SetText(const std::string& text)
{
	if (m_text != text)
	{
		m_text = text;
		UpdateMesh();
	}
}

void KdTextComponent::SetFont(const std::shared_ptr<KdFont>& font)
{
	if (m_font != font)
	{
		m_font = font;
		UpdateMesh();
	}
}

void KdTextComponent::SetFont(const std::string& assetGuidOrPath)
{
	// GUIDまたはパスからフォントをロード
	std::shared_ptr<KdFont> font = KdResourceManager::GetInstance().LoadAssetWithGuid<KdFont>(assetGuidOrPath);
	if (!font)
	{
		font = KdResourceManager::GetInstance().LoadAsset<KdFont>(assetGuidOrPath);
	}
	
	if (font)
	{
		SetFont(font);
		
		// 最後に使用したフォントとして記憶（自動設定用）
		s_lastUsedFontGuid = KdAssetManager::GetInstance().GetGuidWithFilePath(font->GetFilepath());
	}
}

void KdTextComponent::CopyFontAndMaterialFrom(const KdTextComponent& src)
{
	if (src.m_font) m_font = src.m_font;
	if (src.m_material) m_material = src.m_material->Clone();
	UpdateMesh();
}

void KdTextComponent::UpdateMesh()
{
	if (!m_font || !m_vertexBuffer || !m_indexBuffer)
	{
		m_vertexCount = 0;
		m_indexCount = 0;
		return;
	}

	if (m_text.empty())
	{
		m_vertexCount = 0;
		m_indexCount = 0;
		return;
	}

	auto tex = m_font->GetTexture();
	if (!tex) return;

	float texW = (float)tex->GetWidth();
	float texH = (float)tex->GetHeight();

	// 頂点構築用
	std::vector<KdPolygon::Vertex> vertices;
	std::vector<uint32_t> indices;

	// UTF-8からコードポイントへ
	auto codePoints = KdFont::ConvertUTF8ToCodePoints(m_text);
	
	// フォントの基本スケール
	float fontScale = m_fontSize / m_font->GetLineHeight();
	
	// 描画カーソル
	float cursorX = 0;
	float cursorY = 0; // ベースライン

	// 文字列の総幅や高さを計算してピボットを適用する場合の処理
	float totalWidth = 0.0f;
	float minY = 999999.0f;
	float maxY = -999999.0f;

	// UV座標の計算用定数
	float uvInset = 0.5f;

	for (uint32_t cp : codePoints)
	{
		if (cp == '\n')
		{
			cursorX = 0;
			cursorY += m_font->GetLineHeight() * fontScale; 
			continue;
		}

		auto* glyph = m_font->GetGlyph(cp);
		if (!glyph) continue;

		// 頂点位置の計算 (ピクセル単位, Y+は下方向)
		float left   = cursorX + glyph->xoffset * fontScale;
		float top    = cursorY + glyph->yoffset * fontScale; 
		float right  = left + glyph->width * fontScale;
		float bottom = top + glyph->height * fontScale;

		// UV座標の計算 (隣の文字を拾わないように 0.5ピクセル分内側に寄せる)
		float u0 = (float)(glyph->x + uvInset) / texW;
		float v0 = (float)(glyph->y + uvInset) / texH;
		float u1 = (float)(glyph->x + glyph->width - uvInset) / texW;
		float v1 = (float)(glyph->y + glyph->height - uvInset) / texH;

		// 矩形全体の範囲を記録 (ピボット用)
		totalWidth = std::max(totalWidth, right);
		minY = std::min(minY, top);
		maxY = std::max(maxY, bottom);

		int startIndex = (int)vertices.size();
		KdPolygon::Vertex v[4];

		// 頂点カラー
		uint32_t col = ((uint32_t)(m_color.w * 255.0f) << 24) |
					   ((uint32_t)(m_color.z * 255.0f) << 16) |
					   ((uint32_t)(m_color.y * 255.0f) << 8) |
					   ((uint32_t)(m_color.x * 255.0f));

		v[0].pos = { left,  top,    0.0f };
		v[0].uv = { u0, v0 };
		v[0].color = col;

		v[1].pos = { right, top,    0.0f };
		v[1].uv = { u1, v0 };
		v[1].color = col;

		v[2].pos = { left,  bottom, 0.0f };
		v[2].uv = { u0, v1 };
		v[2].color = col;

		v[3].pos = { right, bottom, 0.0f };
		v[3].uv = { u1, v1 };
		v[3].color = col;

		for (int i = 0; i < 4; ++i) vertices.push_back(v[i]);

		indices.push_back(startIndex + 0);
		indices.push_back(startIndex + 1);
		indices.push_back(startIndex + 2);
		indices.push_back(startIndex + 2);
		indices.push_back(startIndex + 1);
		indices.push_back(startIndex + 3);

		cursorX += glyph->xadvance * fontScale;
	}

	totalWidth = cursorX;
	float totalHeight = maxY - minY;

	// ピボットの適用
	// (ピボット 0:左上, 1:右下)
	float pivotOffsetX = -totalWidth * m_pivot.x;
	float pivotOffsetY = -maxY + totalHeight * m_pivot.y;

	for (auto& v : vertices)
	{
		v.pos.x += pivotOffsetX;
		v.pos.y += pivotOffsetY;
	}

	m_vertexCount = (int)vertices.size();
	m_indexCount = (int)indices.size();

	if (m_vertexCount > 0)
	{
		// 頂点バッファの更新 (動的確保)
		// バッファサイズが足りない場合は再生成
		UINT vSize = sizeof(KdPolygon::Vertex) * m_vertexCount;
		if (!m_vertexBuffer->IsCreated() || m_vertexBuffer->GetBufferSize() < vSize)
		{
			m_vertexBuffer->Create(D3D11_BIND_VERTEX_BUFFER, vSize, D3D11_USAGE_DYNAMIC, 0, nullptr);
		}
		m_vertexBuffer->WriteData(vertices.data(), vSize);

		UINT iSize = sizeof(uint32_t) * m_indexCount;
		if (!m_indexBuffer->IsCreated() || m_indexBuffer->GetBufferSize() < iSize)
		{
			m_indexBuffer->Create(D3D11_BIND_INDEX_BUFFER, iSize, D3D11_USAGE_DYNAMIC, 0, nullptr);
		}
		m_indexBuffer->WriteData(indices.data(), iSize);
	}
}

void KdTextComponent::Editor_ImGui()
{
	// 基底クラス（KdComponent）のGUI描画
	KdComponent::Editor_ImGui();

	if (ImGui::TreeNodeEx("Text Settings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		// Text
		char buf[1024];
		strcpy_s(buf, m_text.c_str());
		if (ImGui::InputText("Text", buf, sizeof(buf)))
		{
			SetText(buf);
		}

		// FontSize
		if (ImGui::DragFloat("Font Size", &m_fontSize, 1.0f, 1.0f, 512.0f))
		{
			UpdateMesh();
		}

		// Color
		if (ImGui::ColorEdit4("Color", &m_color.x))
		{
			UpdateMesh();
		}

		// Pivot
		if (ImGui::SliderFloat2("Pivot", &m_pivot.x, 0.0f, 1.0f))
		{
			UpdateMesh();
		}

		ImGui::Separator();
		ImGui::Text("SDF Appearance");

		// Outline
		ImGui::SliderFloat("Outline Width", &m_outlineWidth, 0.0f, 0.5f);
		ImGui::ColorEdit4("Outline Color", &m_outlineColor.x);

		ImGui::Separator();

		// Font Asset Selection
		std::string fontName = m_font ? m_font->GetFilepath() : "None";
		size_t p = fontName.find_last_of("/\\");
		if (p != std::string::npos) fontName = fontName.substr(p + 1);

		ImGui::Text("Font: %s", fontName.c_str());
		if (ImGui::Button(u8"Apply Selected Font"))
		{
			auto selAsset = KdAssetManager::GetInstance().GetSelectedAsset();
			if (selAsset && selAsset->Type == "Font")
			{
				SetFont(selAsset->guid);
				// メンバ関数内で s_lastUsedFontGuid も更新される
			}
		}

		// Material Selection
		if (m_material)
		{
			if (ImGui::TreeNodeEx("Material", ImGuiTreeNodeFlags_DefaultOpen))
			{
				m_material->Editor_ImGui();
				ImGui::TreePop();
			}
		}

		ImGui::TreePop();
	}
}
