#include "KdCustomModelRendererComponent.h"

#include "KdFramework.h"

#include "Editor/KdEditorData.h"

namespace
{
// inc_KdShaderCore.hlsli reserves t100 and above for engine resources.
bool IsMaterialTexture(const KdResourceInputLayoutInfo* input)
{
    return input && input->m_type == KdResourceInputLayoutInfo::Texture && input->m_bindIdx < 100;
}

// Older saves contain empty entries between material and engine texture slots.
void NormalizeMaterialTextures(KdMaterial& material)
{
    for (uint32_t i = 0; material.GetPass(i); ++i)
    {
        auto pass = material.GetPass(i);
        auto shaderPass = material.GetShader()->GetPass(pass->m_passIndex);
        if (!shaderPass) continue;
        for (auto it = pass->m_textures.begin(); it != pass->m_textures.end();)
        {
            if (!IsMaterialTexture(shaderPass->GetResourceInputInfo(it->first)))
                it = pass->m_textures.erase(it);
            else
                ++it;
        }
        for (const auto& input : shaderPass->GetResouceInputInfos())
            if (IsMaterialTexture(&input.second))
                pass->m_textures.emplace(input.first, nullptr);
    }
}

// Copy only compatible fields; never reinterpret an old buffer using a new layout.
void CopyPassData(const KdMaterial& source, uint32_t sourceIndex, KdMaterial& target, uint32_t targetIndex)
{
    auto src = source.GetPass(sourceIndex);
    auto dst = target.GetPass(targetIndex);
    if (!src || !dst) return;
    if (src->m_cBuffer && dst->m_cBuffer)
    {
        for (const auto& item : dst->m_cBuffer->GetLayoutInfo().GetVariableMaps())
        {
            const auto& to = item.second;
            auto from = src->m_cBuffer->GetLayoutInfo().GetVariableInfo(item.first);
            if (!from || from->Type != to.Type || from->Rows != to.Rows ||
                from->Columns != to.Columns || from->Elements != to.Elements ||
                from->ByteSize != to.ByteSize || !from->ChildVariables.empty() || !to.ChildVariables.empty()) continue;
            const auto& input = src->m_cBuffer->GetWorkBuffer();
            auto& output = dst->m_cBuffer->EditWorkBuffer();
            if (from->StartOffset + from->ByteSize > input.size() || to.StartOffset + to.ByteSize > output.size()) continue;
            memcpy(output.data() + to.StartOffset, input.data() + from->StartOffset, to.ByteSize);
        }
    }
    auto srcShader = source.GetShader()->GetPass(src->m_passIndex);
    auto dstShader = target.GetShader()->GetPass(dst->m_passIndex);
    if (!srcShader || !dstShader) return;
    for (const auto& item : dstShader->GetResouceInputInfos())
    {
        if (!IsMaterialTexture(&item.second)) continue;
        auto from = srcShader->GetResourceInputInfo(item.second.m_name);
        if (!from) continue;
        auto texture = src->m_textures.find(from->m_bindIdx);
        if (texture != src->m_textures.end()) dst->m_textures[item.first] = texture->second;
    }
}

void SyncPasses(KdMaterial& material)
{
    for (uint32_t i = 1; material.GetPass(i); ++i) CopyPassData(material, 0, material, i);
}
}

//SetClassAssembly(KdMeshRenderer, "Component");
SetClassAssembly(KdCustomModelRendererComponent, "Component");

void KdCustomModelRendererComponent::Load()
{
	std::string filepath;
	if (KdEditorData::GetInstance().OpenFileDialog(filepath))
	{
		auto model = KdResourceManager::GetInstance().LoadAsset<KdModel>(filepath);

		SetMode(model);
	}
}

