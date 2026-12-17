#pragma once

#include <string>
#include <algorithm>
#include <cmath>
#include <fstream>
#include "2_CoreSystem/Audio/KdAudio.h"

//==========================================================
// KdGameSettings : ゲーム内で調整できる設定（BGM音量 / SE音量 / 難易度）
//
//   ・BGM / SE 音量   : 0〜100%（既定 100% = 従来どおりの音量）
//   ・難易度（タイトル画面でのみ変更できる）
//       ボクセルの出現ベース数 : KdBreakableComponent::m_divideCount  （既定 8）
//       ボクセルの出現倍率     : KdBreakableComponent::m_subdivideLevel（既定 4）
//       ボクセルを壊したとき出る「吸収できる破片」の最大数 = ベース数 × 倍率（最低 1）
//   ・得点倍率（ベース数 × 倍率 で決まる）
//       P = ベース数 × 倍率
//       得点倍率 = 32 ÷ P  （標準 8 × 4 = 32 のとき x1.00）
//       → 値が低いほど得点倍率が上がる。最大 x10.00 / 最小 x0.10 に丸める
//       → P = 0（倍率 0）のときは最大の x10.00
//   ・ステージ段階（マップ 0→1→2 の順に 0→1→2。GameScene がマップ生成時に設定）
//       1段階上がるごとに、ベース数と倍率を両方 1 ずつ下げる（実効値）。
//       例（標準 8 × 4）：0段階 8×4=32 → x1.00 / 1段階 7×3=21 → x1.52 / 2段階 6×2=12 → x2.67
//       実効値は「吸収できる破片の数」と得点倍率の両方に効くので、厳しいほど必ず倍率が上がる
//       （プレイヤーが設定した値は変えない。ステージ段階ぶんだけ下げて使う）
//   ・Random倍率（マップ選択が Random のときだけ。ボクセルが減る分、厳しいほど上がる。StageScoreRate.h）
//       最終的な得点倍率 = 実効の難易度（ステージ段階込み）の倍率 × Random
//   ・ボクセル数の倍率（Random 選択時などに GameScene がマップ生成前に設定。KdVoxelizerComponent の目標ボクセル数に掛かる）
//
//   設定は game_settings.json（実行フォルダ）に保存され、次回起動時に読み込まれる。
//   変更は次にボクセルを壊した時からすぐ反映される（再起動不要）。
//   ※ KdBreakableComponent の m_divideCount / m_subdivideLevel（エディタ値）よりも、この設定が優先される。
//==========================================================
class KdGameSettings
{
public:
	static KdGameSettings& Get()
	{
		static KdGameSettings s;
		return s;
	}

	//-------------------------------------------------
	// 音量
	//-------------------------------------------------
	float GetBgmVolume() const { return m_bgmVolume; }
	float GetSeVolume() const { return m_seVolume; }

	void SetBgmVolume(float v) { m_bgmVolume = std::clamp(v, 0.0f, 1.0f); Changed(); }
	void SetSeVolume(float v) { m_seVolume = std::clamp(v, 0.0f, 1.0f); Changed(); }

	//-------------------------------------------------
	// 難易度（ボクセルの出現ベース数 / 出現倍率）
	//-------------------------------------------------
	static constexpr int   kDefaultDivide = 8;     // 標準のベース数（KdBreakableComponent の既定値）
	static constexpr int   kDefaultLevel = 4;      // 標準の倍率
	static constexpr int   kMinDivide = 1;
	static constexpr int   kMaxDivide = 16;
	static constexpr int   kMinLevel = 1;
	static constexpr int   kMaxLevel = 10;         // 32 × 10 = 320 → 得点倍率 x0.10（下限）
	static constexpr int   kStandardProduct = kDefaultDivide * kDefaultLevel; // 標準（8 × 4 = 32）
	static constexpr float kMinRate = 0.1f;
	static constexpr float kMaxRate = 20.0f;

	int GetDivideCount() const { return m_divideCount; }     // ボクセルの出現ベース数
	int GetSubdivideLevel() const { return m_subdivideLevel; } // ボクセルの出現倍率

	void SetDivideCount(int v) { m_divideCount = std::clamp(v, kMinDivide, kMaxDivide); Changed(); }
	void SetSubdivideLevel(int v) { m_subdivideLevel = std::clamp(v, kMinLevel, kMaxLevel); Changed(); }

	//-------------------------------------------------
	// ステージ段階（1段階ごとにベース数・倍率を1ずつ下げる）。実行中だけ。Save しない
	//-------------------------------------------------
	static constexpr int kMaxStageStep = 8;
	int  GetStageStep() const { return m_stageStep; }
	void SetStageStep(int v) { m_stageStep = std::clamp(v, 0, kMaxStageStep); }

	// ステージ段階ぶん下げた、実際に使うベース数・倍率（下限は 1）
	int GetEffectiveDivideCount() const { return std::max(kMinDivide, m_divideCount - m_stageStep); }
	int GetEffectiveSubdivideLevel() const { return std::max(kMinLevel, m_subdivideLevel - m_stageStep); }

