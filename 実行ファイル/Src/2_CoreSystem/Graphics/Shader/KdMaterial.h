#pragma once

#include "KdShader.h"

//============================================
// 
// マテリアル
// 
//============================================
class KdMaterial
{
public:

	// １パスの情報
	// ・シェーダー(VS,PS,GSなど)、定数バッファ、テクスチャ
	struct Pass
	{
		// パスIndex
		int32_t									m_passIndex = -1;

		// マテリアルデータ用 定数バッファ
		std::shared_ptr<KdConstantBuffer>		m_cBuffer;

		// テクスチャ
		std::unordered_map<uint32_t, std::shared_ptr<KdTexture>>	m_textures;
	};

	// シェーダーから作成
	KdMaterial(const std::shared_ptr<KdShader>& shader)
	{
		m_shader = shader;

		// m_shaderからパスを作成する
		CreatePassesFromShader(nullptr);
	}

	// 他のマテリアルから作成
	KdMaterial(KdMaterial& material)
	{
		material.EnsureShaderLayout();
		m_name = material.m_name;
		m_shader = material.m_shader;
		m_customShaderPath = material.m_customShaderPath;
		m_layoutShaderPasses = material.m_layoutShaderPasses;

		// m_shaderからパスを作成する
		CreatePassesFromShader(&material.m_passes);
	}

	// 複製を作成し返す
	std::shared_ptr<KdMaterial> Clone()
	{
		auto mate = std::make_shared<KdMaterial>(*this);
		mate->m_instanced = true;
		return mate;
	}

	// シェーダー取得
	std::shared_ptr<KdShader> GetShader() const { return m_shader; }

	// マテリアル名
	const std::string& GetName() const { return m_name; }
	// 旧版互換 (GetName と同じ)
	std::string GetMatName() const { return m_name; }

	// シェーダーの変更処理
	void ChangeShader(const std::shared_ptr<KdShader>& newShader, const std::string& customPath = "")
	{
		if (!newShader) return;
		EnsureShaderLayout();
		if (m_shader == newShader) { m_customShaderPath = customPath; return; }

		std::vector<Pass> oldPasses = std::move(m_passes);
		m_shader = newShader;
		m_customShaderPath = customPath;

		CreatePassesFromShader(&oldPasses);
	}

	// パス名から、Index取得
	int32_t GetPassIndexFromName(const std::string& name) const
	{
		EnsureShaderLayout();
		for (size_t i = 0; i < m_passes.size(); ++i)
		{
			auto pass = m_shader->GetPass(m_passes[i].m_passIndex);
			if (pass && pass->m_name == name) return static_cast<int32_t>(i);
		}
		return -1;
	}

	// Convert a rendering tag to the compact material index used by all parameter APIs.
	int32_t GetPassIndexFromTag(KdShader::PassTags tag) const
	{
		EnsureShaderLayout();
		for (size_t i = 0; i < m_passes.size(); ++i)
			if (m_passes[i].m_passIndex == static_cast<int32_t>(tag)) return static_cast<int32_t>(i);
		return -1;
	}

	// データをセット
	void SetData(const std::string& name);

	// エディタ表示
	void Editor_ImGui();
	bool LoadShaderFile(const std::string& path);
	const std::string& GetShaderError() const { return m_shaderError; }

	// 不透明？
	bool IsOpaque() const
	{
		EnsureShaderLayout();
		// 0番目のパスの定数バッファ情報から、半透明かどうかを判定する
		if (m_passes.empty())return true;
		if (m_passes[0].m_cBuffer == nullptr)return true;

		return !m_passes[0].m_cBuffer->GetLayoutInfo().IsTransparent();
	}

	// 透明フラグを設定する (旧版から継承。StarBeam / UFORing / Bom / VoxelizerComponent などが使用)
	void SetOpaque(bool setT) const
	{
		EnsureShaderLayout();
		if (m_passes.empty() || m_passes[0].m_cBuffer == nullptr) return;

		m_passes[0].m_cBuffer->GetLayoutInfo2(setT);
	}

	// コピー品？
	bool IsInstanced() const { return m_instanced; }

	// ハンドル定義
	using Handle = KdConstantBuffer::Handle;

	// ハンドル取得
	Handle GetHandle(uint32_t passIdx, const std::string& name) const
	{
		const Pass* pass = GetPass(passIdx);
		if (pass == nullptr || pass->m_cBuffer == nullptr) return nullptr;

		return pass->m_cBuffer->GetHandle(name);
	}