void KdCustomModelRendererComponent::SetMode(const std::shared_ptr<KdModel>& model)
{
	Release();

	if (model == nullptr)return;

	// モデルセット
	m_sourceModel = model;

	// ノードのTransform情報を作成
	m_sourceModel->CreateNodeTransforms(m_allNodeTransforms);
	m_pAppliedTransforms = &m_allNodeTransforms;

	// マテリアル参照
	m_materials = m_sourceModel->GetMaterials();
    m_shaderPaths.resize(m_materials.size());
    m_shaderShadows.resize(m_materials.size(), false);
    m_csoPasses.resize(m_materials.size());
    m_csoDrafts.resize(m_materials.size());

    // 授業用：モデル設定時は固定色のシェーダーから開始する。
    // 保存済みのシェーダー指定は、この後のDeserializeで復元される。
    for (size_t i = 0; i < m_materials.size(); ++i)
    {
        if (!LoadMaterialShader(i, "Assets/Shader/KdCustomModelShader/KdCustomModelShader.shader")) break;
    }

	// スキンメッシュの場合
	if (m_sourceModel->HasSkinMesh())
	{
		// ボーン行列定数バッファの作成
		m_cbBoneMatrices = std::make_shared<KdConstantBufferType<KdSkinningShader::CBufferData>>();
		m_cbBoneMatrices->CreateConstantBuffer();

		// ボーン事前スキニング用 頂点バッファ集の作成(メッシュの数ぶん)
		m_gpuSkinningData.resize(m_sourceModel->GetMeshIndices().size());
		for (uint32_t i = 0; i < m_sourceModel->GetMeshIndices().size(); i++)
		{
			uint32_t meshNodeIdx = m_sourceModel->GetMeshIndices()[i];
			// このメッシュ用のスキニング用頂点バッファの作成
			m_gpuSkinningData[i] = m_sourceModel->GetAllNodes()[meshNodeIdx].Mesh->CreateGPUSkinningData();
		}
	}
}

// 描画前処理
void KdCustomModelRendererComponent::PreDraw()
{
	if (m_sourceModel == nullptr)return;
	if (IsEnable() == false)return;

	if (!m_sourceModel) return;
    auto& allNodes = m_sourceModel->GetAllNodes();

	// デフォルトは自身の持つTransform
	m_pAppliedTransforms = &m_allNodeTransforms;

	// アニメーションで管理されている場合はそちらを利用する
	auto spAnimated = m_animatedTransform.lock();
	if(spAnimated)
	{
		m_pAppliedTransforms = spAnimated.get();
	}

	// スキンメッシュ時は、ボーン行列を定数バッファに書き込む
	if (m_sourceModel->HasSkinMesh())
	{
		// 全ボーン
		for (uint32_t iBone = 0; iBone < m_sourceModel->GetBoneIndices().size(); iBone++)
		{
			// 全ノード中、このボーンのIndex
			uint32_t boneNodeIndex = m_sourceModel->GetBoneIndices()[iBone];

			// ボーンの最終行列 = ボーンオフセット行列 * ボーンのワールド行列
			m_cbBoneMatrices->EditCB().mBoneMatrix[iBone] = allNodes[boneNodeIndex].BoneOffsetMatrix * (*m_pAppliedTransforms)[boneNodeIndex].GetWorldMatrix();
		}

		// 書き込み
		m_cbBoneMatrices->WriteWorkData();
	}

	// (SkinMesh限定)
	// 頂点をGPUスキニングを実行
	for (uint32_t iMesh = 0; iMesh < m_sourceModel->GetMeshIndices().size(); iMesh++)
	{
		uint32_t nodeIdx = m_sourceModel->GetMeshIndices()[iMesh];

		const KdModel::Node& node = m_sourceModel->GetAllNodes()[nodeIdx];

		if (node.Mesh->IsSkinMesh())
		{
			// 頂点をGPUスキニングを実行
			m_cbBoneMatrices->SetVS(0);
			node.Mesh->GPUSkinning(*m_gpuSkinningData[iMesh]);
		}
	}

	// 描画登録
	KdFramework::GetInstance().m_renderingData.m_currentScreenData->m_drawList.push_back(this);
}

