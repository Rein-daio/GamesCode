#pragma once

#include "KdComponent.h"

class KdPrimitiveRenderer;
class KdCollisionShape;

// 切り分け用のタグ
enum CollisionTags
{
	Character = 0x01,
	StageObject = 0x02,
	BreakableObject = 0x04,
	SuckObject = 0x08,
	//LookObject = 0x08,
	All = 0xFFFFFFFF,
};

// 判定結果
struct KdCollisionResult {
	std::weak_ptr<KdCollisionShape> other; // この結果の当たった相手
	bool isHit = false;     // 当たったか？
	KdVector3 pushVector;   // どっちにどれだけ進めば重なりが解消されるか？
	KdVector3 hitPos;    // どこでぶつかったか（エフェクトを出す用）
	int nodeIndex = -1;  // 当たったノードのIndex
};

// レイ判定用
struct KdRayInfo
{
	KdVector3 startPos = {};
	KdVector3 rayDir = { 0,0,1 };
	float range = 10.0f;
	UINT collisionMask = CollisionTags::All; // 判定対象のマスク

	std::shared_ptr<KdGameObject> m_ignoreObject = nullptr; // 判定を無視するオブジェクト
};
struct KdRayResult
{
	std::weak_ptr<KdCollisionShape> other;
	bool isHit = false;
	float distance = 0; // startPosからの距離
	KdVector3 hitPos = {};    // 衝突地点
	KdVector3 hitNormal = {}; // 衝突した面の法線
	int nodeIndex = -1;       // 当たったノードのIndex
};



// 当たり判定(当てられる側)のコンポーネント
// 判定されたいオブジェクトには全てこれを付ける

// 形状毎データ
class KdCollisionShape : public std::enable_shared_from_this<KdCollisionShape>
{
public:
	enum ShapeId
	{
		Box,
		Sphere,
		Capsule,
		Mesh,
	};

	KdCollisionShape(){}
	KdCollisionShape(const std::shared_ptr<KdGameObject>& owner){ m_gameObject = owner;}

	// 現在有効な判定群と当たり判定
	virtual void CollisionDetection(std::vector<KdCollisionResult>& outResults, UINT collisionMask = CollisionTags::All) = 0;

	// ★ 追加：CollisionDetectionの共通処理（Box/Sphere/Capsule/Meshで内容が同一だったため集約）
	//    各派生クラスのCollisionDetection実装から呼び出す
	void CollisionDetectionCommon(std::vector<KdCollisionResult>& outResults, UINT collisionMask);
	// 渡されたレイ情報と当たり判定
	virtual bool RayCast(const KdRayInfo& ray, KdRayResult& out) = 0;

	virtual ShapeId GetShapeId() const = 0;

	virtual void Editor_ImGui();

	// 保存読み込み
	virtual void Deserialize(const nlohmann::json& jsonObj) = 0;
	virtual void Serialize(nlohmann::json& outJson) const = 0;

	
	// 表示用の名前
	std::string m_name = "No Attach";

	// この判定がくっついているGameObject
	std::weak_ptr<KdGameObject> m_gameObject;

	// そのオブジェクトからどれくらいずらすか
	KdVector3 m_offset = {};

	// 判定切り分け用のビットフラグ
	UINT m_tags = CollisionTags::All;

	// ブロードフェーズ用AABB (ワールド空間)
	mutable DirectX::BoundingBox m_worldAABB;

	// エリア判定用（押し戻しを発生させない）
	bool m_isTrigger = false;

	// AABBの更新
	virtual void UpdateWorldAABB(const KdMatrix& world) = 0;
	virtual DirectX::BoundingBox GetWorldAABB(const KdMatrix& world) const
	{
		// デフォルト実装：極大のAABBを返す（必ずヒット扱い＝ブロードフェーズをスキップしない）
		DirectX::BoundingBox box;
		box.Center = { 0.0f, 0.0f, 0.0f };
		box.Extents = { FLT_MAX * 0.5f, FLT_MAX * 0.5f, FLT_MAX * 0.5f };
		return box;
	}
};
// 箱
class KdCollisionShapeBox : public KdCollisionShape
{
public:
	KdCollisionShapeBox(){ m_name = "Box";}
	ShapeId GetShapeId() const override { return Box; }

	void CollisionDetection(std::vector<KdCollisionResult>& outResults, UINT collisionMask = CollisionTags::All) override;
	bool RayCast(const KdRayInfo& ray, KdRayResult& out) override;

