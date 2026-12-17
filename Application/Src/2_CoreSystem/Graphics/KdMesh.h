#pragma once

#include "Math/KdMath.h"
#include "KdMeshLoader.h"
#include "KdAnimationData.h"

#include "Shader/KdShader.h"
#include "Shader/KdShaderManager.h"

class KdBuffer;
class KdMaterial;

//==========================================================
// 
// ボーン事前スキニング用 頂点バッファ集
// ・事前GPUスキニングで使用する
// 
//==========================================================
struct KdMeshGPUSkinningData
{
	std::shared_ptr<KdBuffer>		m_vs_SkinnedPos;		// スキニング済み 座標バッファ
	std::shared_ptr<KdBuffer>		m_vs_SkinnedTangent;	// スキニング済み 接線バッファ
	std::shared_ptr<KdBuffer>		m_vs_SkinnedNormal;		// スキニング済み 法線バッファ
};

//==========================================================
// 
// サブセット情報
// ・１メッシュ中、複数のマテリアルに分かれている場合、その情報を記憶したもの。
// 
//==========================================================
struct KdMeshSubset
{
	uint32_t MaterialNo = 0; // マテリアルNo
	uint32_t FaceStart = 0;  // 面Index（このマテリアルで使用されている最初の面のIndex）
	uint32_t FaceCount = 0;  // 面数（FaceStartから何枚の面が使用されているか）
};

//==========================================================
// 
// メッシュグループ情報
// ・メッシュデータとそのサブセット、各種バッファをグループとしてまとめた構造体
// 
//==========================================================
struct MeshGroup
{
	KdModelData::MeshData		meshData;
	KdMeshSubset				subset;
	std::shared_ptr<KdBuffer>	vb_pos;
	std::shared_ptr<KdBuffer>	vb_normal;
	std::shared_ptr<KdBuffer>	vb_uv;
	std::shared_ptr<KdBuffer>	ib;
};

//==========================================================
//
// メッシュクラス
//
// 頂点バッファ、インデックスバッファ、サブセット情報（マテリアル参照）などを保持するクラスです。
// 描画の最小単位となります。
//
//==========================================================
class KdMesh
{
public:

	//=================================================
	// 構造体定義
	//=================================================

	// グループ化されたメッシュ情報を扱うための構造体
	struct GroupMesh
	{
		std::shared_ptr<KdMesh> mesh;
		bool destroyed = false;
	};

	//=================================================
	// コンストラクタ・デストラクタ
	//=================================================
	KdMesh() {}
	~KdMesh() { Release(); }

	//=================================================
	// 取得・設定
	//=================================================

	// バッファが作成済みか判定する
	bool IsCreated() const { return m_vb_Pos != nullptr; }

	// 軸平行境界ボックス（AABB）の取得
	const DirectX::BoundingBox& GetBoundingBox() const { return m_aabb; }
	// 境界球の取得
	const DirectX::BoundingSphere& GetBoundingSphere() const { return m_bs; }

	// スキンメッシュとしてデータを持つか判定する
	bool IsSkinMesh() const { return m_vb_SkinIndex != nullptr; }

	// サブセット情報のリストを取得
	const std::vector<KdMeshSubset>& GetSubsets() const { return m_subsets; }
	
	// 元のメッシュデータのリストを取得
	const std::vector<KdModelData::MeshData>& GetSourceMeshDatas() const { return m_srcMeshDatas; }
	// 元のメッシュデータを設定し、インデックスバッファを作り直す
	void SetSourceMeshDatas(const std::vector<KdModelData::MeshData>& meshDatas)
	{
		m_srcMeshDatas = meshDatas;
		RebuildIndexBufferFromSource();
	}

	// 現在のインデックス数を返す（デバッグ用途など）
	uint32_t GetIndexCount() const { return m_indexCount; }

	//=================================================
	// メッシュグループ管理関数
	//=================================================

	// ノード数・グループ数を初期化時に確保しておく
	void InitNodeGroups(uint32_t nodeCount, uint32_t maxGroupsPerNode)
	{
		m_nodeGroupMeshes.clear();
		m_nodeGroupMeshes.resize(nodeCount);
		for (auto& groups : m_nodeGroupMeshes)
		{
			groups.resize(maxGroupsPerNode);
		}
	}