// 描画処理
void KdCustomModelRendererComponent::Draw(bool opaque, KdShader::PassTags passTag)
{
	// ワールド行列をセット

	if (!m_sourceModel) return;
    auto& allNodes = m_sourceModel->GetAllNodes();


	// 全メッシュを描画
	for (uint32_t iMesh = 0; iMesh < m_sourceModel->GetMeshIndices().size(); iMesh++)
	{
		// 全ノード中、このメッシュのIndex
		uint32_t nodeIdx = m_sourceModel->GetMeshIndices()[iMesh];
		// メッシュデータがあるノードを取得
		const KdModel::Node& node = allNodes[nodeIdx];

		// 無効時はスキップ

		// メッシュがない場合はスキップ
		if (node.Mesh == nullptr)continue;

		// Skin Meshの場合
		if (node.Mesh->IsSkinMesh())
		{
			// このGameObjectのワールド行列を使用
			GRAPHICSDATA.m_cbPerDraw->EditCB().mW = GetGameObject()->GetTransform()->GetWorldMatrix();
			GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

			// メッシュ情報セット
			node.Mesh->SetToDevice(m_gpuSkinningData[iMesh].get());
		}
		// Static Meshの場合
		else
		{
			// メッシュを持っているノードのワールド行列を使用
			GRAPHICSDATA.m_cbPerDraw->EditCB().mW = (*m_pAppliedTransforms)[node.NodeIndex].GetWorldMatrix() * GetGameObject()->GetTransform()->GetWorldMatrix();


			GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

			// メッシュ情報セット
			node.Mesh->SetToDevice(nullptr);
		}

		// サブセット単位の描画
		for (uint32_t iSubset = 0; iSubset < node.Mesh->GetSubsets().size(); iSubset++)
		{
			// サブセット情報
			auto& subset = node.Mesh->GetSubsets()[iSubset];

			// 面が１枚も無い場合はスキップ
			if (subset.FaceCount == 0)continue;

			// マテリアル情報
			if (subset.MaterialNo >= m_materials.size()) continue;
            auto material = m_materials[subset.MaterialNo];
            if (!material) continue;

			if (material->IsOpaque() != opaque)
				continue;

			// マテリアル情報セット(シェーダー、テクスチャ、マテリアル)
			D3D.GetDevContext()->GSSetShader(nullptr, nullptr, 0);
            if (material->SetToDeviceByTag(passTag) == false)
			{
				continue;
			}

			// メッシュ描画
			node.Mesh->DrawSubset(iSubset);
		}
	}

}

void KdCustomModelRendererComponent::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	// アセットパスとGUID
	if (m_sourceModel != nullptr)
	{
		std::string path = m_sourceModel->GetAssetPath();
		outJson["m_assetPath"] = path;

		// GUIDを取得して保存
		std::string guid = KdAssetManager::GetInstance().GetGuidWithFilePath(path);
		outJson["m_modelGuid"] = guid;
	}
	else
	{
		outJson["m_assetPath"] = "";
		outJson["m_modelGuid"] = "";
	}

	// マテリアル情報
	auto materialAry = nlohmann::json::array();
	for (uint32_t i = 0; i < m_materials.size(); ++i)
	{
		auto& mate = m_materials[i];
		if (mate && mate->IsInstanced())
		{
			nlohmann::json js;
			mate->Serialize(js);

			// インデックスも保存
			js["Index"] = i;
            const bool definition = std::filesystem::path(m_shaderPaths[i]).extension() == ".shader";
            js[definition ? "ShaderDefinition" : "CustomHlsl"] = m_shaderPaths[i];
            js[definition ? "ShaderDefinitionGuid" : "CustomHlslGuid"] = KdAssetManager::GetInstance().GetGuidWithFilePath(m_shaderPaths[i]);
            if (!definition) js["ShadowCaster"] = m_shaderShadows[i];
            if (!m_csoPasses[i].empty())
            {
                js["CsoPasses"] = nlohmann::json::array();
                for (const auto& pass : m_csoPasses[i])
                {
                    nlohmann::json entry = {{"Tag", pass.tag}};
                    auto save = [&](const char* stage, const std::string& path) {
                        entry[stage] = {{"Path", path}, {"Guid", KdAssetManager::GetInstance().GetGuidWithFilePath(path)}};
                    };
                    save("VS", pass.vs); save("PS", pass.ps); save("GS", pass.gs);
                    js["CsoPasses"].push_back(entry);
                }
            }

			materialAry.push_back(js);
		}
	}
	outJson["Materials"] = materialAry;
}

