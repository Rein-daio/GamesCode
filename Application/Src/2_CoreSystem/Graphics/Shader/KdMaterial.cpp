#include "KdMaterial.h"

#include "KdFramework.h"
#include "Editor/KdEditorData.h"
#include "2_CoreSystem/ResourceManager/KdAssetManager.h"

void KdMaterial::SetData(const std::string& name)
{
	m_name = name;
}

// マテリアルデータやシェーダーをデバイスへセットする

bool KdMaterial::SetToDevice(uint32_t passIdx)
{
	Pass* pass = GetPass(passIdx);
	if (pass == nullptr)return false;

	auto shaderPass = m_shader->GetPass(pass->m_passIndex);

	//---------------------------
	// テクスチャをセット
	//---------------------------
	for (auto&& tex : pass->m_textures)
	{
		uint32_t slot = tex.first;
		auto* texture = tex.second.get();

		// テクスチャがない場合、デフォルトテクスチャをセット
		if (texture == nullptr)
		{
			// シェーダーからリソース情報を取得
			const auto* info = shaderPass->GetResourceInputInfo(slot);
			if (info)
			{
				// 法線マップ判定
				if (info->m_usage == KdResourceInputLayoutInfo::Normal)
				{
					texture = D3D.GetDotNormalTex().get();
				}
				else
				{
					texture = D3D.GetDotWhiteTex().get();
				}
			}
			else
			{
				// 情報がなければとりあえず白
				texture = D3D.GetDotWhiteTex().get();
			}
		}

		D3D.SetTextureToVS(slot, texture);
		D3D.SetTextureToPS(slot, texture);
		D3D.SetTextureToGS(slot, texture);
	}

	//---------------------------
	// マテリアル情報：定数バッファをセット
	//---------------------------
	if (pass->m_cBuffer != nullptr)
	{
		pass->m_cBuffer->WriteWorkData();
		pass->m_cBuffer->SetVS(0);
		pass->m_cBuffer->SetPS(0);
		pass->m_cBuffer->SetGS(0);
	}

	//---------------------------
	// シェーダーをセット
	//---------------------------
	// 頂点シェーダをセット
	if (shaderPass->m_VS != nullptr)
	{
		D3D.GetDevContext()->VSSetShader(shaderPass->m_VS.Get(), 0, 0);
	}

	// 頂点レイアウトをセット
	if (shaderPass->m_inputLayout != nullptr)
	{
		D3D.GetDevContext()->IASetInputLayout(shaderPass->m_inputLayout.Get());
	}

	// ピクセルシェーダー
	if (shaderPass->m_PS != nullptr)
	{
		D3D.GetDevContext()->PSSetShader(shaderPass->m_PS.Get(), 0, 0);
	}

	// ジオメトリシェーダー
	if (shaderPass->m_GS != nullptr)
	{
		D3D.GetDevContext()->GSSetShader(shaderPass->m_GS.Get(), 0, 0);
	}

	return true;
}

