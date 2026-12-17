#pragma once

#include "KdComponent.h"
#include "KdTransformComponent.h"
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <mutex>

class KdBreakableComponent;

//==========================================================
//
// 旧仕様のメッシュレンダラ（デッドコードとして保持）
//
//==========================================================
#if 0
class KdMeshRenderer : public KdRendererComponent
{
public:

	//=================================================
	// 取得・設定
	//=================================================

	// KdModelを設定する
	// model        : KdModel
	// meshNodeName : メッシュノード名
	void SetModel(std::shared_ptr<KdModel> model, const std::string& meshNodeName)
	{
		Release();
		if (model == nullptr) return;

		// モデルデータ
		m_sourceModel = model;

		// モデル内のメッシュノード名
		m_nodeName = meshNodeName;

		// ノード名からメッシュノードを検索
		if (model != nullptr)
		{
			const KdModel::Node* node = model->GetNode(m_nodeName);
			if (node != nullptr && node->Mesh)
			{
				// メッシュを設定
				SetMesh(node->Mesh, &model->GetMaterials());

				// スキンメッシュ対応処理（未実装）
				if (node->Mesh->IsSkinMesh())
				{

				}
			}
		}

	}

	// KdMeshとマテリアルを設定する
	void SetMesh(std::shared_ptr<KdMesh> mesh, const std::vector<std::shared_ptr<KdMaterial>>* srcMaterials)
	{
		// メッシュ
		m_mesh = mesh;

		// サブセット数ぶん、マテリアル配列を用意
		m_materials.resize(m_mesh->GetSubsets().size());
		if (srcMaterials != nullptr)
		{
			// サブセットに対応したマテリアルを取得する
			for (uint32_t iSubset = 0; iSubset < m_mesh->GetSubsets().size(); iSubset++)
			{
				// サブセット情報
				const KdMeshSubset& subset = m_mesh->GetSubsets()[iSubset];

				// マテリアルIndexが範囲外なら、スキップ
				if (subset.MaterialNo >= srcMaterials->size()) continue;

				// マテリアル登録
				m_materials[iSubset] = (*srcMaterials)[subset.MaterialNo];
			}
		}
	}

	//=================================================
	// 描画関係
	//=================================================

	// 描画前処理
	virtual void PreDraw() override {}

	// 描画処理
	virtual void Draw(bool opaque, KdShader::PassTags passTag) override {}

	//=================================================
	// Serialize / Deserialize
	//=================================================

	// JSONデータから、クラスの内容を設定
	virtual void Deserialize(const nlohmann::json& jsonObj) override
	{
		// 継承元の関数も実行
		KdComponent::Deserialize(jsonObj);

		// アセットパスからモデルをロード
		std::string assetPath;
		GetFromJson(jsonObj, "m_assetPath", assetPath);

		auto model = KdResourceManager::GetInstance().LoadAsset<KdModel>(assetPath);

		std::string nodeName;
		GetFromJson(jsonObj, "m_nodeName", nodeName);

		SetModel(model, nodeName);
	}

	// このクラスの内容をJSONデータ化する
	virtual void Serialize(nlohmann::json& outJson) const override
	{
		// 継承元の関数も実行
		KdComponent::Serialize(outJson);

		// アセットパス
		if (m_sourceModel != nullptr)
		{
			outJson["m_assetPath"] = m_sourceModel->GetAssetPath();
		}
		else
		{
			outJson["m_assetPath"] = "";
		}

		// ノード名
		outJson["m_nodeName"] = m_nodeName;

		// マテリアル情報
	}

	// ImGui更新処理
	virtual void Editor_ImGui() override {}

	// データの解放処理
	void Release()
	{
		m_sourceModel = nullptr;
		m_mesh = nullptr;
		m_nodeName = "";
		m_materials.clear();

		m_bones.clear();

		// m_cbBoneMatrices = nullptr;
	}

private:
	std::shared_ptr<KdModel> m_sourceModel;			// 元モデルデータ(アセットからロード時)
	std::string m_nodeName;							// メッシュのあるノード名
	std::shared_ptr<KdMesh> m_mesh;					// メッシュ
	std::vector<std::shared_ptr<KdMaterial>> m_materials;	// このメッシュ用のマテリアルリスト
	std::vector<std::shared_ptr<KdTransformComponent>> m_bones; // (SkinMesh)ボーンTransform配列
};
#endif




