#pragma once

// 2D画像描画用コンポーネント



#include "../KdComponent.h"

class KdSpriteImage : public KdRendererComponent
{
public:
	Math::Rectangle GetRect()const;

	virtual void Awake() override;

	virtual void Update() override; // 更新

	virtual void PreDraw() override; // 描画前処理
	virtual void Draw(bool opaque, KdShader::PassTags passTag) override; // 描画


	virtual void Editor_ImGui() override; // エディタ画面

	// 保存・読み込み
	virtual void Deserialize(const nlohmann::json& jsonObj) override;
	virtual void Serialize(nlohmann::json& outJson) const override;


private:
	// 表示するポリゴン
	std::shared_ptr<KdPolygon> m_polygon = nullptr;

	// マテリアル
	std::shared_ptr<KdMaterial> m_material = nullptr;

	// RectTransform
	KdVector2 m_size = { 100.0f, 100.0f }; // 幅高さ
	KdVector2 m_pivot = { 0.5f, 0.5f }; // アンカーポイント

};