void KdMaterial::Deserialize(const nlohmann::json& jsonData)
{
	m_name = jsonData["Name"].get<std::string>();

	if (jsonData.contains("CustomShaderGuid"))
	{
		std::string guid = jsonData["CustomShaderGuid"].get<std::string>();
		m_customShaderPath = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
	}
	else if (jsonData.contains("CustomShaderPath"))
	{
		m_customShaderPath = jsonData["CustomShaderPath"].get<std::string>();
	}

	if (!m_customShaderPath.empty())
	{
		std::filesystem::path fullPath(m_customShaderPath);
		std::string folderStr = fullPath.parent_path().string();
		std::string fileStr = fullPath.filename().string();
		std::string stemStr = fullPath.stem().string();

		auto shader = KdShaderManager::GetInstance().GetShader(stemStr);
		if (!shader)
		{
			shader = std::make_shared<KdShader>();
			shader->SetName(stemStr);
			shader->LoadShaderAndSetPass(folderStr, fileStr, KdShader::PassTags::Forward, "Default", "VS", "PS", "");
			KdShaderManager::GetInstance().AddShader(stemStr, shader);
		}
		if (shader) { m_shader = shader; }
	}
	else if (jsonData.contains("Shader"))
	{
		auto shaderName = jsonData["Shader"].get<std::string>();
		m_shader = KdShaderManager::GetInstance().GetShader(shaderName);
	}

	if (!m_shader)
	{
		m_shader = KdShaderManager::GetInstance().GetShader("Unlit");
	}

	// 全シェーダーパスから、パス作成
	CreatePassesFromShader(nullptr);

	if (m_passes.empty()) return;
	auto& pass = m_passes[0];

	// テクスチャ
	{
		m_passes[0].m_textures.clear();

		std::vector<std::string> texAry;
		KdJsonUtility::GetArray(jsonData, "Textures", texAry);

		for(uint32_t i = 0; i < texAry.size(); i++)
		{
			// まずGUIDでのロードを試行し、失敗した場合は旧パスベースでロードする
			auto tex = KdResourceManager::GetInstance().LoadAssetWithGuid<KdTexture>(texAry[i]);
			if (!tex)
			{
				tex = KdResourceManager::GetInstance().LoadAsset<KdTexture>(texAry[i]);
			}
			m_passes[0].m_textures[i] = tex;
		}
	}

	// マテリアルデータ
	auto materialData = jsonData["MaterialData"];

	// 定数バッファのレイアウト情報を取得
	const auto& layout = pass.m_cBuffer->GetLayoutInfo();
	const auto& variables = layout.GetVariableMaps();

	for (auto&& pair : materialData.items())
	{
		std::string paramName = pair.key();
		auto val = pair.value();

		// 変数情報を検索
		auto it = variables.find(paramName);
		if (it == variables.end()) continue;

		const auto& varData = it->second;

		// 型に応じてセット
		switch (varData.Type)
		{
		case KdConstantBufferLayoutInfo::Float:
			// スカラー
			if (val.is_number())
			{
				pass.m_cBuffer->SetValue(paramName, val.get<float>());
			}
			// 配列 (Vector, Matrix)
			else if (val.is_array())
			{
				auto list = val.get<std::vector<float>>();
				if (list.empty()) break;

				if (varData.Rows == 1 && varData.Columns == 2 && list.size() >= 2)
				{
					pass.m_cBuffer->SetValue(paramName, (KdVector2&)list[0]);
				}
				else if (varData.Rows == 1 && varData.Columns == 3 && list.size() >= 3)
				{
					pass.m_cBuffer->SetValue(paramName, (KdVector3&)list[0]);
				}
				else if (varData.Rows == 1 && varData.Columns == 4 && list.size() >= 4)
				{
					pass.m_cBuffer->SetValue(paramName, (KdVector4&)list[0]);
				}
				else if (varData.Rows == 4 && varData.Columns == 4 && list.size() >= 16)
				{
					pass.m_cBuffer->SetValue(paramName, (KdMatrix&)list[0]);
				}
			}
			break;

		case KdConstantBufferLayoutInfo::Int:
			if (val.is_number_integer())
			{
				pass.m_cBuffer->SetValue(paramName, val.get<int>());
			}
			break;

		case KdConstantBufferLayoutInfo::UInt:
			if (val.is_number_unsigned())
			{
				pass.m_cBuffer->SetValue(paramName, val.get<UINT>());
			}
			break;

		case KdConstantBufferLayoutInfo::Bool:
			if (val.is_boolean())
			{
				pass.m_cBuffer->SetValue(paramName, val.get<bool>());
			}
			break;

		default:
			// その他の型は未対応
			break;
		}
	}
}

