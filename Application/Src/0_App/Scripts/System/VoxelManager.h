#pragma once

#include "Component/KdScriptComponent.h"
#include <vector>
#include <memory>
#include <unordered_set>

/// <summary>
/// ボクセルオブジェクトプール・マテリアルプール管理コンポーネント
/// 吸引エフェクトや破壊破片用にボクセルオブジェクトを事前プールし、色付きマテリアルを割り振って貸出・返却を制御する
/// </summary>
class VoxelManager : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	VoxelManager() = default;
	~VoxelManager() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// プール貸出・返却API
	//=========================================================
	/// <summary>指定カラーインデックスのボクセルオブジェクトをプールから取得</summary>
	std::shared_ptr<KdGameObject> AcquireVoxel(int colorIndex);

	/// <summary>
	/// 元ボクセルの色を維持した破片を取得する。
	/// 破片ごとにマテリアルを複製するため、ほかの破片の色を上書きしない。
	/// </summary>
	std::shared_ptr<KdGameObject> AcquireVoxel(const KdVector4& baseColor);

	/// <summary>使用済みボクセルオブジェクトをプールへ返却</summary>
	void ReleaseVoxel(const std::shared_ptr<KdGameObject>& voxelObject);

	/// <summary>生成済みカラーバリエーション数を取得</summary>
	int GetColorCount() const { return kColorCount; }

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	//=========================================================
	// 内部処理
	//=========================================================
	/// <summary>プールから破棄済みでない個体を1個取り出す（破棄済みは捨てる。空なら nullptr）</summary>
	std::shared_ptr<KdGameObject> PopValidPooledVoxel();

	/// <summary>プール先頭のボクセルを元に、色違いマテリアルのプールを生成</summary>
	void BuildMaterialPool();

	/// <summary>カラーインデックスに対応するマテリアルを取得（範囲外は端へクランプ）</summary>
	const std::shared_ptr<KdMaterial>& GetColorMaterial(int index) const;

	/// <summary>暗いシーンでも黒つぶれしない破片用マテリアルを設定する</summary>
	void ApplyFragmentBaseColor(const std::shared_ptr<KdGameObject>& voxelObject, const KdVector4& baseColor) ;
	void ApplyFragmentEmissive(const std::shared_ptr<KdGameObject>& voxelObject, const KdVector4& emissive) ;

private:
	//=========================================================
	// 定数・内部構造体
	//=========================================================
	static constexpr int kColorCount       = 50;   // マテリアルカラーバリエーション数
	static constexpr int kDefaultPoolSize  = 1000; // 初期プール生成数の初期値

	/// <summary>プール内のボクセル1個分</summary>
	struct PoolVoxel
	{
		std::shared_ptr<KdGameObject> object;
	};

	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefPrefab                              m_voxelPrefab;                  // ボクセルPrefab参照
	int                                      m_poolSize = kDefaultPoolSize;  // 初期プール生成数
	std::vector<PoolVoxel>                   m_pool;                         // オブジェクトプール
	std::unordered_set<KdGameObject*>        m_pooledSet;                    // プール内に居るオブジェクト（二重返却防止）
	std::vector<std::shared_ptr<KdMaterial>> m_colorMaterialPool;            // カラー別マテリアルプール
};