	// 指定ノード・グループのメッシュデータを更新（ボクセル再構築後などに呼ぶ）
	void SetGroupMesh(int nodeIdx, int groupIdx, const KdModelData::MeshData& srcMeshData)
	{
		if (nodeIdx < 0 || nodeIdx >= (int)m_nodeGroupMeshes.size()) return;
		auto& groups = m_nodeGroupMeshes[nodeIdx];
		if (groupIdx < 0 || groupIdx >= (int)groups.size()) return;

		auto& gm = groups[groupIdx];
		if (!gm.mesh) gm.mesh = std::make_shared<KdMesh>();

		// MeshDataを1つだけ持つvectorを作成してCreateに渡す
		std::vector<KdModelData::MeshData> meshDatas{ srcMeshData };
		gm.mesh->CreateFromMeshDatas(meshDatas);   // MeshData から KdMesh を生成

		gm.destroyed = false;
	}

	// グループを破壊扱い（非表示状態）にする
	void DestroyGroup(int nodeIdx, int groupIdx)
	{
		if (nodeIdx < 0 || nodeIdx >= (int)m_nodeGroupMeshes.size()) return;
		auto& groups = m_nodeGroupMeshes[nodeIdx];
		if (groupIdx < 0 || groupIdx >= (int)groups.size()) return;

		groups[groupIdx].destroyed = true;
	}

	// レンダラーから参照するための getter
	//const std::vector<GroupMesh>* GetGroupMeshes(int nodeIdx) const
	//{
	//	if (nodeIdx < 0 || nodeIdx >= (int)m_nodeGroupMeshes.size()) return nullptr;
	//	return &m_nodeGroupMeshes[nodeIdx];
	//}

	//// 指定グループが破壊されているか判定する
	//bool IsGroupDestroyed(int nodeIdx, int groupIdx) const
	//{
	//	if (nodeIdx < 0 || nodeIdx >= (int)m_nodeGroupMeshes.size()) return true;
	//	const auto& groups = m_nodeGroupMeshes[nodeIdx];
	//	if (groupIdx < 0 || groupIdx >= (int)groups.size()) return true;
	//	return groups[groupIdx].destroyed;
	//}
	

	// 既存の「ノード名で壊れているか」の判定（仕様として残しておく）
	//bool IsNodeBroken(const std::string& nodeName) const;

	//=================================================
	// 作成・解放
	//=================================================

	// 複数のメッシュデータから本メッシュを作成する
	bool Create(const std::string& parentDirPath, const std::vector<KdModelData::MeshData>& meshDatas);
	// keepSourceMeshDatas=false: 元のメッシュデータのコピーを保持しない（描画専用メッシュを頻繁に作り直す用途向け。コピー分のコストが無くなる）
	bool CreateFromMeshDatas(const std::vector<KdModelData::MeshData>& meshDatas, bool keepSourceMeshDatas = true);
	// メッシュデータから個別のグループを作成しリストに追加する
	void CreateGroupFromMeshData(const KdModelData::MeshData& md)
	{
		MeshGroup g;
		g.meshData = md;

		// 頂点バッファの作成と初期化
		{
			D3D11_SUBRESOURCE_DATA init = {};
			init.pSysMem = &md.Vertex.PosList[0];
			g.vb_pos = std::make_shared<KdBuffer>();
			g.vb_pos->Create(D3D11_BIND_VERTEX_BUFFER,
				static_cast<uint32_t>(sizeof(KdVector3) * md.Vertex.PosList.size()),
				D3D11_USAGE_DEFAULT, 0, &init);

		}

		// インデックスバッファの作成と初期化
		{
			D3D11_SUBRESOURCE_DATA init = {};
			init.pSysMem = &md.FaceDatas[0];
			g.ib = std::make_shared<KdBuffer>();
			g.ib->Create(D3D11_BIND_INDEX_BUFFER,
				sizeof(KdModelData::FaceData) * md.FaceDatas.size(),
				D3D11_USAGE_DEFAULT, 0, &init);
		}

		// サブセット情報の設定
		g.subset.MaterialNo = md.MaterialIndex;
		g.subset.FaceStart = 0;
		g.subset.FaceCount = (uint32_t)md.FaceDatas.size();

		m_groups.push_back(g);
	}

	// GPUスキニング用のデータを作成し、返す
	std::shared_ptr<KdMeshGPUSkinningData> CreateGPUSkinningData();

	// ソースデータを解放する
	// ※メモリ節約のために、GPUへの転送が終わったら呼ぶと良い
	void ReleaseSrcData()
	{
		m_srcMeshDatas.clear();
		m_srcMeshDatas.shrink_to_fit();
	}

