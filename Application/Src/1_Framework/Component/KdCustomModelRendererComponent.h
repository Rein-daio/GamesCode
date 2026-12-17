#pragma once
#include "KdComponent.h"
#include "KdTransformComponent.h"

class KdCustomModelRendererComponent : public KdRendererComponent
{
public:

	void Load();
    void SetModel(const std::shared_ptr<KdModel>& model) { SetMode(model); }
    size_t GetMaterialCount() const { return m_materials.size(); }
    std::shared_ptr<KdMaterial> GetOrCreateMaterialInstance(size_t index);
    bool SetMaterialShader(size_t index, const std::shared_ptr<KdShader>& shader);
    // .shader defines all passes; shadowCaster is used only for legacy .hlsl files.
    bool LoadMaterialShader(size_t index, const std::string& path, bool shadowCaster = false);
    bool ApplyMaterialCSO(size_t index, const std::vector<KdShader::CsoPassDefinition>& passes);
    bool SaveMaterialShader(size_t index, const std::string& path);
    bool SetFloat(size_t index, const std::string& name, float value);
    void ResetMaterial(size_t index);
private:
    std::vector<std::string> m_shaderPaths;
    std::vector<bool> m_shaderShadows;
    std::vector<std::vector<KdShader::CsoPassDefinition>> m_csoPasses;
    std::vector<std::array<KdShader::CsoPassDefinition, 3>> m_csoDrafts;
    void EditorCSO(size_t index);
    std::string m_shaderError;
    bool m_loadShadowCaster = false;
public:

	void SetMode(const std::shared_ptr<KdModel>& model);
	const std::shared_ptr<KdModel> GetModel(){return m_sourceModel;}

	// 描画前処理
	virtual void PreDraw() override;

	// 描画処理
	virtual void Draw(bool opaque, KdShader::PassTags passTag) override;

	virtual void Awake() override
	{
		OutputDebugStringA("[KdCustomModelRendererComponent]Awake");
	}

	//===============================
	// Serialize / Deserialize
	//===============================
	// JSONデータから、クラスの内容を設定
	virtual void Deserialize(const nlohmann::json& jsonObj) override;

	// このクラスの内容をJSONデータ化する
	virtual void Serialize(nlohmann::json& outJson) const override;

	// ImGui
	virtual void Editor_ImGui() override;

	//
	void Release()
	{
		m_sourceModel = nullptr;
		m_allNodeTransforms.clear();
		m_materials.clear();
        m_shaderPaths.clear();
        m_shaderShadows.clear();
        m_csoPasses.clear();
        m_csoDrafts.clear();
        m_animatedTransform.reset();
		m_cbBoneMatrices = nullptr;
		m_pAppliedTransforms = nullptr;

		m_gpuSkinningData.clear();

	}


	const std::vector<KdTransform>& GetAllNodeTransforms()const {return m_allNodeTransforms;}
	void SetAnimatedTransform( const std::shared_ptr<std::vector<KdTransform>>& animatedTransform){m_animatedTransform = animatedTransform;}

	const std::shared_ptr<KdModel> GetSourceModel() const {return m_sourceModel;}

private:

	// モデルデータ
	std::shared_ptr<KdModel>					m_sourceModel;
	// モデルのGuid
	std::string									m_modelGuid;

	// 全ノードリスト
	std::vector<KdTransform>					m_allNodeTransforms;

	// アニメーションしたTransform(毎回nullクリア)
	std::weak_ptr<std::vector<KdTransform>>		m_animatedTransform;

	// 現在のフレームで適用されている全ノードのTransformポインタ (描画時に参照する)
	std::vector<KdTransform>* m_pAppliedTransforms = nullptr;

	// このメッシュ用のマテリアルリスト
	std::vector<std::shared_ptr<KdMaterial>>	m_materials;

	// (SkinMesh)ボーン行列用 定数バッファ
	std::shared_ptr<KdConstantBufferType<KdSkinningShader::CBufferData>>	m_cbBoneMatrices;

	// (SkinMesh)ボーン事前スキニング用 頂点バッファ集
	std::vector<std::shared_ptr<KdMeshGPUSkinningData>>	m_gpuSkinningData;

};
