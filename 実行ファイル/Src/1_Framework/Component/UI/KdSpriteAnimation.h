#pragma once

#include "KdSpriteImage.h"

// スプライトシート（分割画像）を扱い、アニメーションやコマ指定ができるコンポーネント
class KdSpriteAnimation : public KdSpriteImage
{
public:
	// 初期化
	virtual void Awake() override;

	// 毎フレームのアニメーション自動更新
	virtual void Update() override;

	// エディタ（ImGui）用のプロパティ表示
	virtual void Editor_ImGui() override;

	// セーブ・ロード処理
	virtual void Deserialize(const nlohmann::json& jsonObj) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	// 画像の分割数を設定（例：横4マス、縦2マスなら 4, 2）
	void SetSplit(int splitX, int splitY);

	// 使用するコマを直接指定（左上が 0, 0）
	void SetFrame(int x, int y);

	// 使用するコマを1次元インデックスで指定（左上から右へ 0, 1, 2...）
	void SetFrame(int index);

	// アニメーションの再生・停止
	void Play() { m_isPlaying = true; }
	void Stop() { m_isPlaying = false; }
	void SetAnimationSpeed(float speed) { m_animSpeed = speed; }
	
	// アニメーションを最初から再生し直す
	void ResetAnimation();

	// 再生する行（Y位置）を指定する（例：上段が左歩き、下段が右歩きの場合などに使用）
	void SetAnimationRow(int y) { m_frameY = y; UpdateUV(); }

	// 任意のアニメーションパターンを設定（例: {0, 1, 0, 2}）
	void SetAnimationPattern(const std::vector<int>& pattern);

	// パターン指定を解除して通常ループに戻す
	void ClearAnimationPattern() { m_animPattern.clear(); }

private:
	// 現在のフレーム設定に合わせてポリゴンのUV（切り抜き範囲）を更新する
	void UpdateUV();

	int m_splitX = 1;
	int m_splitY = 1;

	int m_frameX = 0;
	int m_frameY = 0;

	// アニメーション制御用
	bool m_isPlaying = false;
	float m_animSpeed = 0.1f; // 1コマの切り替わり時間（秒）
	float m_animTimer = 0.0f;

	// パターン再生用
	std::vector<int> m_animPattern;
	int m_animCursor = 0;
};