//==========================================================
//
// モデルレンダラコンポーネントクラス
//
//==========================================================
class KdModelRendererComponent : public KdRendererComponent
{
public:
	//=================================================
	// 取得・設定・初期化処理
	//=================================================

	// データのロード処理
	void Load();

	// モデルを設定する
	// cloneBreakableMaterials=false: 破壊用マテリアルの複製を省く（破片のように壊れない用途向け。Clone が重いため）
	void SetMode(const std::shared_ptr<KdModel>& model, bool cloneBreakableMaterials = true);

	// 設定されているモデルを取得する
	const std::shared_ptr<KdModel>& GetModel() const { return m_sourceModel; }
	const std::shared_ptr<KdModel>& GetSourceModel() const { return m_sourceModel; }
	void SetSharedMaterial(
		int slot,
		const std::shared_ptr<KdMaterial>& mat);
	// 全ノードのTransform配列を取得する
	const std::vector<KdTransform>& GetAllNodeTransforms() const { return m_allNodeTransforms; }
	void SetNodePosition(
		int nodeIndex,
		const Math::Vector3& pos)
	{
		if (nodeIndex < 0) return;
		if (nodeIndex >= static_cast<int>(m_allNodeTransforms.size())) return;

		m_allNodeTransforms[nodeIndex].GetPosition() = pos;
	}
	void SetNodeRotation(
		int nodeIndex,
		const Math::Quaternion& rot)
	{
		if (nodeIndex < 0) return;
		if (nodeIndex >= static_cast<int>(m_allNodeTransforms.size())) return;

		m_allNodeTransforms[nodeIndex].SetRotation(rot);
	}
	void SetNodeScale(
		int nodeIndex,
		const Math::Vector3& scale)
	{
		if (nodeIndex < 0) return;
		if (nodeIndex >= static_cast<int>(m_allNodeTransforms.size())) return;

		m_allNodeTransforms[nodeIndex].SetLocalScale(scale);
	}
	// アニメーション適用済みのTransformを設定する
	void SetAnimatedTransform(const std::shared_ptr<std::vector<KdTransform>>& animatedTransform) { m_animatedTransform = animatedTransform; }

	//----------------------------------------------------------
	// 指定インデックスのノードの可視状態を取得・設定する
	//
	// ★ 重要: breakable の有無に関わらず、可視状態は m_nodeVisibility に従う。
	//   グループ単位の破壊表示(非表示)判定は Draw() / DrawBreakableNode 側の
	//   HasDestroyedGroup / IsGroupVisible で別途行われるため、
	//   ここで breakable の有無だけを見て判定してはいけない
	//   （以前 "if (breakable) return false;" という誤った実装が入り、
	//    破壊可能オブジェクトが常に非表示になるバグがあった）。
	//----------------------------------------------------------
	bool GetNodeVisibility(int index, const std::shared_ptr<KdBreakableComponent>& breakable) const;
	bool GetNodeVisibility(int index) const;

	void SetNodeVisibility(int index, bool visible)
	{
		if (index >= 0 && index < (int)m_nodeVisibility.size())
		{
			m_nodeVisibility[index] = visible;
		}
	}
	void SetMaterials(const std::vector<std::shared_ptr<KdMaterial>>& mats) { m_materials = mats; }
	const std::vector<std::shared_ptr<KdMaterial>>& GetMaterials() const { return m_materials; }

	KdMatrix GetNodeWorldMatrix(int nodeIndex) const
	{
		return m_cachedWorldMatrices[nodeIndex];
	}

	// ★ 変更点: shared_ptr を値渡しではなく const& で受け取る（ノードごとに呼ばれるため）
	void DrawBreakableNode(
		int nodeIdx,
		const std::unordered_map<int, KdModelData::MeshData>& groupMap,
		bool opaque,
		KdShader::PassTags passTag,
		const std::shared_ptr<KdBreakableComponent>& breakable);

	void DrawOriginalNode(
		int nodeIdx,
		const KdModel::Node& node,
		bool opaque,
		KdShader::PassTags passTag);

	//=================================================
	// 描画メッシュ（ソースメッシュ AND 非破壊グループ）
	//=================================================

	// ソースメッシュの面 ∩ 非破壊グループの面 を合成した KdMesh をキャッシュする
	// ★ 変更点: 呼び出し元でキャッシュ済みの breakable を渡せるオーバーロードを追加。
	//   GetComponent<KdBreakableComponent>() の重複呼び出しを避けるため。
	void RebuildDrawMesh(int nodeIdx, const std::shared_ptr<KdBreakableComponent>& breakable);
	void RebuildDrawMesh(int nodeIdx); // 後方互換用（内部で1回だけGetComponentする）
	// KdModelRendererComponent.h に一時追加
	const std::vector<std::shared_ptr<KdMaterial>>& GetBreakableMaterials() const { return m_breakableMaterials; }
	// 指定ノードの描画メッシュキャッシュを無効化する（破壊発生時に呼ぶ）
	void MarkDrawMeshDirty(int nodeIdx);

