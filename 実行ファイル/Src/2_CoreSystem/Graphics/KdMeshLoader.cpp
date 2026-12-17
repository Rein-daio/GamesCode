#include "KdMeshLoader.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

// Assimp 5.0.1など古いバージョンで未定義の場合の対策
#ifndef AI_MATKEY_BASE_COLOR
#define AI_MATKEY_BASE_COLOR "$clr.base", 0, 0
#endif

#ifndef AI_MATKEY_METALLIC_FACTOR
#define AI_MATKEY_METALLIC_FACTOR "$mat.metallicFactor", 0, 0
#endif

#ifndef AI_MATKEY_ROUGHNESS_FACTOR
#define AI_MATKEY_ROUGHNESS_FACTOR "$mat.roughnessFactor", 0, 0
#endif

bool KdModelLoader::Load(const std::string& filename, KdModelData* outData)
{
	if (outData == nullptr) return false;

	outData->Clear();

//	outData->m_filepath = filename;

	/*
	// メタファイル
	{
		nlohmann::json metaData;
		std::ifstream ifs(filename + ".kdfwmeta");
		if (ifs)
		{
			ifs >> metaData;
		}
	}
	*/

	//--------------------------------
	// モデルロード(assimp)
	//--------------------------------
	//--------------------------------
// モデルロード(assimp)
//--------------------------------
	Assimp::Importer importer;

	uint32_t flag = aiProcess_Triangulate |
		aiProcess_MakeLeftHanded | aiProcess_FlipWindingOrder |
		aiProcess_CalcTangentSpace | aiProcess_FlipUVs |
		aiProcess_GenSmoothNormals |
		aiProcess_ImproveCacheLocality;
	OutputDebugStringA(
		("Load Request : [" + filename + "]\n").c_str()
	);
	const aiScene* pScene = importer.ReadFile(filename, flag);

	if (!pScene)
	{
		OutputDebugStringA(("Assimp failed to load: " + filename + "\n").c_str());
		OutputDebugStringA(("Assimp error: " + std::string(importer.GetErrorString()) + "\n").c_str());
		return false;
	}



	// あとでメッシュを作成する用の仮データ
	struct TempCreateMeshData
	{
		aiNode*		SrcNode = nullptr;
		int			DestNodeIndex = 0;
	};
	std::vector<TempCreateMeshData> tempCreateMeshDatas;

	//--------------------------------
	// マテリアルリスト
	//--------------------------------
	outData->m_materials.resize(pScene->mNumMaterials);
	for (uint32_t iMate = 0; iMate < pScene->mNumMaterials; iMate++)
	{
		auto pMate = pScene->mMaterials[iMate];

		KdModelData::MaterialData& destMaterial = outData->m_materials[iMate];

		std::vector<std::string> keys;
		for (uint32_t i = 0; i < pMate->mNumProperties; i++)
		{
			auto prop = pMate->mProperties[i];
			keys.push_back(prop->mKey.C_Str());
		}

		// 名前
		aiString name;
		if (pMate->Get(AI_MATKEY_NAME, name) == AI_SUCCESS)
		{
			destMaterial.Name = name.C_Str();
		}

		// 基本テクスチャ名
		aiString path;
		if (pMate->Get(AI_MATKEY_TEXTURE_DIFFUSE(0), path) == AI_SUCCESS)
		{
			destMaterial.BaseMapFilename = path.C_Str();
		}

		// 基本色
		aiColor4D color;
		if (pMate->Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS)
		{
			destMaterial.BaseColor = { color.r, color.g, color.b, color.a };
		}
		float alpha = 1;
		if (pMate->Get(AI_MATKEY_OPACITY, alpha) == AI_SUCCESS)
		{
			destMaterial.BaseColor.w = alpha;
		}

		// 法線マップ
		if (pMate->Get(AI_MATKEY_TEXTURE_NORMALS(0), path) == AI_SUCCESS)
		{
			destMaterial.NormalMapFilename = path.C_Str();
		}

		// 放射マップ
		if (pMate->Get(AI_MATKEY_TEXTURE_EMISSIVE(0), path) == AI_SUCCESS)
		{
			destMaterial.EmissiveMapFilename = path.C_Str();
		}
		if (pMate->Get(AI_MATKEY_COLOR_EMISSIVE, color) == AI_SUCCESS)
		{
			destMaterial.EmissiveColor = { color.r, color.g, color.b, color.a };
		}

		// PBR: BaseColor (Diffuseの代わりに使用される場合がある)
		if (pMate->Get(AI_MATKEY_BASE_COLOR, color) == AI_SUCCESS)
		{
			destMaterial.BaseColor = { color.r, color.g, color.b, color.a };
		}

		// PBR: Metallic
		float metallic = 0;
		if (pMate->Get(AI_MATKEY_METALLIC_FACTOR, metallic) == AI_SUCCESS)
		{
			destMaterial.Metallic = metallic;
		}

		// PBR: Roughness -> Smoothness変換 (Smoothness = 1.0 - Roughness)
		float roughness = 0;
		if (pMate->Get(AI_MATKEY_ROUGHNESS_FACTOR, roughness) == AI_SUCCESS)
		{
			destMaterial.Smoothness = 1.0f - roughness;
		}

		/*
		// 滑らかさ金属テクスチャ名(メタファイルから)
		auto ary = metaData["Materials"];
		for (auto&& mate : ary)
		{
			if (mate["Name"].get<std::string>() == outMeshData.material.Name)
			{
				auto j = mate["SmoothnessMetallicMapFilename"];
				if (j != nullptr)
				{
					outMeshData.material.SmoothnessMetallicMapFilename = j.get<std::string>();
				}
				break;
			}
		}
		*/

		/*
		// シャイネス
		float shininess = 0;
		if (pMate->Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS)
		{
			// ShininessをSmoothnessとして扱う場合の変換 (適当な係数が必要かも)
			// destMaterial.Smoothness = shininess;
		}
		*/
	}
//	{
//		KdModelData::MaterialData transparent;
//		transparent.Name = "BreakTransparent";
//		transparent.BaseColor = Math::Color(1, 1, 1, 0.0f); // 完全透明
//		transparent.EmissiveColor = Math::Color(0, 0, 0, 0);
//		transparent.Metallic = 0.0f;
//		transparent.Smoothness = 0.0f;
//
//		outData->m_materials.push_back(transparent);
//}
	//--------------------------------
	// 全ノード作成
	//--------------------------------
	std::function<void(aiNode*, int)> RecNode = [&outData, &RecNode, &tempCreateMeshDatas](aiNode* node, int parentNodeIndex)
		{
			int nodeIndex = (int)outData->m_allNodes.size();

			KdModelData::NodeData nodeData;
			nodeData.NodeName = node->mName.C_Str();
			nodeData.NodeIndex = nodeIndex;
			nodeData.ParentIndex = parentNodeIndex;
			nodeData.LocalTransform = *(KdMatrix*)&node->mTransformation.Transpose();
			outData->m_allNodes.push_back(nodeData);

			if (parentNodeIndex >= 0)
			{
				outData->m_allNodes[parentNodeIndex].Children.push_back(nodeIndex);
			}

			// メッシュ作成
			if (node->mNumMeshes > 0)
			{
				// メッシュは後で作成するため。情報を記憶しておく
				tempCreateMeshDatas.push_back({ node, nodeIndex });

				// メッシュのIndexを記憶
				outData->m_meshIndices.push_back(nodeIndex);
			}

			// 子再帰
			for (uint32_t iChild = 0; iChild < node->mNumChildren; iChild++)
			{
				RecNode(node->mChildren[iChild], nodeIndex);
			}
		};

	RecNode(pScene->mRootNode, -1);

	//--------------------------------
	// ノード検索用マップ作成 (名前 -> インデックス)
	//--------------------------------
	// メッシュ作成ループ内で毎回検索すると遅いため、事前にマップを作成しておく
	std::unordered_map<std::string, int> nodeNameMap;
	for (const auto& node : outData->m_allNodes)
	{
		// 重複する名前がある場合、最初に見つかったものを優先する (元のfind_ifと同じ挙動にする)
		if (nodeNameMap.find(node.NodeName) == nodeNameMap.end())
		{
			nodeNameMap[node.NodeName] = node.NodeIndex;
		}
	}

	//--------------------------------
	// メッシュデータを作成
	//--------------------------------
	for (auto&& createNodeData : tempCreateMeshDatas)
	{
		// 元データ
		aiNode* srcNode = createNodeData.SrcNode;
		// 保存先データ
		KdModelData::NodeData* destNodeData = &outData->m_allNodes[createNodeData.DestNodeIndex];

		// メッシュ数
		if (srcNode->mNumMeshes > 0)
		{
			// メッシュ数だけ作成
			destNodeData->m_meshDatas.resize(srcNode->mNumMeshes);

			// 全メッシュ
			for (uint32_t mi = 0; mi < srcNode->mNumMeshes; mi++)
			{
				uint32_t srcMeshIdx = srcNode->mMeshes[mi];

				// 元メッシュデータ
				aiMesh* pMeshData = pScene->mMeshes[srcMeshIdx];
				// 格納先データの参照
				auto& outMeshData = destNodeData->m_meshDatas[mi];

				// 名前 (同じ名前のメッシュは、あとで結合とかしても良い)
				destNodeData->m_meshDatas[mi].Name = pMeshData->mName.C_Str();

				//---------------------------------------------------
				// 頂点データ
				//---------------------------------------------------
				outMeshData.Vertex.PosList.resize(pMeshData->mNumVertices);
				if (pMeshData->HasNormals()) outMeshData.Vertex.NormalList.resize(pMeshData->mNumVertices);
				if (pMeshData->HasTangentsAndBitangents()) outMeshData.Vertex.TangentList.resize(pMeshData->mNumVertices);
				if (pMeshData->HasVertexColors(0)) outMeshData.Vertex.ColorList.resize(pMeshData->mNumVertices);
				if (pMeshData->HasTextureCoords(0)) outMeshData.Vertex.UVList.resize(pMeshData->mNumVertices);

				for (uint32_t iV = 0; iV < pMeshData->mNumVertices; iV++)
				{
					// 座標
					outMeshData.Vertex.PosList[iV] = { pMeshData->mVertices[iV].x, pMeshData->mVertices[iV].y, pMeshData->mVertices[iV].z };

					// 法線
					if (pMeshData->HasNormals())
					{
						outMeshData.Vertex.NormalList[iV] = { pMeshData->mNormals[iV].x, pMeshData->mNormals[iV].y, pMeshData->mNormals[iV].z };
					}
					// 接線
					if (pMeshData->HasTangentsAndBitangents())
					{
						outMeshData.Vertex.TangentList[iV] = { pMeshData->mTangents[iV].x, pMeshData->mTangents[iV].y, pMeshData->mTangents[iV].z };
					}
					// 色
					if (pMeshData->HasVertexColors(0))
					{
						DirectX::SimpleMath::Color c(
							pMeshData->mColors[0][iV].r,
							pMeshData->mColors[0][iV].g,
							pMeshData->mColors[0][iV].b,
							pMeshData->mColors[0][iV].a
						);

						outMeshData.Vertex.ColorList[iV] = c.RGBA().v;
					}
					// UV
					if (pMeshData->HasTextureCoords(0))
					{
						outMeshData.Vertex.UVList[iV] = { pMeshData->mTextureCoords[0][iV].x, pMeshData->mTextureCoords[0][iV].y };
					}
				}

				// 面データ
				outMeshData.FaceDatas.resize(pMeshData->mNumFaces);
				for (uint32_t i = 0; i < pMeshData->mNumFaces; ++i)
				{
					const auto& face = pMeshData->mFaces[i];

					outMeshData.FaceDatas[i].Idx[0] = face.mIndices[0];
					outMeshData.FaceDatas[i].Idx[1] = face.mIndices[1];
					outMeshData.FaceDatas[i].Idx[2] = face.mIndices[2];
				}

				// ボーン
				if (pMeshData->HasBones())
				{
					// 頂点のウェイト関係の情報を作成
					if (outMeshData.Vertex.SkinWeightList.size() == 0)
					{
						outMeshData.Vertex.SkinWeightList.resize(pMeshData->mNumVertices);
						outMeshData.Vertex.SkinIndexList.resize(pMeshData->mNumVertices);
						for (auto&& p : outMeshData.Vertex.SkinIndexList)
						{
							p[0] = p[1] = p[2] = p[3] = -1;
						}
					}

					// 全ボーン
					outData->m_boneIndices.resize(pMeshData->mNumBones);

					for (uint32_t iBone = 0; iBone < pMeshData->mNumBones; iBone++)
					{
						aiBone* srcBone = pMeshData->mBones[iBone];

						// ボーン名から、ノードを検索
						std::string boneName = srcBone->mName.C_Str();

						// マップを使用して検索 (O(1))
						auto it = nodeNameMap.find(boneName);
						if (it != nodeNameMap.end())
						{
							int nodeIndex = it->second;
							outData->m_boneIndices[iBone] = nodeIndex;

							// ノード発見、情報を入れる
							KdModelData::NodeData& foundNode = outData->m_allNodes[nodeIndex];
							foundNode.BoneIndex = (int)iBone;
							foundNode.BoneOffsetMatrix = *(KdMatrix*)&srcBone->mOffsetMatrix.Transpose();

							// このボーンに影響している頂点にウェイト情報を作成
							for (uint32_t iW = 0; iW < srcBone->mNumWeights; iW++)
							{
								// 対象の頂点Index
								uint32_t vertexIdx = srcBone->mWeights[iW].mVertexId;

								auto& destBoneIdxArray = outMeshData.Vertex.SkinIndexList[vertexIdx];
								auto& destBoneWeightArray = outMeshData.Vertex.SkinWeightList[vertexIdx];

								// 指定頂点の空きウェイト場所を探し、そこに値をいれる
								for (size_t iDest = 0; iDest < destBoneIdxArray.size(); iDest++)
								{
									// 空いているか？
									if (destBoneIdxArray[iDest] == -1)
									{
										// この頂点が影響するボーン番号
										destBoneIdxArray[iDest] = iBone;
										// ウェイト値
										destBoneWeightArray[iDest] = srcBone->mWeights[iW].mWeight;
										break;
									}
								}
							}
						}

					}
				}

				// 頂点ウェイトを正規化
				for (uint32_t iV = 0; iV < outMeshData.Vertex.SkinIndexList.size(); iV++)
				{
					uint32_t numWeights = 0;
					float totalWeight = 0;
					// ウェイトLoop
					for (numWeights = 0; numWeights < outMeshData.Vertex.SkinIndexList[iV].size(); numWeights++)
					{
						// ウェイト合計を求める
						if (outMeshData.Vertex.SkinIndexList[iV][numWeights] != -1)
						{
							totalWeight += outMeshData.Vertex.SkinWeightList[iV][numWeights];
						}
					}

					// 最後のウェイトを調整
					for (uint32_t idx = 0; idx < numWeights; idx++)
					{
						outMeshData.Vertex.SkinWeightList[iV][idx] /= totalWeight;
					}
					/*
					if (numWeights >= 1)
					{
						outMeshData.Vertex.SkinWeightList[iV][numWeights - 1] = 1.0f - totalWeight;
					}
					*/
				}

				// マテリアルIndex
				outMeshData.MaterialIndex = pMeshData->mMaterialIndex;

				/*
				//---------------------------------------------------
				// マテリアルデータ
				//---------------------------------------------------
				auto pMate = pScene->mMaterials[pMeshData->mMaterialIndex];


				std::vector<std::string> keys;
				for (uint32_t i = 0; i < pMate->mNumProperties; i++)
				{
					auto prop = pMate->mProperties[i];
					keys.push_back(prop->mKey.C_Str());
				}

				// 名前
				aiString name;
				if (pMate->Get(AI_MATKEY_NAME, name) == AI_SUCCESS)
				{
					outMeshData.material.Name = name.C_Str();
				}

				// 基本テクスチャ名
				aiString path;
				if (pMate->Get(AI_MATKEY_TEXTURE_DIFFUSE(0), path) == AI_SUCCESS)
				{
					outMeshData.material.BaseMapFilename = path.C_Str();
				}

				// 基本色
				aiColor4D color;
				if (pMate->Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS)
				{
					outMeshData.material.BaseColor = { color.r, color.g, color.b, color.a };
				}
				float alpha = 1;
				if (pMate->Get(AI_MATKEY_OPACITY, alpha) == AI_SUCCESS)
				{
					outMeshData.material.BaseColor.w = alpha;
				}

				// 法線マップ
				if (pMate->Get(AI_MATKEY_TEXTURE_NORMALS(0), path) == AI_SUCCESS)
				{
					outMeshData.material.NormalMapFilename = path.C_Str();
				}

				// 放射マップ
				if (pMate->Get(AI_MATKEY_TEXTURE_EMISSIVE(0), path) == AI_SUCCESS)
				{
					outMeshData.material.EmissiveMapFilename = path.C_Str();
				}
				if (pMate->Get(AI_MATKEY_COLOR_EMISSIVE, color) == AI_SUCCESS)
				{
					outMeshData.material.EmissiveColor = { color.r, color.g, color.b, color.a };
				}

				// シャイネス
				float shininess = 0;
				if (pMate->Get(AI_MATKEY_SHININESS, shininess) == AI_SUCCESS)
				{
					outMeshData.material.Smoothness = shininess;
				}
				// メタリック
				float metallic = 0;
				if (pMate->Get(AI_MATKEY_REFLECTIVITY, metallic) == AI_SUCCESS)
				{
					outMeshData.material.Metallic = metallic;
				}
				*/
			}

		}
	}

	// Animation
	if( pScene->HasAnimations() )
	{
		UINT animNum = pScene->mNumAnimations; // アニメーションの数

		for(UINT cnt = 0; cnt < animNum; cnt++)
		{
			KdAnimationData destAnim;
			destAnim.Parse(pScene->mAnimations[cnt], outData->m_allNodes);
			outData->m_animations.push_back(destAnim);
		}
	}

	return true;
}