	// マテリアルの定数バッファに値をセット (文字列指定)
	// ・passIdx … パス番号
	// ・name … セットする変数名
	// ・data … セットするデータ
	template<class T>
	void SetValue(uint32_t passIdx, const std::string& name, const T& data)
	{
		Pass* pass = GetPass(passIdx);
		if (pass == nullptr)return;
		if (pass->m_cBuffer == nullptr)return;

		pass->m_cBuffer->SetValue(name, data);
	}

	// 値をセット (ハンドル指定・高速)
	template<class T>
	void SetValue(uint32_t passIdx, Handle handle, const T& data)
	{
		Pass* pass = GetPass(passIdx);
		if (pass == nullptr || pass->m_cBuffer == nullptr) return;

		pass->m_cBuffer->SetValue(handle, data);
	}

	// マテリアルの定数バッファから、値を取得
	// ・passIdx … パス番号
	// ・name … セットする変数名
	// ・retValue … 取得したデータを格納する変数
	template<class T>
	void GetValue(uint32_t passIdx, const std::string& name, T& retValue) const
	{
		const Pass* pass = GetPass(passIdx);
		if (pass == nullptr)return;
		if (pass->m_cBuffer == nullptr)return;

		pass->m_cBuffer->GetValue(name, retValue);
	}

	// 値を取得 (ハンドル指定・高速)
	template<class T>
	void GetValue(uint32_t passIdx, Handle handle, T& retValue) const
	{
		const Pass* pass = GetPass(passIdx);
		if (pass == nullptr || pass->m_cBuffer == nullptr) return;

		pass->m_cBuffer->GetValue(handle, retValue);
	}

	// テクスチャをセット (番号指定)
	void SetTexture(uint32_t passIdx, uint32_t bindIdx, const std::shared_ptr<KdTexture>& tex)
	{
		Pass* pass = GetPass(passIdx);
		if (pass == nullptr)return;

		pass->m_textures[bindIdx] = tex;
	}

	// テクスチャをセット (名前指定)
	void SetTexture(uint32_t passIdx, const std::string& name, const std::shared_ptr<KdTexture>& tex)
	{
		Pass* pass = GetPass(passIdx);
		if (pass == nullptr) return;

		// シェーダーパス取得
		auto shaderPass = m_shader->GetPass(pass->m_passIndex);
		if (shaderPass == nullptr) return;

		// 名前からスロット番号を検索
		auto info = shaderPass->GetResourceInputInfo(name);
		if (info)
		{
			// 見つかったスロットにセット
			pass->m_textures[info->m_bindIdx] = tex;
		}
		else
		{
			// 警告 (Debugのみ)
#ifdef _DEBUG
			OutputDebugStringA(("KdMaterial::SetTexture Warning: Texture '" + name + "' not found in Shader.\n").c_str());
#endif
		}
	}

	// マテリアルデータやシェーダーをデバイスへセットする
	// Uses the compact material index, like GetPass / SetValue / IsValidVS.
	bool SetToDevice(uint32_t passIdx);
	bool SetToDeviceByTag(KdShader::PassTags tag)
	{
		const auto index = GetPassIndexFromTag(tag);
		return index >= 0 && SetToDevice(static_cast<uint32_t>(index));
	}

	bool IsValidVS(uint32_t passIdx) const
	{
		const Pass* pass = GetPass(passIdx);
		if (pass == nullptr)return false;

		auto shaderPass = m_shader->GetPass(pass->m_passIndex);
		return shaderPass->m_VS != nullptr;
	}

	bool IsValidPS(uint32_t passIdx) const
	{
		const Pass* pass = GetPass(passIdx);
		if (pass == nullptr)return false;

		auto shaderPass = m_shader->GetPass(pass->m_passIndex);
		return shaderPass->m_PS != nullptr;
	}

	bool IsValidGS(uint32_t passIdx) const
	{
		const Pass* pass = GetPass(passIdx);
		if (pass == nullptr)return false;

		auto shaderPass = m_shader->GetPass(pass->m_passIndex);
		return shaderPass->m_GS != nullptr;
	}

	Pass* GetPass(uint32_t passIdx)
	{
		EnsureShaderLayout();
		if (passIdx >= m_passes.size())return nullptr;
		return &m_passes[passIdx];
	}
	const Pass* GetPass(uint32_t passIdx) const
	{
		EnsureShaderLayout();
		if (passIdx >= m_passes.size())return nullptr;
		return &m_passes[passIdx];
	}