void KdCustomModelRendererComponent::Deserialize(const nlohmann::json& jsonObj)
{
	KdComponent::Deserialize(jsonObj);

	// アセットパスからモデルをロード
	std::string assetPath;
	KdJsonUtility::GetValue(jsonObj, "m_assetPath", &assetPath);

	// GUID
	KdJsonUtility::GetValue(jsonObj, "m_modelGuid", &m_modelGuid);

	std::shared_ptr<KdModel> model = nullptr;
	// GUIDがあれば優先的にロード
	if (!m_modelGuid.empty())
	{
		model = KdResourceManager::GetInstance().LoadAssetWithGuid<KdModel>(m_modelGuid);
	}

	// GUIDでロードできなかった場合、パスからロード
	if (!model && !assetPath.empty())
	{
		model = KdResourceManager::GetInstance().LoadAsset<KdModel>(assetPath);
	}

	SetMode(model);

	// マテリアル情報
	KdJsonUtility::GetArray(jsonObj, "Materials", [this](uint32_t idx, nlohmann::json jsonObj)
		{
			int matIdx = -1;
			KdJsonUtility::GetValue(jsonObj, "Index", &matIdx);
			if (matIdx >= 0 && matIdx < m_materials.size())
			{
                if (jsonObj.contains("CsoPasses"))
                {
                    try
                    {
                        const auto& entries = jsonObj.at("CsoPasses");
                        if (!entries.is_array()) throw std::runtime_error("CsoPasses must be an array.");
                        std::vector<KdShader::CsoPassDefinition> passes;
                        for (const auto& entry : entries)
                        {
                            auto read = [&](const char* stage) {
                                const auto ref = entry.value(stage, nlohmann::json::object());
                                auto path = ref.value("Path", std::string());
                                const auto guid = ref.value("Guid", std::string());
                                if (!guid.empty())
                                {
                                    const auto resolved = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
                                    if (!resolved.empty()) path = resolved;
                                }
                                return path;
                            };
                            passes.push_back({entry.at("Tag").get<uint32_t>(), read("VS"), read("PS"), read("GS")});
                        }
                        if (!ApplyMaterialCSO(matIdx, passes)) return;
                        jsonObj["Shader"] = m_materials[matIdx]->GetShader()->GetName();
                        for (const char* key : {"ShaderDefinition", "ShaderDefinitionGuid", "CustomHlsl", "CustomHlslGuid", "CustomShaderPath", "CustomShaderGuid"}) jsonObj.erase(key);
                    }
                    catch (const std::exception& error) { m_shaderError = error.what(); return; }
                }
                const bool definition = jsonObj.contains("ShaderDefinition") || jsonObj.contains("ShaderDefinitionGuid");
                auto path = jsonObj.value(definition ? "ShaderDefinition" : "CustomHlsl", std::string());
                const auto guid = jsonObj.value(definition ? "ShaderDefinitionGuid" : "CustomHlslGuid", std::string());
                if (!guid.empty())
                {
                    auto resolved = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
                    if (!resolved.empty()) path = resolved;
                }
                if (!path.empty()) {
                    if (!LoadMaterialShader(matIdx, path, jsonObj.value("ShadowCaster", false))) return;
                    jsonObj["Shader"] = m_materials[matIdx]->GetShader()->GetName();
                    jsonObj.erase("CustomShaderGuid");
                    jsonObj.erase("CustomShaderPath");
                }
                // マテリアルを複製
				m_materials[matIdx] = m_materials[matIdx]->Clone();
				// データ復元
				m_materials[matIdx]->Deserialize(jsonObj);
                NormalizeMaterialTextures(*m_materials[matIdx]);
                SyncPasses(*m_materials[matIdx]);
			}
		});
}


std::shared_ptr<KdMaterial> KdCustomModelRendererComponent::GetOrCreateMaterialInstance(size_t index)
{
    if (index >= m_materials.size() || !m_materials[index]) return nullptr;
    if (!m_materials[index]->IsInstanced()) m_materials[index] = m_materials[index]->Clone();
    NormalizeMaterialTextures(*m_materials[index]);
    return m_materials[index];
}

void KdCustomModelRendererComponent::ResetMaterial(size_t index)
{
    if (!m_sourceModel || index >= m_materials.size()) return;
    m_materials[index] = m_sourceModel->GetMaterials()[index];
    m_shaderPaths[index].clear();
    m_shaderShadows[index] = false;
    m_csoPasses[index].clear();
    m_csoDrafts[index] = {};
}