void KdMaterial::Serialize(nlohmann::json& outJson) const
{
	nlohmann::json js = nlohmann::json::object();

	// マテリアル名
	js["Name"] = m_name;

	// シェーダー名
	js["Shader"] = m_shader->GetName();

	if (!m_customShaderPath.empty())
	{
		// Guidがある場合そちらを保存。なかったらファイルパスを保存
		std::string guid = KdAssetManager::GetInstance().GetGuidWithFilePath(m_customShaderPath);
		if (!guid.empty())
		{
			js["CustomShaderGuid"] = guid;
		}
		else
		{
			js["CustomShaderPath"] = m_customShaderPath;
		}
	}

	//js["Opaque"] = m_opaque;

	// テクスチャ
	{
		std::vector<std::string> ary;

		for (auto&& pair : m_passes[0].m_textures)
		{
			// 配列サイズが足りない場合のみ拡張（縮小はしない）
			if (ary.size() <= pair.first)
			{
				ary.resize(pair.first + 1);
			}

			if (pair.second != nullptr)
			{
				std::string path = pair.second->GetFilepath();
				std::string guid = KdAssetManager::GetInstance().GetGuidWithFilePath(path);
				if (!guid.empty())
				{
					ary[pair.first] = guid; // GUIDが見つかればGUIDで保存
				}
				else
				{
					ary[pair.first] = path; // 無ければパスで保存
				}
			}
		}

		js["Textures"] = ary;
	}

	// マテリアルデータ
	auto cBuffer = m_passes[0].m_cBuffer;
	if (cBuffer != nullptr)
	{
		auto jsMaterial = nlohmann::json::object();

		// 変数データ
		auto layout = cBuffer->GetLayoutInfo();
		for (auto&& vari : layout.GetVariableMaps())
		{
			if (vari.second.Type == KdConstantBufferLayoutInfo::Types::Float)
			{
				// スカラー
				if (vari.second.Rows == 1 && vari.second.Columns == 1)
				{
					float val;
					cBuffer->GetValue(vari.first, val);
					jsMaterial[vari.first] = val;
				}
				// 2Dベクトル
				else if (vari.second.Rows == 1 && vari.second.Columns == 2)
				{
					KdVector2 val;
					cBuffer->GetValue(vari.first, val);
					jsMaterial[vari.first] = nlohmann::json::array({ val.x, val.y });
				}
				// 3Dベクトル
				else if (vari.second.Rows == 1 && vari.second.Columns == 3)
				{
					KdVector3 val;
					cBuffer->GetValue(vari.first, val);

					jsMaterial[vari.first] = nlohmann::json::array({ val.x, val.y ,val.z });
				}
				// 4Dベクトル
				else if (vari.second.Rows == 1 && vari.second.Columns == 4)
				{
					KdVector4 val;
					cBuffer->GetValue(vari.first, val);

					jsMaterial[vari.first] = nlohmann::json::array({ val.x, val.y ,val.z, val.w });
				}
				// 4x4行列
				else if (vari.second.Rows == 4 && vari.second.Columns == 4)
				{
					KdMatrix val;
					cBuffer->GetValue(vari.first, val);

					float* p = &val._11;

					auto ary = nlohmann::json::array();
					for (int i = 0; i < 16; i++)
					{
						ary.push_back(p[i]);
					}
					jsMaterial[vari.first] = ary;
				}
				else
				{
					// ※他の型も実装する必要あり
					// assert(0 && "[KdMatrix] 対応していないフォーマットです");
				}
			}
		}
		js["MaterialData"] = jsMaterial;
	}

	outJson = js;
}