	// ベース数 × 倍率（ステージ段階込みの実効値）
	int GetProduct() const { return GetEffectiveDivideCount() * GetEffectiveSubdivideLevel(); }

	// 指定したステージ段階での難易度の得点倍率（マップ選択画面の表示用。今の設定値を基準にする）
	float ScoreRateForStep(int step) const
	{
		const int s = std::clamp(step, 0, kMaxStageStep);
		const int p = std::max(kMinDivide, m_divideCount - s) * std::max(kMinLevel, m_subdivideLevel - s);
		return std::clamp((float)kStandardProduct / (float)p, kMinRate, kMaxRate);
	}

	// 吸収できる破片の最大数（KdBreakableComponent::SpawnGlowingCubePiece が使う）
	int GetMaxPieceCount() const { return std::max(1, GetProduct()); }

	// 難易度の得点倍率 = 32 ÷ （ベース数 × 倍率）。低いほど高い（ステージ段階で下がった分を含む）
	float GetDifficultyScoreRate() const
	{
		const int p = GetProduct();
		if (p <= 0) return kMaxRate;
		return std::clamp((float)kStandardProduct / (float)p, kMinRate, kMaxRate);
	}

	// Random 選択時の追加の得点倍率（Random でなければ 1.0）。GameScene がマップ生成時に設定する。保存はしない
	float GetRandomScoreRate() const { return m_randomScoreRate; }
	void  SetRandomScoreRate(float v) { m_randomScoreRate = std::clamp(v, 1.0f, kMaxRate); }

	// 最終的な得点倍率 = 難易度（ステージ段階込み）× Random（Score が使う）。厳しいほど高い
	float GetScoreRate() const
	{
		return std::clamp(GetDifficultyScoreRate() * m_randomScoreRate, kMinRate, kMaxRate);
	}

	// ボクセル数の倍率（マップのボクセル化の目標数に掛かる。1.0=そのまま、0.7=約30%減）。実行中だけ。Save しない。
	// ボクセル化はマップ生成時に行われるので、GameScene がマップを生成する前に設定する
	float GetVoxelTargetScale() const { return m_voxelTargetScale; }
	void  SetVoxelTargetScale(float v) { m_voxelTargetScale = std::clamp(v, 0.1f, 10.0f); }

	// ボクセル化の目標数（KdVoxelizerComponent が使う）。エディタの値に、ボクセル数の倍率を掛ける
	int ResolveVoxelTarget(int sceneValue) const
	{
		return std::max(1, (int)std::lround((float)sceneValue * m_voxelTargetScale));
	}

	//-------------------------------------------------
	// 保存・読み込み
	//-------------------------------------------------
	void Save() const
	{
		nlohmann::json j;
		j["BgmVolume"] = m_bgmVolume;
		j["SeVolume"] = m_seVolume;
		j["DivideCount"] = m_divideCount;
		j["SubdivideLevel"] = m_subdivideLevel;
		std::ofstream ofs(kFileName);
		if (ofs) ofs << j.dump(2);
	}

	void Load()
	{
		std::ifstream ifs(kFileName);
		if (!ifs) return;
		try
		{
			nlohmann::json j = nlohmann::json::parse(ifs);
			m_bgmVolume = std::clamp(j.value("BgmVolume", 1.0f), 0.0f, 1.0f);
			m_seVolume = std::clamp(j.value("SeVolume", 1.0f), 0.0f, 1.0f);
			m_divideCount = std::clamp(j.value("DivideCount", kDefaultDivide), kMinDivide, kMaxDivide);
			m_subdivideLevel = std::clamp(j.value("SubdivideLevel", kDefaultLevel), kMinLevel, kMaxLevel);
		}
		catch (...) {} // 壊れていたら既定値のまま
	}

private:
	KdGameSettings() { Load(); ApplyAudio(); }

	// BGM / SE 音量を、サウンドシステム（KdAudioManager）のマスター音量へ反映する。
	// 実際の音量は KdSoundInstance::Play / ApplyVolume で「個別の音量 × マスター音量」になる
	void ApplyAudio() const
	{
		KdAudioManager& audio = KdAudioManager::GetInstance();
		audio.SetCategoryVolume(KdSoundCategory::BGM, m_bgmVolume);
		audio.SetCategoryVolume(KdSoundCategory::SE, m_seVolume);
	}

	void Changed()
	{
		ApplyAudio();
		Save();
	}

	static constexpr const char* kFileName = "game_settings.json";
	float m_bgmVolume = 1.0f;
	float m_seVolume = 0.25f;
	int   m_divideCount = kDefaultDivide;
	int   m_subdivideLevel = kDefaultLevel;
	int   m_stageStep = 0;           // ステージ段階（実行中だけ。Save しない）
	float m_randomScoreRate = 1.0f; // Random 倍率（実行中だけ。Save しない）
	float m_voxelTargetScale = 1.0f; // ボクセル数の倍率（実行中だけ。Save しない）
};