bool KdCustomModelRendererComponent::SetMaterialShader(size_t index, const std::shared_ptr<KdShader>& shader)
{
    if (index >= m_materials.size() || !shader || !m_materials[index]) return false;
    auto forward = shader->GetPass(KdShader::Forward);
    if (!forward || !forward->m_VS || !forward->m_PS || !forward->m_inputLayout) return false;
    auto material = std::make_shared<KdMaterial>(shader);
    material->SetData(m_materials[index]->GetName());
    for (uint32_t i = 0; material->GetPass(i); ++i)
    {
        auto pass = material->GetPass(i);
        auto shaderPass = shader->GetPass(pass->m_passIndex);
        // Bind all declared textures, including defaults, to avoid stale device bindings.
        for (const auto& input : shaderPass->GetResouceInputInfos())
            if (IsMaterialTexture(&input.second))
                pass->m_textures[input.first] = nullptr;
        if (pass->m_cBuffer && pass->m_cBuffer->GetWorkBuffer().empty()) return false;
        uint32_t sourceIndex = 0;
        for (uint32_t j = 0; m_materials[index]->GetPass(j); ++j)
            if (m_materials[index]->GetPass(j)->m_passIndex == pass->m_passIndex) { sourceIndex = j; break; }
        CopyPassData(*m_materials[index], sourceIndex, *material, i);
    }
    m_materials[index] = material->Clone();
    m_shaderPaths[index].clear();
    m_shaderShadows[index] = false;
    m_shaderError.clear();
    m_csoPasses[index].clear();
    m_csoDrafts[index] = {};
    return true;
}

bool KdCustomModelRendererComponent::ApplyMaterialCSO(size_t index, const std::vector<KdShader::CsoPassDefinition>& passes)
{
    if (index >= m_materials.size()) return false;
    auto saved = passes;
    for (auto& pass : saved)
        for (auto* path : {&pass.vs, &pass.ps, &pass.gs})
            if (!path->empty()) *path = std::filesystem::path(*path).lexically_normal().generic_string();
    auto shader = std::make_shared<KdShader>();
    if (!shader->LoadCSOPasses(saved, m_shaderError)) return false;
    if (!SetMaterialShader(index, shader)) { m_shaderError = "Cannot apply CSO material."; return false; }
    static uint64_t serial = 0;
    KdShaderManager::GetInstance().AddShader("CustomCSO:" + std::to_string(++serial), shader, "CustomModel");
    m_csoPasses[index] = saved;
    for (const auto& pass : saved) m_csoDrafts[index][pass.tag] = pass;
    return true;
}

bool KdCustomModelRendererComponent::LoadMaterialShader(size_t index, const std::string& path, bool shadowCaster)
{
    if (index >= m_materials.size()) return false;
    const std::filesystem::path file(path);
    if (file.extension() != ".shader" && file.extension() != ".hlsl")
    {
        m_shaderError = u8".shader または .hlsl ファイルを選択してください。";
        return false;
    }
    const bool definition = file.extension() == ".shader";
    if (definition) shadowCaster = false; // Passes are owned by the definition.
    const std::string key = "CustomModel:" + file.lexically_normal().generic_string() + (shadowCaster ? ":Shadow" : ":Forward");
    auto shader = std::make_shared<KdShader>();
    shader->SetName(key);
    if (definition)
    {
        shader = KdShaderManager::GetInstance().LoadShaderFile(path, m_shaderError);
        if (!shader) return false;
    }
    else
    {
        shader->LoadShaderAndSetPass(file.parent_path().string(), file.filename().string(), KdShader::Forward, "Default", "VS", "PS");
        if (shadowCaster)
            shader->LoadShaderAndSetPass(file.parent_path().string(), file.filename().string(), KdShader::ShadowCaster, "ShadowCaster", "ShadowCasterVS", "ShadowCasterPS");
    }
    auto shadow = shader->GetPass(KdShader::ShadowCaster);
    if ((shadowCaster && (!shadow || !shadow->m_VS || !shadow->m_PS)) || !SetMaterialShader(index, shader))
    {
        m_shaderError = u8"モデルには有効なForwardのVS・PS・頂点レイアウトが必要です。現在のマテリアルを維持します。";
        return false;
    }
    if (!definition) KdShaderManager::GetInstance().AddShader(key, shader, "CustomModel");
    shader->SetDisplayFilePath(file);
    m_shaderPaths[index] = file.lexically_normal().generic_string();
    m_shaderShadows[index] = shadowCaster;
    return true;
}

