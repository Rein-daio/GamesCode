#pragma once

#include "KdComponent.h"
#include <filesystem>
#include "2_CoreSystem/ResourceManager/KdAssetManager.h"
#include "1_Framework/KdTween.h"
// エフェクト管理コンポーネント

class KdEffectComponent : public KdRendererComponent, public ITweenMaterialTarget
{
public:
	virtual std::vector<std::shared_ptr<KdMaterial>>GetTweenMaterials()override {
		return{ m_material };
	}
	virtual void Awake() override;

	virtual void Update() override; // 更新

	virtual void PreDraw() override; // 描画前処理
	virtual void Draw(bool opaque, KdShader::PassTags passTag) override; // 描画

	// エディタ
	virtual void Editor_ImGui() override;

	// 保存・読み込み
	virtual void Deserialize(const nlohmann::json& jsonObj) override
	{
		KdComponent::Deserialize(jsonObj);

		if (m_material == nullptr)
		{
			auto shader = KdShaderManager::GetInstance().GetShader("SpriteShader");
			if (shader) { m_material = shader->CreateMaterial(); }
		}

		if (jsonObj.contains("Material") && m_material)
		{
			m_material->Deserialize(jsonObj["Material"]);
		}
	}
	virtual void Serialize(nlohmann::json& outJson) const override
	{
		// 継承元の関数も実行
		KdComponent::Serialize(outJson);


		if (m_material)
		{
			nlohmann::json matJson;
			m_material->Serialize(matJson);
			outJson["Material"] = matJson;
		}
	}


private:

	// 表示するポリゴン
	std::shared_ptr<KdPolygon> m_polygon = nullptr;
	
	// マテリアル
	std::shared_ptr<KdMaterial> m_material = nullptr;

};