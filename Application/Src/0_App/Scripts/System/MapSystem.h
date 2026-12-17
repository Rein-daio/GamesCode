#pragma once

#include "Component/KdScriptComponent.h"
#include <unordered_map>

/// <summary>
/// マップシステム制御スクリプト
/// マップモデルのバウンディングボックス計算、高さグリッド（HeightGrid）構築、
/// 路面（GroundRoad）情報管理および地形高さ取得APIを提供する
/// </summary>
class MapSystem : public KdScriptComponent
{
public:
	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	MapSystem() = default;
	~MapSystem() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Start() override;
	/// <summary>境界・高さグリッド・道路高さが未構築なら構築する（Start より先に他スクリプトから情報が必要な時用）</summary>
	void EnsureBuilt();
	void Update() override;
	void LateUpdate() override;

	//=========================================================
	// 公開情報取得・高さ取得API
	//=========================================================
	float GetBottomY() const { return m_bottomY; }
	KdVector2 GetMapX() const { return m_mapX; }
	KdVector2 GetMapZ() const { return m_mapZ; }
	DirectX::BoundingBox GetMapBounds() const { return m_mapBounds; }

	/// <summary>指定したXZ座標の地形上面の高さを取得（未登録セルはマップ底面）</summary>
	float GetGroundHeight(float x, float z) const;

	/// <summary>道路ノード（GroundRoad）が検出されたか</summary>
	bool  HasRoad() const { return m_hasRoad; }

	/// <summary>道路上面のY座標を取得</summary>
	float GetRoadHeight() const { return m_roadTopY; }

	/// <summary>マップモデルのメッシュからバウンディングボックスと範囲を構築</summary>
	void BuildMapBounds();

	/// <summary>マップモデルのメッシュから高さグリッドを構築</summary>
	void BuildHeightGrid();

	/// <summary>名前に pattern を含むノードのワールド座標を、ノード名の昇順で返す（経路の順番保証用）</summary>
	std::vector<KdVector3> FindPointsByNamePatternSorted(const std::string& pattern) const;

	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;
	void PostDeserialize() override;

private:
	//=========================================================
	// 内部データ構造
	//=========================================================
	/// <summary>高さグリッドの1セル</summary>
	struct HeightCell
	{
		float height = 0.0f;
	};

	/// <summary>高さグリッドのセル座標（グリッド単位のX/Z）</summary>
	struct CellKey
	{
		int x = 0;
		int z = 0;

		bool operator==(const CellKey& other) const
		{
			return (x == other.x && z == other.z);
		}
	};

	/// <summary>CellKey用ハッシュ（unordered_mapのキーに使用）</summary>
	struct CellHash
	{
		size_t operator()(const CellKey& key) const
		{
			size_t hashX = std::hash<int>()(key.x);
			size_t hashZ = std::hash<int>()(key.z);
			return hashX ^ (hashZ << 1);
		}
	};

	//=========================================================
	// 内部処理
	//=========================================================
	/// <summary>名前に pattern を含むノードの（ノード名, ワールド座標）一覧をモデル内の順序で収集</summary>
	std::vector<std::pair<std::string, KdVector3>> CollectNodePositionsByPattern(const std::string& pattern) const;

	/// <summary>名前に pattern を含むノードのワールド座標一覧をモデル内の順序で返す</summary>
	std::vector<KdVector3> FindPointsByNamePattern(const std::string& pattern) const;

	/// <summary>指定した座標一覧にPrefabを生成・配置する共通処理</summary>
	void SpawnPrefabAtPoints(
		const KdRefPrefab& prefab,
		const std::vector<KdVector3>& points,
		const std::string& objectName);

	/// <summary>参照中のGameObjectを座標一覧の先頭へ移動し、非アクティブ化する</summary>
	void SpawnRefGameObjectAtPoints(
		KdRefGameObject& refObject,
		const std::vector<KdVector3>& points,
		const std::string& objectName);

	/// <summary>GroundRoad ノードの上面の高さ（ワールドY）を求める</summary>
	void BuildRoadHeight();

	/// <summary>ワールド座標をグリッドセル座標へ変換</summary>
	CellKey ToCellKey(float x, float z) const;

private:
	//=========================================================
	// 定数
	//=========================================================
	static constexpr float kDefaultMapRangeMin = -1000.0f; // マップ座標範囲の初期値（最小）
	static constexpr float kDefaultMapRangeMax = 1000.0f;  // マップ座標範囲の初期値（最大）
	static constexpr float kDefaultGridSize    = 50.0f;    // 高さグリッド解像度の初期値

	//=========================================================
	// メンバ変数
	//=========================================================
	KdRefGameObject m_mapModel; // マップモデルオブジェクト参照

	float                m_bottomY   = 0.0f;                                    // マップ底面のY座標
	KdVector2            m_mapX      = { kDefaultMapRangeMin, kDefaultMapRangeMax }; // X座標範囲 [min, max]
	KdVector2            m_mapZ      = { kDefaultMapRangeMin, kDefaultMapRangeMax }; // Z座標範囲 [min, max]
	DirectX::BoundingBox m_mapBounds;                                           // マップ境界ボックス

	// 道路（GroundRoad）情報
	std::string m_roadNodeName = "GroundRoad"; // 道路ノード名
	bool        m_hasRoad      = false;        // 道路ノード検出フラグ
	float       m_roadTopY     = 0.0f;         // 道路上面のY座標
	bool        m_isBuilt      = false;        // 境界・高さグリッド構築済みフラグ

	// 高さグリッド（Height Grid）
	float m_gridSize = kDefaultGridSize;                                  // グリッド解像度
	std::unordered_map<CellKey, HeightCell, CellHash> m_heightGrid;       // セル別高さキャッシュ
};