	void UpdateWorldAABB(const KdMatrix& world) override;

	void Deserialize(const nlohmann::json& jsonObj) override;
	void Serialize(nlohmann::json& outJson) const override;

	float m_width = 1.0f;
	float m_height = 1.0f;
	float m_depth = 1.0f;

	void Editor_ImGui() override;
	DirectX::BoundingBox GetWorldAABB(const KdMatrix& world) const override
	{
		KdVector3 center = KdVector3::Transform(m_offset, world);
		KdVector3 extents = {
			m_width * 0.5f * world.Right().Length(),
			m_height * 0.5f * world.Up().Length(),
			m_depth * 0.5f * world.Forward().Length()
		};
		DirectX::BoundingBox box;
		box.Center = center;
		box.Extents = extents;
		return box;
	}
};
// 球
class KdCollisionShapeSphere: public KdCollisionShape
{
public:
	KdCollisionShapeSphere() { m_name = "Sphere"; }
	ShapeId GetShapeId() const override { return Sphere; }

	void CollisionDetection(std::vector<KdCollisionResult>& outResults, UINT collisionMask = CollisionTags::All) override;
	bool RayCast(const KdRayInfo& ray, KdRayResult& out) override;

	void UpdateWorldAABB(const KdMatrix& world) override;

	void Deserialize(const nlohmann::json& jsonObj) override;
	void Serialize(nlohmann::json& outJson) const override;

	float radius = 1.0f;

	void Editor_ImGui() override;
	DirectX::BoundingBox GetWorldAABB(const KdMatrix& world) const override
	{
		KdVector3 center = KdVector3::Transform(m_offset, world);
		DirectX::BoundingBox box;
		box.Center = center;
		box.Extents = { radius, radius, radius };
		return box;
	}
};

// カプセル
class KdCollisionShapeCapsule : public KdCollisionShape
{
public:
	KdCollisionShapeCapsule() { m_name = "Capsule"; }
	ShapeId GetShapeId() const override { return Capsule; }

	void CollisionDetection(std::vector<KdCollisionResult>& outResults, UINT collisionMask = CollisionTags::All) override;
	bool RayCast(const KdRayInfo& ray, KdRayResult& out) override;

	void UpdateWorldAABB(const KdMatrix& world) override;

	void Deserialize(const nlohmann::json& jsonObj) override;
	void Serialize(nlohmann::json& outJson) const override;

	float radius = 1.0f; // カプセルの半径
	float height = 1.0f; // カプセルの真っ直ぐな部分の長さ

	void Editor_ImGui() override;
	DirectX::BoundingBox GetWorldAABB(const KdMatrix& world) const override;
	
	
};

// メッシュ
class KdCollisionShapeMesh : public KdCollisionShape
{
public:
	KdCollisionShapeMesh() { m_name = "Mesh"; }
	ShapeId GetShapeId() const override { return Mesh; }

	void CollisionDetection(std::vector<KdCollisionResult>& outResults, UINT collisionMask = CollisionTags::All) override;
	bool RayCast(const KdRayInfo& ray, KdRayResult& out) override;

	void UpdateWorldAABB(const KdMatrix& world) override;

	void Deserialize(const nlohmann::json& jsonObj) override;
	void Serialize(nlohmann::json& outJson) const override;

	struct SubMeshAABB {
		DirectX::BoundingBox box;
		uint32_t meshDataIdx=0;
		uint32_t faceStart=0;
		uint32_t faceCount=0;
	};

	std::map<std::shared_ptr<KdMesh>, std::vector<SubMeshAABB>> m_subAABBMap;
	void RebuildSubAABBs();

	void Editor_ImGui() override;
	struct Triangle
	{
		KdVector3 p0;
		KdVector3 p1;
		KdVector3 p2;
	};

	std::vector<Triangle> m_triangles;

	// ★ 追加：m_triangles 用の粗いバッチ分割（RebuildSubAABBsと同じ発想）
	struct TriangleBatch
	{
		DirectX::BoundingBox localBox; // ローカル空間(オフセット適用前)でのAABB
		uint32_t start = 0;            // m_triangles内の開始インデックス
		uint32_t count = 0;            // このバッチに含まれる三角形数
	};