	//===============================
	// Serialize / Deserialize
	//===============================
	// JSONデータから、クラスの内容を設定
	virtual void Deserialize(const nlohmann::json& jsonData);

	// このクラスの内容をJSONデータ化する
	virtual void Serialize(nlohmann::json& outJson) const;

private:
	void EnsureShaderLayout() const
	{
		if (!m_shader || m_shaderRevision == m_shader->GetRevision()) return;
		auto previous = std::move(m_passes);
		CreatePassesFromShader(&previous);
	}

	// m_shaderからパスを作成する
	// ・srcPasses：デートを引き継ぐ元マテリアルのパスたち。nullptrで引き継がない。
	void CreatePassesFromShader(const std::vector<Pass>* srcPasses) const
	{
		m_passes.clear();
		if (!m_shader) return;

		// 全シェーダーパスから、マテリアル作成
		for (int i = 0; i < m_shader->GetPasses().size(); i++)
		{
			auto srcPass = m_shader->GetPasses()[i];
			if (srcPass == nullptr)continue;

			Pass pass;
			pass.m_passIndex = i;
			const Pass* previous = nullptr;
			if (srcPasses)
				for (const auto& entry : *srcPasses)
					if (entry.m_passIndex == i) { previous = &entry; break; }
			// Remap textures by resource name, including slot changes after reload.
			auto oldShaderPass = i < m_layoutShaderPasses.size() ? m_layoutShaderPasses[i] : nullptr;
			for (const auto& resource : srcPass->GetResouceInputInfos())
			{
				if (resource.second.m_type != KdResourceInputLayoutInfo::Texture || resource.first >= 100) continue;
				pass.m_textures[resource.first] = nullptr;
				if (!previous || !oldShaderPass) continue;
				auto oldResource = oldShaderPass->GetResourceInputInfo(resource.second.m_name);
				if (!oldResource) continue;
				auto texture = previous->m_textures.find(oldResource->m_bindIdx);
				if (texture != previous->m_textures.end()) pass.m_textures[resource.first] = texture->second;
			}

			// シェーダーの定数バッファ情報
			auto cbInfo = srcPass->GetConstantBufferLayout(0);

			// 定数バッファ作成
			if (cbInfo != nullptr)
			{
				pass.m_cBuffer = std::make_shared<KdConstantBuffer>();

				if (!previous || !previous->m_cBuffer)
				{
					pass.m_cBuffer->CreateConstantBuffer(*cbInfo);
				}
				else
				{
					pass.m_cBuffer->CreateConstantBuffer(*cbInfo);
					const auto& source = *previous->m_cBuffer;
					const auto& input = source.GetWorkBuffer();
					auto& output = pass.m_cBuffer->EditWorkBuffer();
					// Preserve compatible named fields; new fields retain HLSL defaults.
					for (const auto& item : cbInfo->GetVariableMaps())
					{
						const auto& to = item.second;
						const auto* from = source.GetLayoutInfo().GetVariableInfo(item.first);
						if (!from || from->Type != to.Type || from->Rows != to.Rows ||
							from->Columns != to.Columns || from->Elements != to.Elements ||
							from->ByteSize != to.ByteSize || !from->ChildVariables.empty() || !to.ChildVariables.empty()) continue;
						if (static_cast<size_t>(from->StartOffset) + from->ByteSize > input.size() ||
							static_cast<size_t>(to.StartOffset) + to.ByteSize > output.size()) continue;
						memcpy(output.data() + to.StartOffset, input.data() + from->StartOffset, to.ByteSize);
					}

					// テクスチャ
				}
			}

			m_passes.push_back(pass);
		}
		m_layoutShaderPasses = m_shader->GetPasses();
		m_shaderRevision = m_shader->GetRevision();
	}

private:

	// マテリアル名
	std::string						m_name;

	// シェーダー
	std::shared_ptr<KdShader>		m_shader;

	// シェーダーパス単位のデータ
	mutable std::vector<Pass>		m_passes;
	mutable std::vector<std::shared_ptr<KdShaderPass>> m_layoutShaderPasses;
	mutable uint64_t m_shaderRevision = 0;
	std::string m_shaderError;

	// カスタムシェーダーのパス
	std::string						m_customShaderPath;

	// コピー品か？
	bool							m_instanced = false;

private:
	// コピー禁止用
	KdMaterial(const KdMaterial& src) = delete;
	void operator=(const KdMaterial& src) = delete;
};