#pragma once

//==========================================================
// KdPerfProbe : 簡易プロファイラ（処理ごとの所要時間を 1 秒ごとにファイルへ出す）
//
//   使い方
//     KD_PERF("名前");          // そのスコープの所要時間を計測（名前は文字列リテラル）
//     KdPerf::EndFrame();       // 1フレームの最後に1回呼ぶ（1秒ごとに perf_log.txt へ書き出し）
//
//   出力: 実行フォルダの perf_log.txt（追記）。 1 行 = 1 処理
//     ms/f   : 1フレームあたりの平均所要時間（ms）
//     calls/f: 1フレームあたりの呼び出し回数
//
//   無効にするには KD_PERF_ENABLE を 0 にする（マクロが空になり、コストは 0）
//==========================================================
#define KD_PERF_ENABLE 1

#if KD_PERF_ENABLE

#include <chrono>
#include <vector>
#include <algorithm>
#include <unordered_map>
#include <cstdio>

namespace KdPerf
{
	struct Entry { double ms = 0.0; long long calls = 0; };

	// キーは文字列ポインタ（リテラル / typeid(...).name()）。同じ型・同じリテラルは同じポインタ
	inline std::unordered_map<const char*, Entry>& Table()
	{
		static std::unordered_map<const char*, Entry> t;
		return t;
	}

	class Scope
	{
	public:
		explicit Scope(const char* name) : m_name(name), m_start(std::chrono::steady_clock::now()) {}
		~Scope()
		{
			const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
			auto& e = Table()[m_name];
			e.ms += ms;
			e.calls++;
		}
	private:
		const char* m_name;
		std::chrono::steady_clock::time_point m_start;
	};

	// 1フレームの最後に呼ぶ。1秒たったら書き出してリセットする
	inline void EndFrame()
	{
		static int frames = 0;
		static auto last = std::chrono::steady_clock::now();
		++frames;

		const auto now = std::chrono::steady_clock::now();
		const double sec = std::chrono::duration<double>(now - last).count();
		if (sec < 1.0) return;

		std::vector<std::pair<const char*, Entry>> rows(Table().begin(), Table().end());
		std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.ms > b.second.ms; });

		FILE* fp = nullptr;
		if (fopen_s(&fp, "perf_log.txt", "a") == 0 && fp)
		{
			fprintf(fp, "---- %.1f fps (%.2f ms/frame) ----\n", frames / sec, sec * 1000.0 / frames);
			int n = 0;
			for (const auto& r : rows)
			{
				fprintf(fp, "%8.3f ms/f  %8.1f calls/f  %s\n", r.second.ms / frames, (double)r.second.calls / frames, r.first);
				if (++n >= 20) break; // 上位20件
			}
			fclose(fp);
		}

		Table().clear();
		frames = 0;
		last = now;
	}
}

#define KD_PERF_CAT2(a, b) a##b
#define KD_PERF_CAT(a, b) KD_PERF_CAT2(a, b)
#define KD_PERF(name) KdPerf::Scope KD_PERF_CAT(kdPerfScope_, __LINE__)(name)

#else

namespace KdPerf { inline void EndFrame() {} }
#define KD_PERF(name) ((void)0)

#endif