void KdMaterial::Editor_ImGui()
{
	// シェーダー変更
	std::string shaderName = m_shader ? m_shader->GetName() : "None";
	char buf[128];
	strcpy_s(buf, shaderName.c_str());
	
	ImGui::Text("Shader:");
	ImGui::SameLine();
	// Shader Input Text
	if (ImGui::InputText("##ShaderName", buf, sizeof(buf), ImGuiInputTextFlags_EnterReturnsTrue))
	{
		auto shader = KdShaderManager::GetInstance().GetShader(buf);
		if (shader)
		{
			ChangeShader(shader, "");
		}
	}
	
	// HLSLファイル指定での変更
	ImGui::SameLine();
	if (ImGui::Button("Load HLSL"))
	{
		std::string filepath;
		if (KdEditorData::GetInstance().OpenFileDialog(filepath, "Select HLSL", "HLSL Files\0*.hlsl\0"))
		{
			std::filesystem::path fullPath(filepath);
			std::string folderStr = fullPath.parent_path().string();
			std::string fileStr = fullPath.filename().string();
			std::string stemStr = fullPath.stem().string();

			auto shader = std::make_shared<KdShader>();
			shader->SetName(stemStr);
			
			// デフォルトとしてForwardパスに登録するルールとする
			shader->LoadShaderAndSetPass(folderStr, fileStr, KdShader::PassTags::Forward, "Default", "VS", "PS", "");
			KdShaderManager::GetInstance().AddShader(stemStr, shader, "Custom");

			ChangeShader(shader, filepath);
		}
	}

	// エディタ上から選択(Guid管理)
	ImGui::SameLine();
	if (ImGui::Button("Apply Selected HLSL"))
	{
		auto* prop = KdAssetManager::GetInstance().GetSelectedAsset();
		if (prop && prop->Type == "Shader")
		{
			std::filesystem::path fullPath(prop->FilePath);
			std::string folderStr = fullPath.parent_path().string();
			std::string fileStr = fullPath.filename().string();
			std::string stemStr = fullPath.stem().string();

			auto shader = std::make_shared<KdShader>();
			shader->SetName(stemStr);
			
			shader->LoadShaderAndSetPass(folderStr, fileStr, KdShader::PassTags::Forward, "Default", "VS", "PS", "");
			KdShaderManager::GetInstance().AddShader(stemStr, shader, "Custom");

			ChangeShader(shader, prop->FilePath);
		}
	}

	ImGui::Separator();

	auto* pass = GetPass(0);
	if (!pass) return;

	auto shaderPass = m_shader->GetPass(pass->m_passIndex);
	if (shaderPass)
	{
		for (auto&& input : shaderPass->GetResouceInputInfos())
		{
			if (input.second.m_type != KdResourceInputLayoutInfo::Texture) continue;

			ImGui::PushID(input.second.m_bindIdx);

			auto it = pass->m_textures.find(input.second.m_bindIdx);
			std::shared_ptr<KdTexture> texObj = (it != pass->m_textures.end()) ? it->second : nullptr;
			
			std::string texName = texObj ? texObj->GetFilepath() : "None";
			// ディレクトリを省いてファイル名だけ表示
			size_t p = texName.find_last_of("/\\");
			if (p != std::string::npos) texName = texName.substr(p + 1);

			if (ImGui::Button("Select"))
			{
				std::string filepath;
				if (KdEditorData::GetInstance().OpenFileDialog(filepath, "Select Texture", "Image Files\0*.png;*.jpg;*.tga;*.dds\0"))
				{
					texObj = KdResourceManager::GetInstance().LoadAsset<KdTexture>(filepath);
					if (texObj)
					{
						SetTexture(0, input.second.m_bindIdx, texObj);
					}
				}
			}
			ImGui::SameLine();
			if (ImGui::Button("Apply Selected"))
			{
				auto* prop = KdAssetManager::GetInstance().GetSelectedAsset();
				if (prop && prop->Type == "Texture")
				{
					texObj = KdResourceManager::GetInstance().LoadAssetWithGuid<KdTexture>(prop->guid);
					if (texObj)
					{
						SetTexture(0, input.second.m_bindIdx, texObj);
					}
				}
			}
			ImGui::SameLine();
			if (ImGui::Button("Clear"))
			{
				SetTexture(0, input.second.m_bindIdx, nullptr);
			}
			ImGui::SameLine();
			ImGui::Text("%s : %s", input.second.m_name.c_str(), texName.c_str());

			ImGui::PopID();
		}
	}

	// 定数バッファパラメータ設定
	auto cb = pass->m_cBuffer;
	if (cb)
	{
		ImGui::Text("Parameters:");
		auto layoutInfo = cb->GetLayoutInfo();
		for (auto&& vari : layoutInfo.GetVariableMaps())
		{
			if (vari.second.Type == KdConstantBufferLayoutInfo::Types::Float)
			{
				ImGui::PushID(vari.first.c_str());
				
				if (vari.second.Rows == 1 && vari.second.Columns == 1)
				{
					float val;
					cb->GetValue(vari.first, val);
					if (ImGui::DragFloat(vari.first.c_str(), &val, 0.01f))
					{
						cb->SetValue(vari.first, val);
					}
				}
				else if (vari.second.Rows == 1 && vari.second.Columns == 2)
				{
					KdVector2 val;
					cb->GetValue(vari.first, val);
					if (ImGui::DragFloat2(vari.first.c_str(), &val.x, 0.01f))
					{
						cb->SetValue(vari.first, val);
					}
				}
				else if (vari.second.Rows == 1 && vari.second.Columns == 3)
				{
					KdVector3 val;
					cb->GetValue(vari.first, val);
					
					bool isColor = (vari.first.find("Color") != std::string::npos || vari.first.find("color") != std::string::npos);
					if (isColor)
					{
						if (ImGui::ColorEdit3(vari.first.c_str(), &val.x))
						{
							cb->SetValue(vari.first, val);
						}
					}
					else
					{
						if (ImGui::DragFloat3(vari.first.c_str(), &val.x, 0.01f))
						{
							cb->SetValue(vari.first, val);
						}
					}
				}
				else if (vari.second.Rows == 1 && vari.second.Columns == 4)
				{
					KdVector4 val;
					cb->GetValue(vari.first, val);
					
					bool isColor = (vari.first.find("Color") != std::string::npos || vari.first.find("color") != std::string::npos);
					if (isColor)
					{
						if (ImGui::ColorEdit4(vari.first.c_str(), &val.x, ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float))
						{
							cb->SetValue(vari.first, val);
						}
					}
					else
					{
						if (ImGui::DragFloat4(vari.first.c_str(), &val.x, 0.01f))
						{
							cb->SetValue(vari.first, val);
						}
					}
				}

				ImGui::PopID();
			}
		}
	}
}
