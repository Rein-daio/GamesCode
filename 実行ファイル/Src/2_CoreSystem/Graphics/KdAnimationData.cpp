#include "Pch.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>

#include "KdMeshLoader.h"
#include "KdAnimationData.h"

#include "../nlohmann/KdJsonUtility.h"

void KdAnimationData::Save(const std::string& filename)
{
	nlohmann::json j;

	j["Name"] = Name;
	j["LengthInTick"] = LengthInTick;
	j["TicksParSecond"] = TicksParSecond;
	j["LengthInSecond"] = LengthInSecond;

	// ノードごとのデータ
	for (const auto& node : PerNodes)
	{
		nlohmann::json jNode;
		jNode["Name"] = node.Name;
		jNode["NodeIndex"] = node.NodeIndex;

		// Position Keys
		for (const auto& key : node.PositionKeys)
		{
			nlohmann::json jKey;
			jKey["Time"] = key.Time;
			jKey["Val"] = { key.vPos.x, key.vPos.y, key.vPos.z };
			jNode["PosKeys"].push_back(jKey);
		}

		// Rotation Keys
		for (const auto& key : node.RotationKeys)
		{
			nlohmann::json jKey;
			jKey["Time"] = key.Time;
			jKey["Val"] = { key.qRot.x, key.qRot.y, key.qRot.z, key.qRot.w };
			jNode["RotKeys"].push_back(jKey);
		}

		// Scale Keys
		for (const auto& key : node.ScaleKeys)
		{
			nlohmann::json jKey;
			jKey["Time"] = key.Time;
			jKey["Val"] = { key.vScale.x, key.vScale.y, key.vScale.z };
			jNode["ScaleKeys"].push_back(jKey);
		}

		j["Nodes"].push_back(jNode);
	}

	// ファイル書き込み
	std::ofstream ofs(filename);
	if (ofs)
	{
		ofs << j.dump(4);
	}
}

bool KdAnimationData::Load(const std::string& filename)
{
	std::ifstream ifs(filename);
	if (!ifs) {
		return false;   // ファイルが開けない
	}

	nlohmann::json j;

	// JSON 形式チェック（OSM やバイナリが来たらここで弾く）
	try {
		ifs >> j;
	}
	catch (const nlohmann::json::parse_error&) {
		// JSON ではない → アニメーションではない
		return false;
	}

	// 必須フィールドチェック
	if (!j.contains("Name") || !j.contains("Nodes")) {
		return false;
	}

	Name = j["Name"];
	LengthInTick = j["LengthInTick"];
	TicksParSecond = j["TicksParSecond"];
	LengthInSecond = j["LengthInSecond"];

	PerNodes.clear();
	auto& nodes = j["Nodes"];
	for (auto& jNode : nodes)
	{
		PerNode node;
		node.Name = jNode["Name"];
		node.NodeIndex = jNode["NodeIndex"];

		// Position Keys
		if (jNode.contains("PosKeys"))
		{
			for (auto& jKey : jNode["PosKeys"])
			{
				PerNode::PositionKey key;
				key.Time = jKey["Time"];
				auto& val = jKey["Val"];
				key.vPos = { val[0], val[1], val[2] };
				node.PositionKeys.push_back(key);
			}
		}

		// Rotation Keys
		if (jNode.contains("RotKeys"))
		{
			for (auto& jKey : jNode["RotKeys"])
			{
				PerNode::RotationKey key;
				key.Time = jKey["Time"];
				auto& val = jKey["Val"];
				key.qRot = { val[0], val[1], val[2], val[3] };
				node.RotationKeys.push_back(key);
			}
		}

		// Scale Keys
		if (jNode.contains("ScaleKeys"))
		{
			for (auto& jKey : jNode["ScaleKeys"])
			{
				PerNode::ScaleKey key;
				key.Time = jKey["Time"];
				auto& val = jKey["Val"];
				key.vScale = { val[0], val[1], val[2] };
				node.ScaleKeys.push_back(key);
			}
		}

		PerNodes.push_back(node);
	}

	return true;
}

//===================================================
// 補間計算
//===================================================

// 座標の補間
KdVector3 KdAnimationData::PerNode::GetInterpolatedPosition(double time) const
{
	if (PositionKeys.empty()) return KdVector3::Zero;

	// キーが1つしかない、または時間が範囲外(最初より前)
	if (PositionKeys.size() == 1 || time <= PositionKeys.front().Time)
	{
		return PositionKeys.front().vPos;
	}
	// 時間が範囲外(最後より後)
	if (time >= PositionKeys.back().Time)
	{
		return PositionKeys.back().vPos;
	}

	// 二分探索で直後のキーを探す
	// upper_bound: 指定した値より大きい最初の要素を返す
	auto it = std::upper_bound(PositionKeys.begin(), PositionKeys.end(), time,
		[](double t, const PositionKey& key) { return t < key.Time; });

	// 直前のキー
	const auto& nextKey = *it;
	const auto& prevKey = *(it - 1);

	// 補間係数算出
	double range = nextKey.Time - prevKey.Time;
	double t = 0.0f;
	if (range > 0.0)
	{
		t = (time - prevKey.Time) / range;
	}

	// 線形補間
	return DirectX::SimpleMath::Vector3::Lerp(prevKey.vPos, nextKey.vPos, (float)t);
}

