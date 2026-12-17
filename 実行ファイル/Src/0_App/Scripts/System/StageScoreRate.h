#pragma once

//==========================================================
// StageScoreRate : ステージ（マップ）ごとの難しさと得点倍率
//
//   ★ 原則：厳しければ厳しいほど得点倍率が上がる。Random はさらに上がる
//
//   ・ステージ段階 = マップ番号（Map 0, 1, 2…の順に難しくなる）。GameScene の MapPrefabs をその順に並べる
//   ・段階が1つ上がるごとに、ベース数と倍率を1ずつ下げる（KdGameSettings のステージ段階）。
//     得点倍率は 32 ÷ (ベース数 × 倍率) なので、倍率の表は不要で、自動で上がる
//   ・マップ選択が Random のときは、ボクセル数を kRandomVoxelScale 倍に減らし（ハイリスク）、
//     得点倍率に kRandomBonus を掛ける（ハイリターン）。最終倍率 = 選ばれたマップの倍率 × kRandomBonus
//   ・タイトルのマップ選択（MapSelect）の表示も、これらの値を使う
//==========================================================
namespace StageScoreRate
{
	// ★ Random を選んだときのボクセル数の倍率（仮の値）
	constexpr float kRandomVoxelScale = 0.5f; // ボクセル数が 50%（約50%減）になる

	// ★ Random を選んだときの得点倍率（選ばれたマップの倍率に掛かる）
	constexpr float kRandomBonus = 5.0f;

	/// <summary>Random を選んだときに掛かる得点倍率</summary>
	inline float RandomBonus() { return kRandomBonus; }

	/// <summary>マップ番号（0〜）に対応するステージ段階。範囲外は 0</summary>
	inline int StageStep(int mapIndex)
	{
		return mapIndex > 0 ? mapIndex : 0;
	}
}