	// 全データの解放
	void Release()
	{
		m_vb_Pos = nullptr;
		m_vb_UV = nullptr;
		m_vb_Tangent = nullptr;
		m_vb_Normal = nullptr;
		m_vb_Color = nullptr;
		m_vb_SkinIndex = nullptr;
		m_vb_SkinWeight = nullptr;

		m_ib = nullptr;

		m_subsets.clear();

		m_stride.clear();
		m_offset.clear();

		m_srcMeshDatas.clear();

		m_vertexCount = 0;
	}

	//=================================================
	// 描画関係
	//=================================================

	// メッシュデータをデバイスへセットする
	void SetToDevice(const KdMeshGPUSkinningData* skinnedData) const;
	//void SetToDevice2(ID3D11DeviceContext* dc);

	// 頂点をスキニングし、別の頂点バッファに書き込む(Stream Output機能を使用)
	void GPUSkinning(KdMeshGPUSkinningData& skinningData) const;

	// 指定したサブセットを描画
	void DrawSubset(uint32_t subsetNo) const;

	// m_srcMeshDatas から IndexBuffer / Subset を作り直す
	bool RebuildIndexBufferFromSource();

public:
	// グループ単位のメッシュリスト
	std::vector<MeshGroup> m_groups; 

protected:
	// メッシュを描画する際のサブセット単位のリスト
	std::vector<KdMeshSubset> m_subsets;

private:

	//--------------------------
	// 頂点バッファ
	// ・要素ごとに頂点バッファを用意する
	//--------------------------
	std::shared_ptr<KdBuffer>		m_vb_Pos;		// 座標バッファ
	std::shared_ptr<KdBuffer>		m_vb_UV;		// UV座標バッファ
	std::shared_ptr<KdBuffer>		m_vb_Tangent;	// 接線バッファ
	std::shared_ptr<KdBuffer>		m_vb_Normal;	// 法線バッファ
	std::shared_ptr<KdBuffer>		m_vb_Color;		// 色バッファ
	
	// ・スキンメッシュ用の時のみ作成する
	std::shared_ptr<KdBuffer>		m_vb_SkinIndex;	// スキニングIndexバッファ
	std::shared_ptr<KdBuffer>		m_vb_SkinWeight;// スキニングウェイトバッファ

	// 各バッファごとの１項目のサイズ(例：PosならVector3なので12バイト)
	std::vector<UINT>				m_stride;
	std::vector<UINT>				m_offset;

	// インデックスバッファ
	std::shared_ptr<KdBuffer>		m_ib;

	// 境界データ
	DirectX::BoundingBox			m_aabb;	// 軸平行境界ボックス
	DirectX::BoundingSphere			m_bs;	// 境界球

	// 頂点数
	uint32_t						m_vertexCount = 0;

	// 元データ
	std::vector<KdModelData::MeshData>	m_srcMeshDatas;
	uint32_t							m_indexCount = 0;

	// [nodeIdx][groupIdx] ごとの分割メッシュ
	std::vector<std::vector<GroupMesh>> m_nodeGroupMeshes;

private:
	// コピー禁止用
	KdMesh(const KdMesh& src) = delete;
	void operator=(const KdMesh& src) = delete;
};

//==========================================================
// 
// モデルクラス
// 
// 複数のメッシュ、ノード階層構造、アニメーション、マテリアルなどをまとめて管理するクラスです。
// FBXやglTFなどの3Dモデルファイルからロードして使用します。
// 
//==========================================================
class KdModel : public KdObject
{
public:

	struct Node;

	//=================================================
	// コンストラクタ・デストラクタ
	//=================================================
	KdModel() {}
	~KdModel() { Release(); }

	//=================================================
	// 取得・設定・構築
	//=================================================

	// アセットパス取得
	const std::string& GetAssetPath() const { return m_assetPath; }

	// スキンメッシュを持っているか判定
	bool HasSkinMesh() const { return m_hasSkinMesh; }

	// 全ノードリスト取得
	const std::vector<Node>& GetAllNodes() const { return m_allNodes; }
	Node& GetNodeRef(int index) { return m_allNodes[index]; }

	// モデルデータからモデルクラスを構築する
	bool CreateFromModelData(const KdModelData& data);

