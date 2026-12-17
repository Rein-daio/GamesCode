#include "KdMesh.h"

#if true
//=============================================================
//
// Mesh
//
//=============================================================
static bool SafeCalcBufferSize(size_t count, size_t elemSize, uint32_t& outSize)
{
	if (count == 0) {
		outSize = 0;
		return true;
	}
	size_t bytes = count * elemSize;
	if (bytes > UINT32_MAX) return false;
	outSize = static_cast<uint32_t>(bytes);
	return true;
}
bool KdMesh::Create(const std::string& parentDirPath, const std::vector<KdModelData::MeshData>& meshDatas)
{
	Release();

	m_srcMeshDatas = meshDatas;

	KdModelData::VertexData				vertexData;
	std::vector<KdModelData::FaceData>	faceDatas;

	//------------------------------
	// マテリアル単位で分割されているメッシュを
	// １つにまとめる
	//------------------------------
	{
		m_subsets.clear();
		uint32_t faceStart = 0;
		uint32_t vertexStart = 0;
		

		for (size_t im = 0; im < meshDatas.size(); im++)
		{
			//----------------------
			// サブセット情報の作成
			//----------------------
			KdMeshSubset subset;

			subset.MaterialNo = meshDatas[im].MaterialIndex;

			subset.FaceStart = faceStart;
			subset.FaceCount = (uint32_t)meshDatas[im].FaceDatas.size();

			m_subsets.push_back(subset);

			//----------------------
			// 頂点情報を合成
			//----------------------
			vertexData.Combine(meshDatas[im].Vertex);

			//----------------------
			// 面情報の合成
			//----------------------
			for (auto face : meshDatas[im].FaceDatas)
			{
				// 頂点Index調整
				face.Idx[0] += vertexStart;
				face.Idx[1] += vertexStart;
				face.Idx[2] += vertexStart;

				faceDatas.push_back(face);
			}

			// 追加された頂点数ぶん、開始Indexをずらす
			vertexStart += (uint32_t)meshDatas[im].Vertex.PosList.size();
			faceStart += subset.FaceCount;
		}
	}

	//------------------------------
	//------------------------------

	//------------------------------
	// 頂点バッファ(座標)作成
	//------------------------------
	if (vertexData.PosList.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.PosList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_Pos = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_Pos->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(KdVector3) * (uint32_t)vertexData.PosList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}

		// AA境界データ作成
		DirectX::BoundingBox::CreateFromPoints(m_aabb, vertexData.PosList.size(), &vertexData.PosList[0], sizeof(KdVector3));
		// 境界球データ作成
		DirectX::BoundingSphere::CreateFromPoints(m_bs, vertexData.PosList.size(), &vertexData.PosList[0], sizeof(KdVector3));

		m_stride.push_back(sizeof(KdVector3));
		m_offset.push_back(0);

		m_vertexCount = (uint32_t)vertexData.PosList.size();
	}
	else
	{
		m_stride.push_back(sizeof(KdVector3));
		m_offset.push_back(0);
	}

	//------------------------------
	// 頂点バッファ(UV)作成
	//------------------------------
	if (vertexData.UVList.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.UVList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_UV = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_UV->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(KdVector2) * (uint32_t)vertexData.UVList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}
	}

	m_stride.push_back(sizeof(KdVector2));
	m_offset.push_back(0);

	//------------------------------
	// 頂点バッファ(Tangent)作成
	//------------------------------
	if(vertexData.TangentList.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.TangentList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_Tangent = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_Tangent->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(KdVector3) * (uint32_t)vertexData.TangentList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}

	}

	m_stride.push_back(sizeof(KdVector3));
	m_offset.push_back(0);

	//------------------------------
	// 頂点バッファ(Normal)作成
	//------------------------------
	if (vertexData.NormalList.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.NormalList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_Normal = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_Normal->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(KdVector3) * (uint32_t)vertexData.NormalList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}

	}

	m_stride.push_back(sizeof(KdVector3));
	m_offset.push_back(0);

	//------------------------------
	// 頂点バッファ(Color)作成
	//------------------------------
	if (vertexData.ColorList.size() >= 1)
	{
		std::vector<UINT> tmpBuffer;

		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.ColorList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_Color = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_Color->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(vertexData.ColorList[0]) * (uint32_t)vertexData.ColorList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}

	}

	m_stride.push_back(sizeof(vertexData.ColorList[0]));
	m_offset.push_back(0);

	//------------------------------
	// 頂点バッファ(SkinIndexList)作成
	//------------------------------
	if (vertexData.SkinIndexList.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.SkinIndexList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_SkinIndex = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_SkinIndex->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(vertexData.SkinIndexList[0]) * (uint32_t)vertexData.SkinIndexList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}
	}

	m_stride.push_back(sizeof(vertexData.SkinIndexList[0]));
	m_offset.push_back(0);

	//------------------------------
	// 頂点バッファ(SkinWeightList)作成
	//------------------------------
	if (vertexData.SkinWeightList.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &vertexData.SkinWeightList[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_vb_SkinWeight = std::make_shared<KdBuffer>();
		if (FAILED(m_vb_SkinWeight->Create(D3D11_BIND_VERTEX_BUFFER, sizeof(vertexData.SkinWeightList[0]) * (uint32_t)vertexData.SkinWeightList.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}
	}

	// １頂点サイズ情報
	m_stride.push_back(sizeof(vertexData.SkinWeightList[0]));
	m_offset.push_back(0);

	//------------------------------
	// スキンメッシュ専用
	//------------------------------
	/*
	if (m_vb_SkinIndex != nullptr)
	{
		m_vs_SkinnedPos = std::make_shared<KdBuffer>();
		m_vs_SkinnedPos->CreateStreamOutputBuffer(m_vb_Pos->GetBufferSize());

		m_vs_SkinnedTangent = std::make_shared<KdBuffer>();
		m_vs_SkinnedTangent->CreateStreamOutputBuffer(m_vb_Tangent->GetBufferSize());

		m_vs_SkinnedNormal = std::make_shared<KdBuffer>();
		m_vs_SkinnedNormal->CreateStreamOutputBuffer(m_vb_Normal->GetBufferSize());
	}
	*/

	//------------------------------
	// インデックスバッファ作成
	//------------------------------
	if (faceDatas.size() >= 1)
	{
		// 書き込むデータ
		D3D11_SUBRESOURCE_DATA initData;
		initData.pSysMem = &faceDatas[0];				// バッファに書き込む頂点配列の先頭アドレス
		initData.SysMemPitch = 0;
		initData.SysMemSlicePitch = 0;

		// バッファ作成
		m_ib = std::make_shared<KdBuffer>();
		if (FAILED(m_ib->Create(D3D11_BIND_INDEX_BUFFER, sizeof(KdModelData::FaceData) * (uint32_t)faceDatas.size(), D3D11_USAGE_DEFAULT, 0, &initData)))
		{
			Release();
			return false;
		}
	}

	/*
	//------------------------------
	// マテリアル
	//------------------------------

	// シェーダー
	auto shader = KdShaderManager::GetInstance().GetShader("Lit");



	// マテリアル作成
	m_material = shader->CreateMaterial();

	meshDatas[0].materialIndex;
	m_material->SetData(meshData.material.Name);

	// 基本色
	m_material->SetValue(0, "g_BaseColor", meshData.material.BaseColor);
	// メタリック
	m_material->SetValue(0, "g_Metallic", meshData.material.Metallic);
	// スムーズネス
	m_material->SetValue(0, "g_Smoothness", meshData.material.Smoothness);
	// 放射色
	m_material->SetValue(0, "g_EmissiveColor", meshData.material.EmissiveColor);

	// 0番目のパス固定で使用
	auto shaderPass = shader->GetPass(0);

	// テクスチャ
	for (auto&& info : shaderPass->GetResouceInputInfos())
	{
		// 基本テクスチャ
		if (info.second.m_name == "g_baseMap")
		{
			auto tex = KdCoreSystem::GetInstance().m_loadTextureProc(parentDirPath + "\\" + meshData.material.BaseMapFilename);
			if(tex->IsValid())
			{
				m_material->SetTexture(0, info.second.m_bindIdx, tex);
			}
			else
			{
				m_material->SetTexture(0, info.second.m_bindIdx, D3D.GetDotWhiteTex());
			}
		}
		else if (info.second.m_name == "g_normalMap")
		{
			auto tex = KdCoreSystem::GetInstance().m_loadTextureProc(parentDirPath + "\\" + meshData.material.NormalMapFilename);
			if (tex->IsValid())
			{
				m_material->SetTexture(0, info.second.m_bindIdx, tex);
			}
			else
			{
				m_material->SetTexture(0, info.second.m_bindIdx, D3D.GetDotNormalTex());
			}
		}
		else if (info.second.m_name == "g_metallicSmoothnesMap")
		{
			std::filesystem::path baseTexPath = meshData.material.BaseMapFilename;
			std::string smMapFilename = baseTexPath.stem().generic_string() + ".ms" + baseTexPath.extension().generic_string();


			auto tex = KdCoreSystem::GetInstance().m_loadTextureProc(parentDirPath + "\\" + smMapFilename);
			if (tex->IsValid())
			{
				m_material->SetTexture(0, info.second.m_bindIdx, tex);
			}
			else
			{
				m_material->SetTexture(0, info.second.m_bindIdx, D3D.GetDotWhiteTex());
			}
		}
		else if (info.second.m_name == "g_emissiveMap")
		{
			auto tex = KdCoreSystem::GetInstance().m_loadTextureProc(parentDirPath + "\\" + meshData.material.EmissiveMapFilename);
			if (tex->IsValid())
			{
				m_material->SetTexture(0, info.second.m_bindIdx, tex);
			}
			else
			{
				m_material->SetTexture(0, info.second.m_bindIdx, D3D.GetDotWhiteTex());
			}
		}

	}
	*/
	return true;
}

bool KdMesh::CreateFromMeshDatas(const std::vector<KdModelData::MeshData>& meshDatas, bool keepSourceMeshDatas)
{
	Release();

	if (keepSourceMeshDatas) m_srcMeshDatas = meshDatas;

	KdModelData::VertexData vertexData;
	std::vector<KdModelData::FaceData> faceDatas;

	m_subsets.clear();
	uint32_t faceStart = 0;
	uint32_t vertexStart = 0;

	for (size_t im = 0; im < meshDatas.size(); im++)
	{
		KdMeshSubset subset;
		subset.MaterialNo = meshDatas[im].MaterialIndex;
		subset.FaceStart = faceStart;
		subset.FaceCount = (uint32_t)meshDatas[im].FaceDatas.size();
		m_subsets.push_back(subset);

		// 補完が必要なときだけコピーして直す（通常は参照のまま使い、メッシュの丸ごとコピーを避ける）
		const KdModelData::MeshData* pMd = &meshDatas[im];
		KdModelData::MeshData fixedMd;
		if (pMd->Vertex.NormalList.empty() || (pMd->Vertex.ColorList.empty() && !pMd->Vertex.PosList.empty()))
		{
			fixedMd = meshDatas[im];
			pMd = &fixedMd;
			auto& md = fixedMd;

			// 法線が空なら補完する
			if (md.Vertex.NormalList.empty())
			{
				md.Vertex.NormalList.resize(md.Vertex.PosList.size(), KdVector3(0.0f, 1.0f, 0.0f));
				for (auto& face : md.FaceDatas)
				{
					auto& p0 = md.Vertex.PosList[face.Idx[0]];
					auto& p1 = md.Vertex.PosList[face.Idx[1]];
					auto& p2 = md.Vertex.PosList[face.Idx[2]];
					KdVector3 n = (p1 - p0).Cross(p2 - p0);
					n.Normalize();
					md.Vertex.NormalList[face.Idx[0]] = n;
					md.Vertex.NormalList[face.Idx[1]] = n;
					md.Vertex.NormalList[face.Idx[2]] = n;
				}
			}

			// 頂点カラーが空(=このMeshDataだけ色情報が無い)場合は白(不透明)で埋めて、
			// 他のMeshDataと結合したときに配列長がズレないようにする
			if (md.Vertex.ColorList.empty() && !md.Vertex.PosList.empty())
			{
				md.Vertex.ColorList.resize(md.Vertex.PosList.size(), 0xFFFFFFFF);
			}
		}
		const KdModelData::MeshData& md = *pMd;

		vertexData.Combine(md.Vertex);

		for (auto face : md.FaceDatas)
		{
			face.Idx[0] += vertexStart;
			face.Idx[1] += vertexStart;
			face.Idx[2] += vertexStart;
			faceDatas.push_back(face);
		}

		vertexStart += (uint32_t)md.Vertex.PosList.size();
		faceStart += subset.FaceCount;
	}

	// 頂点バッファ(Pos)
	if (!vertexData.PosList.empty())
	{
		D3D11_SUBRESOURCE_DATA init = {};
		init.pSysMem = vertexData.PosList.data();
		m_vb_Pos = std::make_shared<KdBuffer>();
		m_vb_Pos->Create(D3D11_BIND_VERTEX_BUFFER,
			sizeof(KdVector3) * (uint32_t)vertexData.PosList.size(),
			D3D11_USAGE_DEFAULT, 0, &init);
		m_vertexCount = (uint32_t)vertexData.PosList.size();
		DirectX::BoundingBox::CreateFromPoints(m_aabb,
			vertexData.PosList.size(), vertexData.PosList.data(), sizeof(KdVector3));
		DirectX::BoundingSphere::CreateFromPoints(m_bs,
			vertexData.PosList.size(), vertexData.PosList.data(), sizeof(KdVector3));
	}
	m_stride.push_back(sizeof(KdVector3));
	m_offset.push_back(0);

	// 頂点バッファ(UV)
	if (!vertexData.UVList.empty())
	{
		D3D11_SUBRESOURCE_DATA init = {};
		init.pSysMem = vertexData.UVList.data();
		m_vb_UV = std::make_shared<KdBuffer>();
		m_vb_UV->Create(D3D11_BIND_VERTEX_BUFFER,
			sizeof(KdVector2) * (uint32_t)vertexData.UVList.size(),
			D3D11_USAGE_DEFAULT, 0, &init);
	}
	m_stride.push_back(sizeof(KdVector2));
	m_offset.push_back(0);

	// 頂点バッファ(Tangent)
	if (!vertexData.TangentList.empty())
	{
		D3D11_SUBRESOURCE_DATA init = {};
		init.pSysMem = vertexData.TangentList.data();
		m_vb_Tangent = std::make_shared<KdBuffer>();
		m_vb_Tangent->Create(D3D11_BIND_VERTEX_BUFFER,
			sizeof(KdVector3) * (uint32_t)vertexData.TangentList.size(),
			D3D11_USAGE_DEFAULT, 0, &init);
	}
	m_stride.push_back(sizeof(KdVector3));
	m_offset.push_back(0);

	// 頂点バッファ(Normal)
	if (!vertexData.NormalList.empty())
	{
		D3D11_SUBRESOURCE_DATA init = {};
		init.pSysMem = vertexData.NormalList.data();
		m_vb_Normal = std::make_shared<KdBuffer>();
		m_vb_Normal->Create(D3D11_BIND_VERTEX_BUFFER,
			sizeof(KdVector3) * (uint32_t)vertexData.NormalList.size(),
			D3D11_USAGE_DEFAULT, 0, &init);
	}
	m_stride.push_back(sizeof(KdVector3));
	m_offset.push_back(0);

	// ★★★ 修正: 頂点バッファ(Color) ★★★
	// これまでは stride/offset を積むだけで、バッファ本体(m_vb_Color)を
	// 一切作成していなかった(常にnullptrのまま)。Create()と同じ手順で実体を作る。
	// また、stride の型指定が誤っており(sizeof(Math::Color)=16バイト相当を積んでいたが、
	// 実データは ColorList=std::vector<uint32_t> で1頂点4バイト)、
	// 仮にバッファだけ作っても入力アセンブラが誤った間隔でメモリを読む状態だった。
	if (!vertexData.ColorList.empty())
	{
		D3D11_SUBRESOURCE_DATA init = {};
		init.pSysMem = vertexData.ColorList.data();
		m_vb_Color = std::make_shared<KdBuffer>();
		m_vb_Color->Create(D3D11_BIND_VERTEX_BUFFER,
			sizeof(uint32_t) * (uint32_t)vertexData.ColorList.size(),
			D3D11_USAGE_DEFAULT, 0, &init);
	}
	m_stride.push_back(sizeof(uint32_t)); // ★ Math::Color(16byte) → uint32_t(4byte) に修正
	m_offset.push_back(0);

	// インデックスバッファ
	if (!faceDatas.empty())
	{
		D3D11_SUBRESOURCE_DATA init = {};
		init.pSysMem = faceDatas.data();
		m_ib = std::make_shared<KdBuffer>();
		m_ib->Create(D3D11_BIND_INDEX_BUFFER,
			sizeof(KdModelData::FaceData) * (uint32_t)faceDatas.size(),
			D3D11_USAGE_DEFAULT, 0, &init);
	}

	return true;
}


std::shared_ptr<KdMeshGPUSkinningData> KdMesh::CreateGPUSkinningData()
{
	auto data = std::make_shared<KdMeshGPUSkinningData>();

	if (m_vb_SkinIndex != nullptr && m_vb_Pos != nullptr)
	{
		data->m_vs_SkinnedPos = std::make_shared<KdBuffer>();
		data->m_vs_SkinnedPos->CreateStreamOutputBuffer(m_vb_Pos->GetBufferSize());

		data->m_vs_SkinnedTangent = std::make_shared<KdBuffer>();
		data->m_vs_SkinnedTangent->CreateStreamOutputBuffer(m_vb_Tangent->GetBufferSize());

		data->m_vs_SkinnedNormal = std::make_shared<KdBuffer>();
		data->m_vs_SkinnedNormal->CreateStreamOutputBuffer(m_vb_Normal->GetBufferSize());
	}

	return data;
}


void KdMesh::SetToDevice(const KdMeshGPUSkinningData* skinnedData) const
{
	if (m_vb_Pos == nullptr) return;

	std::vector<ID3D11Buffer*>	buffers;

	// 0 : 座標
	if (skinnedData == nullptr || skinnedData->m_vs_SkinnedPos == nullptr)
	{
		buffers.push_back(m_vb_Pos->GetBuffer().Get());
	}
	else
	{
		buffers.push_back(skinnedData->m_vs_SkinnedPos->GetBuffer().Get());
	}
	
	// 1 : UV
	if (m_vb_UV != nullptr)
	{
		buffers.push_back(m_vb_UV->GetBuffer().Get());
	}
	else
	{
		buffers.push_back(nullptr);
	}
	
	// 2 : Tangent
	if (m_vb_Tangent != nullptr)
	{
		// スキニング済み頂点バッファがない時は、通常の頂点バッファをセット
		if (skinnedData == nullptr || skinnedData->m_vs_SkinnedTangent == nullptr)
		{
			buffers.push_back(m_vb_Tangent->GetBuffer().Get());
		}
		// スキニング済み頂点バッファがある時は、それをセット
		else
		{
			buffers.push_back(skinnedData->m_vs_SkinnedTangent->GetBuffer().Get());
		}
	}
	else
	{
		buffers.push_back(nullptr);
	}

	// 3 : Normal
	if (m_vb_Normal != nullptr)
	{
		if (skinnedData == nullptr || skinnedData->m_vs_SkinnedNormal == nullptr)
		{
			buffers.push_back(m_vb_Normal->GetBuffer().Get());
		}
		else
		{
			buffers.push_back(skinnedData->m_vs_SkinnedNormal->GetBuffer().Get());
		}
	}
	else
	{
		buffers.push_back(nullptr);
	}

	// 4 : Color
	if (m_vb_Color != nullptr)
	{
		buffers.push_back(m_vb_Color->GetBuffer().Get());
	}
	else
	{
		buffers.push_back(nullptr);
	}

	/*
	// 5 : 
	if (m_vb_SkinIndex != nullptr)
		buffers.push_back(m_vb_SkinIndex->GetBuffer().Get());
	else
		buffers.push_back(nullptr);

	// 6 : 
	if (m_vb_SkinWeight != nullptr)
		buffers.push_back(m_vb_SkinWeight->GetBuffer().Get());
	else
		buffers.push_back(nullptr);
	*/

	D3D.GetDevContext()->IASetVertexBuffers(0, (uint32_t)buffers.size(), &buffers[0], &m_stride[0], &m_offset[0]);

	// インデックスバッファセット
	if (m_ib != nullptr)
	{
		D3D.GetDevContext()->IASetIndexBuffer(m_ib->GetBuffer().Get(), DXGI_FORMAT_R32_UINT, 0);
	}

	//プリミティブ・トポロジーをセット
	D3D.GetDevContext()->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}
//void KdMesh::SetToDevice2(ID3D11DeviceContext* dc)
//{
//	ID3D11Buffer* buffers[5] = {
//		m_vb_Pos ? m_vb_Pos->GetBuffer().Get() : nullptr,
//		m_vb_UV ? m_vb_UV->GetBuffer().Get() : nullptr,
//		m_vb_Tangent ? m_vb_Tangent->GetBuffer().Get() : nullptr,
//		m_vb_Normal ? m_vb_Normal->GetBuffer().Get() : nullptr,
//		m_vb_Color ? m_vb_Color->GetBuffer().Get() : nullptr,
//	};
//	UINT strides[5] = {
//		m_vb_Pos ? (UINT)sizeof(KdVector3) : 0,
//		m_vb_UV ? (UINT)sizeof(KdVector2) : 0,
//		m_vb_Tangent ? (UINT)sizeof(KdVector3) : 0,
//		m_vb_Normal ? (UINT)sizeof(KdVector3) : 0,
//		m_vb_Color ? (UINT)sizeof(DirectX::XMFLOAT4) : 0,
//	};
//	UINT offsets[5] = { 0, 0, 0, 0, 0 };
//	D3D.GetDevContext()->IASetVertexBuffers(0, 5, buffers, strides, offsets);
//
//	// ★ 追加：インデックスバッファをセットする
//	if (m_ib)
//	{
//		// FaceData::Idx の型に合わせてフォーマットを指定してください
//		// 例: uint32_t なら DXGI_FORMAT_R32_UINT、uint16_t なら DXGI_FORMAT_R16_UINT
//		D3D.GetDevContext()->IASetIndexBuffer(m_ib->GetBuffer().Get(), DXGI_FORMAT_R32_UINT, 0);
//	}
//	else
//	{
//		D3D.GetDevContext()->IASetIndexBuffer(nullptr, DXGI_FORMAT_R32_UINT, 0);
//	}
//}
void KdMesh::GPUSkinning(KdMeshGPUSkinningData& skinningData) const
{
	// スキンメッシュのみ
	if (IsSkinMesh() == false)return;
	if (m_vb_Pos == nullptr) return;

	auto* buffer = m_vb_Pos->GetBuffer().Get();

	// 使用する頂点バッファ
	std::array<ID3D11Buffer*, 5> buffers =
	{
		m_vb_Pos->GetBuffer().Get(),		// 座標
		m_vb_Tangent->GetBuffer().Get(),	// 接線
		m_vb_Normal->GetBuffer().Get(),		// 法線
		m_vb_SkinIndex->GetBuffer().Get(),	// スキンインデックス
		m_vb_SkinWeight->GetBuffer().Get(),	// スキンウェイト
	};
	// 各頂点バッファの、１項目のバイト数
	std::array<UINT, 5>			stride = {12, 12, 12, 8, 16};
	std::array<UINT, 5>			offset = {0, 0, 0, 0, 0};

	// 頂点バッファたちをセット
	D3D.GetDevContext()->IASetVertexBuffers(0, (uint32_t)buffers.size(), &buffers[0], &stride[0], &offset[0]);
	// インデックスバッファをセット
	D3D.GetDevContext()->IASetIndexBuffer(m_ib->GetBuffer().Get(), DXGI_FORMAT_R32_UINT, 0);

	// Stream Output用、出力先頂点バッファ
	std::vector<ID3D11Buffer*> outputBuffers =
	{
		skinningData.m_vs_SkinnedPos->GetBuffer().Get(),		// 座標 書き込み先
		skinningData.m_vs_SkinnedTangent->GetBuffer().Get(),	// 接線 書き込み先
		skinningData.m_vs_SkinnedNormal->GetBuffer().Get(),		// 法線 書き込み先
	};

	// GPUスキニングを実行
	KdShaderManager::GetInstance().m_skinningShader.DrawToStreamOutput(m_vertexCount, outputBuffers);

	// 頂点バッファたちを解除
	std::array<ID3D11Buffer*, buffers.size()> nullBuffer = {};
	D3D.GetDevContext()->IASetVertexBuffers(0, (uint32_t)buffers.size(), &nullBuffer[0], &stride[0], &offset[0]);
}

void KdMesh::DrawSubset(uint32_t subsetNo) const
{
	// 範囲外のサブセットはスキップ
	if (subsetNo >= (int)m_subsets.size())return;
	// 面数が0なら描画スキップ
	if (m_subsets[subsetNo].FaceCount == 0)return;

	// 描画
	D3D.GetDevContext()->DrawIndexed(m_subsets[subsetNo].FaceCount * 3, m_subsets[subsetNo].FaceStart * 3, 0);
}
bool KdMesh::RebuildIndexBufferFromSource()
{
	if (m_srcMeshDatas.empty()) return false;

	std::vector<uint32_t> indices;
	indices.reserve(4096);

	m_subsets.clear();

	uint32_t faceStart = 0;

	for (const auto& mesh : m_srcMeshDatas)
	{
		KdMeshSubset subset;
		subset.MaterialNo = mesh.MaterialIndex;
		subset.FaceStart = faceStart;
		subset.FaceCount = (uint32_t)mesh.FaceDatas.size();

		for (const auto& face : mesh.FaceDatas)
		{
			indices.push_back(face.Idx[0]);
			indices.push_back(face.Idx[1]);
			indices.push_back(face.Idx[2]);
		}

		faceStart += subset.FaceCount;
		m_subsets.push_back(subset);
	}

	m_indexCount = (uint32_t)indices.size();

	if (m_indexCount == 0)
	{
		m_ib = nullptr;
		return true;
	}

	// -----------------------------
	// ★ KdBuffer::Create() に合わせた正しい呼び出し
	// -----------------------------
	D3D11_SUBRESOURCE_DATA initData = {};
	initData.pSysMem = indices.data();

	m_ib = std::make_shared<KdBuffer>();
	if (!m_ib->Create(
		D3D11_BIND_INDEX_BUFFER,          // bindFlags
		sizeof(uint32_t) * m_indexCount,  // bufferSize
		D3D11_USAGE_DEFAULT,              // bufferUsage
		0,                                // structureByteStride（構造化バッファでないので 0）
		&initData                         // 初期データ
	))
	{
		m_ib = nullptr;
		return false;
	}

	return true;
}
#endif

bool KdModel::CreateFromModelData(const KdModelData& data)
{

	Release();

	m_assetPath = ""; // リアルタイム生成なので空

	// --- 1. マテリアル生成 ---
	m_materials.clear();
	for (const auto& m : data.m_materials)
	{
		// Litシェーダーを使用してマテリアルを作成
		auto shader = KdShaderManager::GetInstance().GetShader("Lit");
		if (!shader) shader = KdShaderManager::GetInstance().GetShader("Standard3D");
		/*if (!shader)
		{ 
			auto shader = KdShaderManager::GetInstance().GetShader("Unlit");
		};*/
		
		if (!shader) return false;

		auto mat = shader->CreateMaterial();
		mat->SetData(m.Name);
		mat->SetValue(0, "g_BaseColor", m.BaseColor);
		m_materials.push_back(mat);
	}

	// --- 2. ノード生成 ---
	m_allNodes.clear();
	m_meshIndices.clear();
	m_boneIndices.clear();

	for (size_t i = 0; i < data.m_allNodes.size(); i++)
	{
		const auto& srcNode = data.m_allNodes[i];
		Node node;
		node.NodeName = srcNode.NodeName;
		node.NodeIndex = (int)i;
		node.ParentIndex = srcNode.ParentIndex;
		node.Transform.SetLocalMatrix(srcNode.LocalTransform);

		// メッシュがあるノードを登録
		if (!srcNode.m_meshDatas.empty())
		{
			node.Mesh = std::make_shared<KdMesh>();
			// 親パスは空で作成
			if (node.Mesh->Create("", srcNode.m_meshDatas))
			{
				m_meshIndices.push_back((uint32_t)i);
			}
		}
		
		// ボーンインデックスの同期（もしあれば）
		if (srcNode.BoneIndex >= 0)
		{
			node.BoneIndex = srcNode.BoneIndex;
			m_boneIndices.push_back((uint32_t)i);
		}

		m_allNodes.push_back(node);
	}

	// 親子構造のリンク（Transformのポインタ接続）
	for (auto& node : m_allNodes)
	{
		if (node.ParentIndex >= 0 && node.ParentIndex < (int)m_allNodes.size())
		{
			node.Transform.m_parent = &m_allNodes[node.ParentIndex].Transform;
			m_allNodes[node.ParentIndex].Transform.m_children.push_back(&node.Transform);
		}
	}

	return true;
}
bool KdModel::Load(const std::string& filepath)
{
	Release();

	//------------------------------
	// メッシュモデルファイル読み込み
	//------------------------------
	KdModelData scene;
	if (KdModelLoader::Load(filepath, &scene) == false) return false;

	// パス
	std::filesystem::path path = filepath;
	std::string parentPath = path.parent_path().generic_string();

	m_assetPath = filepath;

	m_boneIndices = scene.m_boneIndices;
	m_meshIndices = scene.m_meshIndices;

	//------------------------------
	// マテリアル設定
	//------------------------------
	for (auto&& material : scene.m_materials)
	{
		if (material.Name == "")continue;

		// シェーダー
		auto shader = KdShaderManager::GetInstance().GetShader("Lit");

		// マテリアル作成
		auto mate = shader->CreateMaterial();

		mate->SetData(material.Name);

		// 基本色
		mate->SetValue(0, "g_BaseColor", material.BaseColor);
		// メタリック
		mate->SetValue(0, "g_Metallic", material.Metallic);
		// スムーズネス
		mate->SetValue(0, "g_Smoothness", material.Smoothness);
		// 放射色
		mate->SetValue(0, "g_EmissiveColor", material.EmissiveColor);

		// 0番目のパス固定で使用
		auto shaderPass = shader->GetPass(0);

		// テクスチャ
		for (auto&& info : shaderPass->GetResouceInputInfos())
		{
			// 基本テクスチャ
			if (info.second.m_name.find("g_baseMap") != std::string::npos)
			{
				if (!material.BaseMapFilename.empty())
				{
					auto tex = KdResourceManager::GetInstance().LoadAsset<KdTexture>(parentPath + "\\" + material.BaseMapFilename);
					if (tex != nullptr)
					{
						mate->SetTexture(0, info.second.m_bindIdx, tex);
					}
					else
					{
						mate->SetTexture(0, info.second.m_bindIdx, nullptr);
					}
				}
				else
				{
					// 明示的にテクスチャ無しをセット（デフォルトテクスチャは後でマテリアル側で置換）
					mate->SetTexture(0, info.second.m_bindIdx, nullptr);
				}
			}
			else if (info.second.m_name.find("g_normalMap") != std::string::npos)
			{
				if (!material.NormalMapFilename.empty())
				{
					auto tex = KdResourceManager::GetInstance().LoadAsset<KdTexture>(parentPath + "\\" + material.NormalMapFilename);
					if (tex != nullptr)
					{
						mate->SetTexture(0, info.second.m_bindIdx, tex);
					}
					else
					{
						mate->SetTexture(0, info.second.m_bindIdx, nullptr);
					}
				}
				else
				{
					mate->SetTexture(0, info.second.m_bindIdx, nullptr);
				}
			}
			else if (info.second.m_name.find("g_metallicSmoothnesMap") != std::string::npos)
			{
				// BaseMapFilename が空の場合は .ms 推測を試さない
				if (!material.BaseMapFilename.empty())
				{
					std::filesystem::path baseTexPath = material.BaseMapFilename;
					std::string smMapFilename = baseTexPath.stem().generic_string() + ".ms" + baseTexPath.extension().generic_string();

					auto tex = KdResourceManager::GetInstance().LoadAsset<KdTexture>(parentPath + "\\" + smMapFilename);
					if (tex != nullptr)
					{
						mate->SetTexture(0, info.second.m_bindIdx, tex);
					}
					else
					{
						mate->SetTexture(0, info.second.m_bindIdx, nullptr);
					}
				}
				else
				{
					mate->SetTexture(0, info.second.m_bindIdx, nullptr);
				}
			}
			else if (info.second.m_name.find("g_emissiveMap") != std::string::npos)
			{
				if (!material.EmissiveMapFilename.empty())
				{
					auto tex = KdResourceManager::GetInstance().LoadAsset<KdTexture>(parentPath + "\\" + material.EmissiveMapFilename);
					if (tex != nullptr)
					{
						mate->SetTexture(0, info.second.m_bindIdx, tex);
					}
					else
					{
						mate->SetTexture(0, info.second.m_bindIdx, nullptr);
					}
				}
				else
				{
					mate->SetTexture(0, info.second.m_bindIdx, nullptr);
				}
			}

		}

		m_materials.push_back(mate);
	}

	//------------------------------
	// ノード設定
	//------------------------------

	m_allNodes.clear();
	m_allNodes.resize(scene.m_allNodes.size());

	for (uint32_t i = 0; i < scene.m_allNodes.size(); i++)
	{
		auto& srcNode = scene.m_allNodes[i];
		Node& node = m_allNodes[i];

		node.NodeName = srcNode.NodeName;
		node.NodeIndex = srcNode.NodeIndex;
		node.BoneIndex = srcNode.BoneIndex;
		node.Children = srcNode.Children;

		node.ParentIndex = srcNode.ParentIndex;

		node.Transform.SetLocalMatrix(srcNode.LocalTransform);
		node.BoneOffsetMatrix = srcNode.BoneOffsetMatrix;

		// メッシュ作成
		if (srcNode.m_meshDatas.empty() == false)
		{
			node.Mesh = std::make_shared<KdMesh>();
			if (node.Mesh->Create(parentPath, srcNode.m_meshDatas))
			{
				if (node.Mesh->IsSkinMesh())
				{
					m_hasSkinMesh = true;
				}
			}
		}

		// 親を参照
		if (srcNode.ParentIndex >= 0 && srcNode.ParentIndex < (int)m_allNodes.size())
		{
			node.Transform.m_parent = &m_allNodes[srcNode.ParentIndex].Transform;
		}

		// 子を参照
		for (size_t iChild = 0; iChild < srcNode.Children.size(); iChild++)
		{
			int childIdx = srcNode.Children[iChild];
			if (childIdx >= 0 && childIdx < (int)m_allNodes.size())
			{
				node.Transform.m_children.push_back(&m_allNodes[childIdx].Transform);
			}
		}
	}

	// アニメーションデータコピー
	m_animations = scene.m_animations;

	return true;
}