bool KdCustomModelRendererComponent::SetFloat(size_t index, const std::string& name, float value)
{
    auto material = GetOrCreateMaterialInstance(index);
    if (!material) return false;
    bool updated = false;
    for (uint32_t i = 0; material->GetPass(i); ++i)
    {
        auto handle = material->GetHandle(i, name);
        if (!handle || handle->Type != KdConstantBufferLayoutInfo::Types::Float ||
            handle->Rows != 1 || handle->Columns != 1 || handle->Elements != 0 || handle->ByteSize != sizeof(float)) continue;
        material->SetValue(i, handle, value);
        updated = true;
    }
    return updated;
}

bool KdCustomModelRendererComponent::SaveMaterialShader(size_t index, const std::string& path)
{
    if (index >= m_csoPasses.size() || m_csoPasses[index].empty())
    { m_shaderError = u8"先にCSOを適用してください。"; return false; }
    try
    {
        auto file = std::filesystem::path(path);
        if (file.extension().empty()) file += ".shader";
        if (file.extension() != ".shader") { m_shaderError = "Use the .shader extension."; return false; }
        const auto folder = std::filesystem::absolute(file).parent_path();
        nlohmann::json definition = {{"Format", "CSO"}, {"Name", file.stem().string()}, {"Passes", nlohmann::json::array()}};
        const char* tags[] = {"Forward", "ShadowCaster", "DepthOnly"};
        for (const auto& pass : m_csoPasses[index])
        {
            nlohmann::json item = {{"Tag", tags[pass.tag]}};
            auto save = [&](const char* stage, const std::string& source) {
                if (source.empty()) return;
                const auto absolute = std::filesystem::absolute(source).lexically_normal();
                const auto relative = absolute.lexically_relative(folder);
                const auto assetPath = std::filesystem::relative(absolute).generic_string();
                auto& assets = KdAssetManager::GetInstance();
                auto guid = assets.GetGuidWithFilePath(assetPath);
                if (guid.empty()) guid = assets.RegisterAsset(assetPath);
                item[stage] = {{"Guid", guid}, {"Path", (relative.empty() ? absolute : relative).generic_string()}};
            };
            save("VS", pass.vs); save("PS", pass.ps); save("GS", pass.gs);
            definition["Passes"].push_back(item);
        }
        // Validate current files before touching an existing definition.
        KdShader candidate;
        if (!candidate.LoadCSOPasses(m_csoPasses[index], m_shaderError)) return false;
        auto temporary = file;
        temporary += "." + KdGuid().ToString() + ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary);
            output << definition.dump(2) << '\n';
            output.close();
            if (!output) { std::filesystem::remove(temporary); m_shaderError = "Cannot write shader definition."; return false; }
        }
        if (!MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        { std::filesystem::remove(temporary); m_shaderError = "Cannot save shader definition."; return false; }
        KdAssetManager::GetInstance().RegisterAsset(file.lexically_normal().generic_string());
        m_shaderError.clear();
        return true;
    }
    catch (const std::exception& error) { m_shaderError = error.what(); return false; }
}