	// 指定名のノードを取得する
	const Node* GetNode(const std::string& name)
	{
		auto it = std::find_if(m_allNodes.begin(), m_allNodes.end(), [&name](Node& node)
			{
				return node.NodeName == name;
			});
		if (it != m_allNodes.end())
			return &(*it);

		return nullptr;
	}
	int GetNodeIndex(const std::string& name) const
	{
		for (int i = 0; i < m_allNodes.size(); i++)
		{
			if (m_allNodes[i].NodeName == name)
			{
				return i;
			}
		}
		return -1;
	}
	std::vector<int> FindNodeIndicesStartsWith(const std::string& prefix) const
	{
		std::vector<int> result;

		for (int i = 0; i < m_allNodes.size(); i++)
		{
			const auto& node = m_allNodes[i];
			if (node.NodeName.rfind(prefix, 0) == 0) // 先頭一致
			{
				result.push_back(i);
			}
		}
		return result;
	}

	// ノードを追加し、必要に応じてメッシュやボーンのインデックスを登録する
	void AddNode(const Node& node)
	{
		m_allNodes.push_back(node);
		if (node.Mesh)
		{
			m_meshIndices.push_back((uint32_t)(m_allNodes.size() - 1));
		}
		if (node.BoneIndex >= 0)
		{
			m_boneIndices.push_back((uint32_t)(m_allNodes.size() - 1));
		}
	}

	// 全ノード情報から、Transform配列を作成する(Transform内の親子構造も構築する)
	const void CreateNodeTransforms(std::vector<KdTransform>& outTransforms) const
	{
		outTransforms.clear();
		outTransforms.resize(m_allNodes.size());

		// 全ノードに対して処理
		for (uint32_t i = 0; i < m_allNodes.size(); i++)
		{
			// Transformコピー
			outTransforms[i].SetLocalMatrix(m_allNodes[i].Transform.GetLocalMatrix());

			// 親Transformがあるかチェック
			int parentIdx = m_allNodes[i].ParentIndex;
			if (parentIdx >= 0)
			{
				// 親の設定
				outTransforms[i].m_parent = &outTransforms[parentIdx];

				// 親に対して、自分を子として設定
				outTransforms[parentIdx].m_children.push_back(&outTransforms[i]);
			}
		}
	}
	
	// 全ノードリスト内の、ボーンのIndex集を取得
	const std::vector<uint32_t>& GetBoneIndices() const { return m_boneIndices; }
	// 全ノードリスト内の、メッシュのIndex集を取得
	const std::vector<uint32_t>& GetMeshIndices() const { return m_meshIndices; }

	// マテリアルリストの設定・取得
	void SetMaterials(const std::vector<std::shared_ptr<KdMaterial>>& materials) { m_materials = materials; }
	const std::vector<std::shared_ptr<KdMaterial>>& GetMaterials() const { return m_materials; }
	void AddMaterial(const std::shared_ptr<KdMaterial> material) { m_materials.push_back(material); }
	// アニメーションデータの取得
	const std::vector<KdAnimationData>& GetAnimations() const { return m_animations; }

	// 3Dモデルをロードする
	bool Load(const std::string& filepath);

	//-----------------------
	// ノードデータ構造
	//-----------------------
	struct Node
	{
		std::string				NodeName;		// ノード名
		int						NodeIndex = -1; // 自ノードIndex
		int						BoneIndex = -1; // ボーンノードである時のIndex。-1だとボーンではない
		std::vector<int>		Children;		// 子ノードIndexリスト
		int						ParentIndex = -1;// 親ノードIndex
		KdTransform				Transform;		// ローカル行列(親ノードからの相対行列)
		KdMatrix				BoneOffsetMatrix;// ボーンオフセット行列
		std::shared_ptr<KdMesh> Mesh;			// メッシュデータ（このノードにメッシュがある場合）
	};

private:

	// 管理データの解放
	void Release()
	{
		m_allNodes.clear();
		m_materials.clear();
		m_hasSkinMesh = false;
	}

	std::string m_assetPath;	// アセットパス
	bool m_hasSkinMesh = false;	// スキンメッシュの有無

	std::vector<Node> m_allNodes; // 全ノードリスト

	// ノードごとの特定用途インデックスリスト
	std::vector<uint32_t> m_boneIndices; // 全ノードリスト内の、ボーンのIndex集
	std::vector<uint32_t> m_meshIndices; // 全ノードリスト内の、メッシュのIndex集

	// リソースリスト
	std::vector<std::shared_ptr<KdMaterial>>	m_materials; // マテリアルリスト
	std::vector<KdAnimationData>				m_animations; // アニメーション情報

private:
	// コピー禁止用
	KdModel(const KdModel& src) = delete;
	void operator=(const KdModel& src) = delete;
};