	void SetMeshTriangles(const std::vector<Triangle>& tris)
	{
		m_triangles = tris;
		m_isAABBInit = false;
		m_triangleBatchesDirty = true; // ★ 追加：三角形が変わったらバッチも作り直す
	}
	std::shared_ptr<KdModel> m_model;

	bool m_isBackfaceCulling = true;

	// AABBキャッシュ用
	mutable KdMatrix m_prevWorld;
	mutable bool m_isAABBInit = false;

	DirectX::BoundingBox GetWorldAABB(const KdMatrix& world) const override
	{
		if (!m_model && m_triangles.empty())
			return KdCollisionShape::GetWorldAABB(world);

		EnsureWorldAABB(world);
		return m_worldAABB;
	}

	// ★ 追加：バッチ一覧を取得（必要なら再構築してから返す）
	const std::vector<TriangleBatch>& GetTriangleBatches() const
	{
		if (m_triangleBatchesDirty)
		{
			RebuildTriangleBatches();
		}
		return m_triangleBatches;
	}

private:
	void EnsureWorldAABB(const KdMatrix& world) const;
	void RecalculateWorldAABB(const KdMatrix& world) const;

	// ★ 追加：m_triangles をバッチに分割し、各バッチのローカルAABBを計算する
	//    (mutableメンバのみ書き換えるのでconstのまま呼べる)
	void RebuildTriangleBatches() const;

	mutable std::vector<TriangleBatch> m_triangleBatches;
	mutable bool m_triangleBatchesDirty = true;
};
// コンポーネント
class KdColliderComponent : public KdComponent
{
public:
	virtual ~KdColliderComponent() {}

	virtual void Awake() override;
	virtual void Update() override;
	virtual void PreDraw() override;

	virtual void Editor_ImGui() override;

	//===============================
	// Serialize / Deserialize
	//===============================
	virtual void Deserialize(const nlohmann::json& jsonObj);
	virtual void Serialize(nlohmann::json& outJson) const;

	// 判定
	bool HitCheck(UINT collisionMask = CollisionTags::All);
	
	// 判定結果
	const std::vector<KdCollisionResult>& GetResults() const {return m_results;}
	const KdVector3& GetPushBack() const {return m_pushBack;}
	void SetCollisionShape(const std::shared_ptr<KdCollisionShape>& shape)
	{
		m_collider = shape;
		if (m_collider)
		{
			m_collider->m_gameObject = GetGameObject();
		}
	}

	std::shared_ptr<KdCollisionShape> GetCollisionShape() const
	{
		return m_collider;
	}
	
private:
	// 形状データ
	std::shared_ptr<KdCollisionShape> m_collider = nullptr;

	// 全ての判定結果が入る
	std::vector<KdCollisionResult> m_results;

	// 全ての判定結果から計算した最終的な押し戻し
	KdVector3 m_pushBack = {};

	// エリア判定用(ぶつかっても押し戻しの計算に反映させない)
	bool m_isTrigger = false;

	// デバッグ表示用
	std::shared_ptr<KdPrimitiveRenderer> m_debugRenderer;

	// デバッグ図形との同期
	void SyncDebugRenderer();

	
};


// 全ての当たり判定管理クラス
class KdColliderManager
{
public:

	void Begin(){ m_colliders.clear();}

	void RegistCollider(std::shared_ptr<KdCollisionShape> col)
	{
		m_colliders.push_back(col);
	}

	// 登録されているコライダーと渡されたレイを判定。戻り値は一番近い結果
	KdRayResult RayCast(const KdRayInfo& ray, std::vector<KdRayResult>* outResults = nullptr);

	// ★ 追加：球との当たり判定
	void SphereCollision(
		const KdVector3& center,
		float radius,
		UINT collisionMask,
		std::vector<KdCollisionResult>& outResults);
	
	const std::vector<std::shared_ptr<KdCollisionShape>>& GetActiveCollider() const { return m_colliders; }
private:
	std::vector< std::shared_ptr<KdCollisionShape> > m_colliders;

// シングルトン
public:
	KdColliderManager(){};
	~KdColliderManager(){};
	static KdColliderManager& GetInstance()
	{
		static KdColliderManager instance;
		return instance;
	}
};

// 総当り判定関数
bool KdCheckCollisionShape(
	KdCollisionResult& result,
	const KdCollisionShape* shapeA, const KdMatrix& worldA,
	const KdCollisionShape* shapeB, const KdMatrix& worldB);

