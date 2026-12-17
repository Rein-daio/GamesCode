#pragma once

// ============================================
// 基本図形の描画クラス
// デバッグ用の範囲表示やレイのライン描画などに使用
// ============================================

#include "KdComponent.h"

class KdPolygon;

class KdPrimitiveRenderer : public KdRendererComponent
{
public:
// 描画用データ------------------------>
	// 描画する図形の種類
	enum ShapeTypes
	{
		None,	// 何も描画しない
		Line,	// ライン描画
		Sphere,	// 球の描画
		Box,	// 箱の描画
		Capsule,// カプセルの描画
	};
	
	// 各図形の基底クラス
	class ShapeBase
	{
	public:
		// 図形名の取得
		virtual std::string GetName(){ return "None"; } 

		// エディタ用ImGui設定
		virtual void Editor_ImGui() {}

		// 頂点データの作成
		virtual bool CreateVertex(std::shared_ptr<KdPolygon> poly) = 0;

		// 描画できる状態かどうかの判定
		virtual bool IsEstablished(){ return false; }

		// 色の設定
		void SetColor(UINT col)
		{
			m_color = col;
			m_isCreated = false;
		}

		// 頂点数が変わるなどで再作成が必要な時
		void ReCreate(){ m_isCreated = false; }

		bool IsCreated(){return m_isCreated;}

		// 保存・読み込み
		virtual void Deserialize(const nlohmann::json& jsonData);
		virtual void Serialize(nlohmann::json& outJson) const;

	protected:
		// 全ての図形で共通して使用する色データ
		UINT m_color = 0xFFFFFFFF;
		// 頂点データが作成済みかどうか
		bool m_isCreated = false;

	public:
		// 当たり判定等から設定されるローカルオフセット
		KdVector3 m_localOffset = {0, 0, 0};
	};
	
	// ライン描画
	class LineShape : public ShapeBase
	{
	public:
		std::string GetName() override {return "Line";}
		bool CreateVertex(std::shared_ptr<KdPolygon> poly) override;
		bool IsEstablished() override;
		void Editor_ImGui() override;

		// 終点の座標を指定してその位置へラインを引く
		// 始点の場合はGameObjectの座標
		UINT AddPoint(const KdVector3& dir, float length);
	private:
		// 保存・読み込み
		void Deserialize(const nlohmann::json& jsonData) override;
		void Serialize(nlohmann::json& outJson) const override;

	private:
		// 登録されたポイント一覧
		std::vector<KdVector3> m_points;
	};

	// 球の図形クラス
	class SphereShape : public ShapeBase
	{
	public:
		std::string GetName() override { return "Sphere"; }
		bool CreateVertex(std::shared_ptr<KdPolygon> poly) override;
		bool IsEstablished() override;
		void Editor_ImGui() override;

		// 保存・読み込み
		void Deserialize(const nlohmann::json& jsonData) override;
		void Serialize(nlohmann::json& outJson) const override;

		void SetRadius(float r) { m_diameter = r * 2.0f; ReCreate(); }
	private:
		float m_diameter = 1.0f; // 直径
		int m_divisions = 8;     // 円の分割数(頂点の滑らかさ)
	};

	// 箱の図形クラス
	class BoxShape : public ShapeBase
	{
	public:
		std::string GetName() override { return "Box"; }
		bool CreateVertex(std::shared_ptr<KdPolygon> poly) override;
		bool IsEstablished() override;
		void Editor_ImGui() override;

		// 保存・読み込み
		void Deserialize(const nlohmann::json& jsonData) override;
		void Serialize(nlohmann::json& outJson) const override;

		void SetExtents(const KdVector3& e) { m_extents = e; ReCreate(); }
	private:
		KdVector3 m_extents = { 0.5f, 0.5f, 0.5f }; // 各軸の半径(半分の長さ)
	};

	// カプセルの図形クラス
	class CapsuleShape : public ShapeBase
	{
	public:
		std::string GetName() override { return "Capsule"; }
		bool CreateVertex(std::shared_ptr<KdPolygon> poly) override;
		bool IsEstablished() override;
		void Editor_ImGui() override;

		// 保存・読み込み
		void Deserialize(const nlohmann::json& jsonData) override;
		void Serialize(nlohmann::json& outJson) const override;

		void SetRadius(float r) { m_radius = r; ReCreate(); }
		void SetHeight(float h) { m_height = h; ReCreate(); }
	private:
		float m_radius = 0.5f; // 半径
		float m_height = 2.0f; // 全高 (シリンダー長 + 半径*2)
		int m_divisions = 8;   // 円の分割数
	};

// <------------------------描画用データ

	virtual void Start() override;
	virtual void PreDraw() override;
	virtual void Draw(bool opaque, KdShader::PassTags passTag) override;
	virtual void Editor_ImGui();

	// 保存・読み込み
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	// 図形作成処理
	bool CreateShape(ShapeTypes type);

	// 図形の詳細を設定して更新
	void SetShape(std::shared_ptr<ShapeBase> shape);

	// 現在設定されている図形の取得
	std::shared_ptr<ShapeBase> GetShape() const { return m_shape; }

private:
	// 現在描画している図形ID
	ShapeTypes m_shapeType = None;

	// 描画している図形の本体
	std::shared_ptr<ShapeBase> m_shape = nullptr;

	// 描画に使用するポリゴンデータ
	std::shared_ptr<KdPolygon> m_polygon = nullptr;
};