// 回転の補間
KdQuaternion KdAnimationData::PerNode::GetInterpolatedRotation(double time) const
{
	if (RotationKeys.empty()) return KdQuaternion::Identity;

	if (RotationKeys.size() == 1 || time <= RotationKeys.front().Time)
	{
		return RotationKeys.front().qRot;
	}
	if (time >= RotationKeys.back().Time)
	{
		return RotationKeys.back().qRot;
	}

	auto it = std::upper_bound(RotationKeys.begin(), RotationKeys.end(), time,
		[](double t, const RotationKey& key) { return t < key.Time; });

	const auto& nextKey = *it;
	const auto& prevKey = *(it - 1);

	double range = nextKey.Time - prevKey.Time;
	double t = 0.0f;
	if (range > 0.0)
	{
		t = (time - prevKey.Time) / range;
	}

	// 球面線形補間
	return DirectX::SimpleMath::Quaternion::Slerp(prevKey.qRot, nextKey.qRot, (float)t);
}

// 拡縮の補間
KdVector3 KdAnimationData::PerNode::GetInterpolatedScale(double time) const
{
	if (ScaleKeys.empty()) return { 1.0f, 1.0f, 1.0f };

	if (ScaleKeys.size() == 1 || time <= ScaleKeys.front().Time)
	{
		return ScaleKeys.front().vScale;
	}
	if (time >= ScaleKeys.back().Time)
	{
		return ScaleKeys.back().vScale;
	}

	auto it = std::upper_bound(ScaleKeys.begin(), ScaleKeys.end(), time,
		[](double t, const ScaleKey& key) { return t < key.Time; });

	const auto& nextKey = *it;
	const auto& prevKey = *(it - 1);

	double range = nextKey.Time - prevKey.Time;
	double t = 0.0f;
	if (range > 0.0)
	{
		t = (time - prevKey.Time) / range;
	}

	return DirectX::SimpleMath::Vector3::Lerp(prevKey.vScale, nextKey.vScale, (float)t);
}

void KdAnimationData::Parse(aiAnimation* src, const std::vector<KdModelData::NodeData>& allNodes)
{
	Name = src->mName.C_Str(); // アニメーション名

	LengthInTick = src->mDuration;	// アニメーションのフレーム数
	TicksParSecond = src->mTicksPerSecond; // 一秒間の進行フレーム数

	// 環境により指定されていない可能性があるらしいので、指定されていないかったら仮に60FPSとする
	if (TicksParSecond == 0)
	{
		TicksParSecond = 60.0f;
	}

	// アニメーションの継続時間(秒)
	LengthInSecond = LengthInTick / TicksParSecond;

	// アニメーションの割り振られている部位ごとに読み込み
	UINT numChannel = src->mNumChannels;
	for (UINT idx = 0; idx < numChannel; idx++)
	{
		aiNodeAnim* srcChannel = src->mChannels[idx];
		KdAnimationData::PerNode destNode;

		destNode.Name = srcChannel->mNodeName.C_Str(); // 対応するパーツの名前
		
		// 名前からノードのIndexを割り出しておく
		for(UINT nc = 0; nc < allNodes.size(); nc++)
		{
			if(allNodes[nc].NodeName == destNode.Name)
			{
				destNode.NodeIndex = nc;
				break;
			}
		}

		// Positions
		UINT numKey = srcChannel->mNumPositionKeys;
		for(UINT pCnt = 0; pCnt < numKey; pCnt++)
		{
			aiVectorKey src = srcChannel->mPositionKeys[pCnt];
			KdAnimationData::PerNode::PositionKey dest;

			dest.Time = src.mTime;
			dest.vPos.x = src.mValue.x;
			dest.vPos.y = src.mValue.y;
			dest.vPos.z = src.mValue.z;
			destNode.PositionKeys.push_back(dest);
		}

		//Rotaions
		numKey = srcChannel->mNumRotationKeys;
		for(UINT rCnt = 0; rCnt < numKey; rCnt++)
		{
			aiQuatKey src = srcChannel->mRotationKeys[rCnt];
			KdAnimationData::PerNode::RotationKey dest;

			dest.Time = src.mTime;
			dest.qRot.x = src.mValue.x;
			dest.qRot.y = src.mValue.y;
			dest.qRot.z = src.mValue.z;
			dest.qRot.w = src.mValue.w;
			destNode.RotationKeys.push_back(dest);
		}

		// Scales
		numKey = srcChannel->mNumScalingKeys;
		for (UINT sCnt = 0; sCnt < numKey; sCnt++)
		{
			aiVectorKey src = srcChannel->mScalingKeys[sCnt];
			KdAnimationData::PerNode::ScaleKey dest;

			dest.Time = src.mTime;
			dest.vScale.x = src.mValue.x;
			dest.vScale.y = src.mValue.y;
			dest.vScale.z = src.mValue.z;
			destNode.ScaleKeys.push_back(dest);
		}

		PerNodes.push_back(destNode);
	}
}