void KdCustomModelRendererComponent::EditorCSO(size_t index)
{
    if (!ImGui::TreeNode("CSO Settings")) return;
    ImGui::TextUnformatted(u8"Forward: VS/PS必須。影・深度パスは未指定なら無効。編集後に適用してください。");
    const char* names[] = {"Forward", "ShadowCaster", "DepthOnly"};
    for (uint32_t tag = 0; tag < 3; ++tag)
    {
        ImGui::PushID(static_cast<int>(tag));
        auto& pass = m_csoDrafts[index][tag];
        pass.tag = tag;
        ImGui::TextUnformatted(names[tag]);
        auto field = [&](const char* stage, std::string& value) {
            ImGui::PushID(stage);
            ImGui::TextUnformatted(stage); ImGui::SameLine();
            const auto label = value.empty() ? std::string("(none)") : std::filesystem::path(value).filename().string();
            auto assign = [&](const std::string& path) {
                if (std::filesystem::path(path).extension() != ".cso") m_shaderError = "Select a .cso file.";
                else { value = std::filesystem::path(path).lexically_normal().generic_string(); m_shaderError.clear(); }
            };
            if (ImGui::Button((label + "###CsoFile").c_str(), ImVec2(210, 0)))
            {
                std::string path;
                if (KdEditorData::GetInstance().OpenFileDialog(path, "Select CSO", "Compiled Shader\0*.cso\0")) assign(path);
            }
            if (ImGui::BeginDragDropTarget())
            {
                if (const auto* payload = ImGui::AcceptDragDropPayload("KDFW_CSO_PATH"))
                    if (payload->DataSize > 0 && static_cast<const char*>(payload->Data)[payload->DataSize - 1] == '\0')
                        assign(std::string(static_cast<const char*>(payload->Data), payload->DataSize - 1));
                ImGui::EndDragDropTarget();
            }
            if (ImGui::IsItemHovered() && !value.empty()) ImGui::SetTooltip("%s", value.c_str());
            ImGui::SameLine();
            if (ImGui::Button(u8"選択中を設定"))
            {
                auto selected = KdAssetManager::GetInstance().GetSelectedAsset();
                if (selected) assign(selected->FilePath);
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"解除")) value.clear();
            ImGui::PopID();
        };
        field("VS", pass.vs); field("PS", pass.ps); field("GS", pass.gs);
        ImGui::PopID();
    }
    if (ImGui::Button(u8"CSOを適用"))
    {
        std::vector<KdShader::CsoPassDefinition> passes;
        for (const auto& pass : m_csoDrafts[index])
            if (pass.tag == KdShader::Forward || !pass.vs.empty() || !pass.ps.empty() || !pass.gs.empty()) passes.push_back(pass);
        ApplyMaterialCSO(index, passes);
    }
    ImGui::SameLine();
    if (ImGui::Button(u8"編集を戻す"))
    {
        m_csoDrafts[index] = {};
        for (const auto& pass : m_csoPasses[index]) m_csoDrafts[index][pass.tag] = pass;
    }
    if (!m_csoPasses[index].empty() && ImGui::Button(u8"適用中のCSOを再読み込み"))
        m_materials[index]->GetShader()->ReloadShader(&m_shaderError);
    ImGui::BeginDisabled(m_csoPasses[index].empty());
    if (ImGui::Button(u8"適用中のCSOを.shaderとして名前を付けて保存"))
    {
        std::string path = "Assets/Shader/Custom.shader";
        if (KdEditorData::GetInstance().SaveFileDialog(path, "Save Shader As", "Shader Definition\0*.shader\0", "shader"))
            SaveMaterialShader(index, path);
    }
    ImGui::EndDisabled();
    ImGui::TreePop();
}