	// キャッシュ済み描画メッシュを取得する（なければ nullptr）
	// ★ 変更点: dirty再構築時に必要な breakable を渡せるオーバーロードを追加
	std::shared_ptr<KdMesh> GetDrawMesh(int nodeIdx, const std::shared_ptr<KdBreakableComponent>& breakable) const;
	std::shared_ptr<KdMesh> GetDrawMesh(int nodeIdx) const; // 後方互換用

	// 破片用マテリアルをセット (外部から呼べるようにする)
	void SetBreakableMaterials(const std::vector<std::shared_ptr<KdMaterial>>& mats);

	//=================================================
	// コンポーネント基本処理
	//=================================================

	virtual void Awake() override
	{
		// ★ 補足: モデル生成のたびに毎回出力される固定ログのため、
		//   デバッグビルド限定にしておく（Releaseでの無駄な出力を避ける）
#ifdef _DEBUG
		//OutputDebugStringA("[KdModelRendererComponent]Awake\n");
#endif
	}

	// 描画前処理
	virtual void PreDraw() override;

	// 描画処理
	virtual void Draw(bool opaque, KdShader::PassTags passTag) override;


	//=================================================
	// Serialize / Deserialize
	//=================================================

	virtual void Deserialize(const nlohmann::json& jsonObj) override;
	virtual void Serialize(nlohmann::json& outJson) const override;
	virtual void Editor_ImGui() override;

	// データの解放処理
	void Release()
	{
		m_sourceModel = nullptr;
		m_allNodeTransforms.clear();
		m_materials.clear();
		m_cbBoneMatrices = nullptr;
		m_pAppliedTransforms = nullptr;

		m_gpuSkinningData.clear();
	}
	void InstantiateAllMaterials();
private:
	std::string m_modelGuid; // モデルのGuid
	std::shared_ptr<KdModel> m_sourceModel; // モデル本体
	std::vector<KdTransform> m_allNodeTransforms; // 全ノードのTransform
	std::vector<KdTransform>* m_pAppliedTransforms = nullptr; // 現在適用されているTransformのポインタ
	std::unordered_map<int, std::shared_ptr<KdMesh>>m_groupMeshes;

	std::vector<std::shared_ptr<KdMaterial>> m_materials; // 描画用マテリアルリスト
	// 破片描画専用のマテリアル配列
	std::vector<std::shared_ptr<KdMaterial>> m_breakableMaterials;
	std::unordered_map<int, std::shared_ptr<KdMesh>> m_breakableDrawMeshCache;
	std::vector<std::shared_ptr<KdMeshGPUSkinningData>> m_gpuSkinningData; // GPUスキニング用データ
	std::shared_ptr<KdConstantBufferType<KdSkinningShader::CBufferData>> m_cbBoneMatrices; // ボーンマトリックス用バッファ

	// アニメーションしたTransform(毎フレームクリアされる)
	std::weak_ptr<std::vector<KdTransform>> m_animatedTransform;

	// ノードごとの可視設定
	std::vector<bool> m_nodeVisibility;

	// カリング用のワールド行列キャッシュ
	std::vector<KdMatrix> m_cachedWorldMatrices;

	mutable std::atomic<bool> m_anyDrawMeshDirty{ false };

	// カリング関連のパラメータ
	float m_drawRange = 0.0f;
	bool m_enableOcclusionCulling = true;
	float m_occlusionStartRange = 80.0f;

	//=================================================
	// 描画メッシュキャッシュ
	// キー   : nodeIdx
	// 値     : ソースメッシュ AND 非破壊グループを合成した描画用 KdMesh
	// dirty  : true のノードは次の Draw() で再構築される
	//=================================================
	mutable std::unordered_map<int, std::shared_ptr<KdMesh>> m_drawMeshCache;
	mutable std::unordered_set<int>                          m_drawMeshDirty;

	// GetDrawMesh() の戻り値用ダミー（nullptr 返却のため）
	static const std::shared_ptr<KdMesh> s_nullMesh;
	mutable std::mutex m_drawMeshMutex;
	
};