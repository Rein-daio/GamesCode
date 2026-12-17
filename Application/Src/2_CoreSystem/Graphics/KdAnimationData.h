#pragma once



//==========================================================
// 一つのアニメーションのデータ
//
//==========================================================
struct aiAnimation;

struct KdAnimationData
{
public:
	// Assimpから読み込んで来たデータをこちらのフォーマットに変換
	void Parse(aiAnimation* src, const std::vector<KdModelData::NodeData>& allNodes);

	// ファイルへ保存
	void Save(const std::string& filename);

	// ファイルから読み込み
	bool Load(const std::string& filename);

	// このアニメーション全体の情報
	std::string Name = "";
	double LengthInTick = 0.0f;		// Tick(多分フレームと同義)単位での長さ
	double TicksParSecond = 0.0f;	// 一秒間の進行Tick数(0の可能性あり)
	double LengthInSecond = 0.0f;	// アニメーションの継続時間（秒単位）

	// 1パーツ(ボーン)ごとの情報
	struct PerNode
	{
		std::string Name = ""; // 対象ノードの名前
		int NodeIndex = -1; // 対応するノードのIndex

		// フレーム(姿勢)単位での移動・回転・拡縮のデータ
		struct PositionKey
		{
			double Time = 0;
			KdVector3 vPos;
		};
		std::vector<PositionKey> PositionKeys;
		// 指定時間の座標を補間計算して取得
		KdVector3 GetInterpolatedPosition(double time) const;

		struct RotationKey
		{
			double Time = 0;
			KdQuaternion qRot;
		};
		std::vector<RotationKey> RotationKeys;
		// 指定時間の回転を補間計算して取得
		KdQuaternion GetInterpolatedRotation(double time) const;

		struct ScaleKey 
		{
			double Time = 0;
			KdVector3 vScale;
		};
		std::vector<ScaleKey> ScaleKeys;
		// 指定時間の拡縮を補間計算して取得
		KdVector3 GetInterpolatedScale(double time) const;
	};
	std::vector<PerNode> PerNodes;
};
