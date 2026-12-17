#pragma once

#include "../KdComponent.h"
#include "../../../2_CoreSystem/Graphics/KdBuffer.h"

class KdFont;

//====================================================
//
// 2Dテキスト描画用コンポーネント (SDF対応)
//
//====================================================
class KdTextComponent : public KdRendererComponent
{
public:

	KdTextComponent() {}
	virtual ~KdTextComponent() override {}

	void Awake() override;
	void PreDraw() override;
	void Draw(bool opaque = false, KdShader::PassTags passTag = KdShader::PassTags::Sprite) override;

	void Deserialize(const nlohmann::json& jsonObj) override;
	void Serialize(nlohmann::json& outJson) const override;

	// テキストとフォントの設定
	void SetText(const std::string& text);
	void SetFont(const std::shared_ptr<KdFont>& font);
	void SetFont(const std::string& assetGuidOrPath); // パスまたはGUIDからロード

	void SetColor(const Math::Color& color) { m_color = color; }
	// 縁取り（SDF）。width は 0.0〜0.5 程度（0で縁取りなし）
	void SetOutline(float width, const Math::Color& color) { m_outlineWidth = width; m_outlineColor = color; }
	float GetOutlineWidth() const { return m_outlineWidth; }
	bool  HasFont() const { return m_font != nullptr; }

	// 他のテキストからフォントとマテリアル（SDFの設定）を引き継ぐ。
	// コードで生成したテキストを、エディタ（Font / Outline / Material）で調整した見た目に合わせる用
	void CopyFontAndMaterialFrom(const KdTextComponent& src);
	void SetFontSize(float size) { m_fontSize = size; UpdateMesh(); }

	// エディタ設定用
	void Editor_ImGui() override;

private:

	// テキストや設定が変更された際に、頂点バッファを再構築する
	void UpdateMesh();

	std::string					m_text = "Text";
	std::shared_ptr<KdFont>		m_font;

	// 描画設定
	Math::Color					m_color = { 1.0f, 1.0f, 1.0f, 1.0f };
	float						m_fontSize = 32.0f;
	Math::Vector2				m_pivot = { 0.5f, 0.5f }; // アンカー(0:左上, 1:右下)

	// アウトライン(SDF機能用)
	float						m_outlineWidth = 0.0f; // 0.0〜0.5等のしきい値
	Math::Color					m_outlineColor = { 0.0f, 0.0f, 0.0f, 1.0f };

	// 頂点バッファとインデックスバッファ
	std::unique_ptr<KdBuffer>	m_vertexBuffer;
	std::unique_ptr<KdBuffer>	m_indexBuffer;

	int							m_vertexCount = 0;
	int							m_indexCount = 0;

	// マテリアル (SDFシェーダーを保持)
	std::shared_ptr<KdMaterial> m_material;

	static std::string			s_lastUsedFontGuid;
};
