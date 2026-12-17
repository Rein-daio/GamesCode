#pragma once

#include <chrono>
#include <algorithm>
#include "KdPerfProbe.h"

//==========================================================
// KdFrameGovernor : フレーム時間を見て、負荷の高い演出を自動で絞る（目標 60FPS を維持する）
//
//   ・毎フレーム最後に Update() を呼ぶ（KdFramework）
//   ・平均フレーム時間が目標を超え続けたら level を上げる（最大 3）。余裕が続いたら下げる
//   ・各所が level を見て負荷を調整する
//       level 1 : 破片の同時数を 60% に
//       level 2 : 破片 30% ＋ 影の遠いカスケードを描かない
//       level 3 : 破片 10% ＋ 影は近いカスケードだけ
//   ・影を描かないカスケードは「影なし」になるだけで、表示は壊れない
//
//   調整値は下の定数。Release/デバッガ無しで測るのが前提
//==========================================================
namespace KdFrameGovernor
{
	constexpr float kTargetFps = 60.0f;
	constexpr float kLowerFps = 55.0f;     // これを下回り続けたら絞る
	constexpr float kRecoverFps = 66.0f;   // これを上回り続けたら戻す（ヒステリシス）
	constexpr float kDownDelay = 0.6f;     // 絞るまでの継続秒数
	constexpr float kUpDelay = 4.0f;       // 戻すまでの継続秒数（ちらつき防止で長め）
	constexpr int   kMaxLevel = 3;
	constexpr bool  kEnable = true;

	struct State
	{
		int level = 0;
		float smoothDt = 1.0f / 60.0f;
		float lowTimer = 0.0f;
		float highTimer = 0.0f;
		std::chrono::steady_clock::time_point last{};
		bool hasLast = false;
	};

	inline State& Get()
	{
		static State s;
		return s;
	}

	inline int Level() { return kEnable ? Get().level : 0; }

	// 破片の同時数に掛ける倍率
	inline float DebrisScale()
	{
		static constexpr float scale[kMaxLevel + 1] = { 1.0f, 0.6f, 0.3f, 0.1f };
		return scale[std::clamp(Level(), 0, kMaxLevel)];
	}

	// 影カスケードのうち、描画してよい数（totalCascades のうち先頭から何枚か）
	inline int ShadowCascadesToDraw(int totalCascades)
	{
		const int cut = std::max(0, Level() - 1); // level 2 で1枚、level 3 で2枚減らす
		return std::max(1, totalCascades - cut);
	}

	// 1フレームの最後に1回呼ぶ
	inline void Update()
	{
		State& s = Get();
		const auto now = std::chrono::steady_clock::now();
		if (!s.hasLast) { s.last = now; s.hasLast = true; return; }

		float dt = std::chrono::duration<float>(now - s.last).count();
		s.last = now;
		dt = std::min(dt, 0.25f); // ロード等の長い停止は無視（誤って絞らない）

		s.smoothDt += (dt - s.smoothDt) * 0.1f;
		const float fps = 1.0f / std::max(s.smoothDt, 1e-4f);

		if (kEnable)
		{
			if (fps < kLowerFps)
			{
				s.lowTimer += dt;
				s.highTimer = 0.0f;
				if (s.lowTimer >= kDownDelay && s.level < kMaxLevel) { ++s.level; s.lowTimer = 0.0f; }
			}
			else if (fps > kRecoverFps)
			{
				s.highTimer += dt;
				s.lowTimer = 0.0f;
				if (s.highTimer >= kUpDelay && s.level > 0) { --s.level; s.highTimer = 0.0f; }
			}
			else
			{
				s.lowTimer = 0.0f;
				s.highTimer = 0.0f;
			}
		}

		// perf_log.txt にいまの level を残す（計測版のみ）
		static const char* const names[kMaxLevel + 1] = {
			"[Governor] level 0 (通常)", "[Governor] level 1 (破片60%)", "[Governor] level 2 (破片30%+影の遠景OFF)", "[Governor] level 3 (破片10%+影は近景のみ)" };
		KD_PERF(names[std::clamp(s.level, 0, kMaxLevel)]);
	}
}