void KdCustomModelRendererComponent::Editor_ImGui()
{
    KdComponent::Editor_ImGui();
    if (ImGui::Button(u8"モデル読み込み")) Load();
    ImGui::SameLine();
    if (ImGui::Button(u8"選択中のモデルを適用"))
    {
        auto selected = KdAssetManager::GetInstance().GetSelectedAsset();
        if (selected && selected->Type == "Model")
        {
            auto model = KdResourceManager::GetInstance().LoadAssetWithGuid<KdModel>(selected->guid);
            if (model) SetModel(model);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(u8"モデル解除")) Release();
    ImGui::Checkbox(u8"HLSL読み込み時に影パスも使用", &m_loadShadowCaster);
    ImGui::TextUnformatted(u8".shaderのパスは定義に従います。HLSLの影パスにはShadowCasterVS / ShadowCasterPSが必要です。");
    if (!m_shaderError.empty()) ImGui::TextWrapped("%s", m_shaderError.c_str());
    for (size_t i = 0; i < m_materials.size(); ++i)
    {
        if (!m_materials[i]) continue;
        ImGui::PushID(static_cast<int>(i));
        bool open = ImGui::TreeNode("Material", "[%zu] %s", i, m_materials[i]->GetName().c_str());
        if (open)
        {
            auto material = m_materials[i];
            const auto shaderName = material->GetShader()->GetDisplayName();
            if (ImGui::BeginCombo("Shader", shaderName.c_str()))
            {
                for (const auto& entry : KdShaderManager::GetInstance().GetShaderMap())
                {
                    // File shaders must retain their source path for scene reloads.
                    if (entry.second->GetTag() != "BuildIn") continue;
                    if (ImGui::Selectable(entry.first.c_str(), entry.second == material->GetShader()))
                        if (!SetMaterialShader(i, entry.second)) m_shaderError = u8"モデル用のForwardパスがありません。";
                }
                ImGui::EndCombo();
            }
            if (ImGui::Button("Load Shader"))
            {
                std::string path;
                if (KdEditorData::GetInstance().OpenFileDialog(path, "Select Shader", "Shader Definition\0*.shader\0HLSL Files\0*.hlsl\0"))
                    LoadMaterialShader(i, path, m_loadShadowCaster);
            }
            ImGui::SameLine();
            if (ImGui::Button(u8"選択中のShaderを適用"))
            {
                auto selected = KdAssetManager::GetInstance().GetSelectedAsset();
                if (selected && selected->Type == "Shader") LoadMaterialShader(i, selected->FilePath, m_loadShadowCaster);
            }
            if (!m_shaderPaths[i].empty())
            {
                ImGui::TextUnformatted(std::filesystem::path(m_shaderPaths[i]).filename().string().c_str());
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", m_shaderPaths[i].c_str());
                if (ImGui::Button(u8"Shaderを再読み込み"))
                    m_materials[i]->GetShader()->ReloadShader(&m_shaderError);
            }
            if (ImGui::Button(u8"元のマテリアルに戻す")) ResetMaterial(i);
            EditorCSO(i);
            ImGui::SameLine();
            if (ImGui::Button(u8"個別編集を有効にする")) GetOrCreateMaterialInstance(i);
            material = m_materials[i];
            ImGui::BeginDisabled(!material->IsInstanced());
            auto pass = material->GetPass(0);
            if (pass)
            {
                for (auto& texture : pass->m_textures)
                {
                    auto shaderPass = material->GetShader()->GetPass(pass->m_passIndex);
                    const auto* input = shaderPass ? shaderPass->GetResourceInputInfo(texture.first) : nullptr;
                    if (!IsMaterialTexture(input)) continue;
                    ImGui::PushID(static_cast<int>(texture.first));
                    ImGui::Text("Texture [%u]", texture.first);
                    ImGui::SameLine();
                    if (ImGui::Button(u8"変更"))
                    {
                        std::string path;
                        if (KdEditorData::GetInstance().OpenFileDialog(path))
                            texture.second = KdResourceManager::GetInstance().LoadAsset<KdTexture>(path);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button(u8"解除")) texture.second.reset();
                    if (texture.second) ImGui::Image((ImTextureID)texture.second->GetSRView().Get(), ImVec2(50, 50));
                    ImGui::PopID();
                }
                if (pass->m_cBuffer)
                {
                    for (const auto& field : pass->m_cBuffer->GetLayoutInfo().GetVariableMaps())
                    {
                        const auto& v = field.second;
                        if (v.Type != KdConstantBufferLayoutInfo::Types::Float || v.Rows != 1 || v.Elements != 0 || v.Columns < 1 || v.Columns > 4) continue;
                        float values[4] = {};
                        const auto& bytes = pass->m_cBuffer->GetWorkBuffer();
                        if (v.ByteSize != v.Columns * sizeof(float) || v.StartOffset + v.ByteSize > bytes.size()) continue;
                        memcpy(values, bytes.data() + v.StartOffset, v.ByteSize);
                        if (ImGui::DragScalarN(field.first.c_str(), ImGuiDataType_Float, values, v.Columns, 0.01f))
                        {
                            auto& output = pass->m_cBuffer->EditWorkBuffer();
                            memcpy(output.data() + v.StartOffset, values, v.ByteSize);
                        }
                    }
                }
                if (material->IsInstanced()) SyncPasses(*material);
            }
            ImGui::EndDisabled();
            ImGui::TreePop();
        }
        ImGui::PopID();
    }
}
