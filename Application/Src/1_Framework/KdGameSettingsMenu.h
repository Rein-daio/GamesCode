#pragma once

#include <chrono>
#include <cstdio>
#include <string>
#include "KdGameSettings.h"
#include "KdFramework.h"
#include "KdScene.h"
#include "KdInput.h"
#include "Component/UI/KdTextComponent.h"

//==========================================================
// KdGameSettingsMenu : ゲーム内設定画面（キーボード操作）
//
//   表示できる場面
//     ・タイトル画面（シーン名に "Title" を含む） … BGM / SE / 難易度（ボクセルの出現ベース数・出現倍率）
//     ・ポーズ画面（"Pouse" オブジェクトが有効）   … BGM / SE のみ（難易度は出さない）
//
//   操作
//     F2           : 設定画面の 開く / 閉じる
//     ↑ / ↓       : 項目を選ぶ
//     ← / →       : 値を変える（押しっぱなしで連続変更）
//
//   ・画面の文字は KdTextComponent をコードで生成する（シーンファイルの編集は不要）。赤い文字＋黒い縁取り
//   ・毎フレーム KdFramework から Update() を呼ぶだけ。シーンのフリーズ（ポーズ中の更新停止）の影響を受けない
//   ・フォント・マテリアル・縁取りの太さは、シーン内の既存テキスト（スコアの "Num" を優先）から引き継ぐ。
//     エディタ（KdTextComponent の Font / Outline / Material）で調整した見た目がそのまま使われる。
//     見つからない間は KdTextComponent の自動割り当てフォントと既定の縁取りを使う
//   ・ポーズ画面には、得点倍率とその内訳（ステージ段階・実効のベース数/倍率・Random）を出す。厳しいほど上がり、Random はさらに上がる
//   ・日本語を表示するので、フォントに必要な文字（下の kRequiredChars）が入っている必要がある
//   ・軽量化：文字の作り直しは値や選択が変わったときだけ／表示切替は状態が変わったときだけ／
//     既存テキスト探索とシーン検索は間引く／設定画面を閉じている間は入力処理をしない
//==========================================================
namespace KdGameSettingsMenu
{
	namespace detail
	{
		constexpr const char* kPauseObjectName = "Pouse";
		constexpr const char* kTitleSceneKeyword = "Title";
		constexpr const char* kResultSceneKeyword = "Result";

		// 文字の見た目：赤い文字＋黒い縁取り
		const Math::Color kTextColor(1.0f, 0.12f, 0.1f, 1.0f);
		const Math::Color kOutlineColor(0.0f, 0.0f, 0.0f, 1.0f);
		constexpr float kOutlineWidth = 0.3f; // SDF の縁取りの太さ（0.0〜0.5）
		bool ret = false;
		// この画面で使う日本語の文字（フォントのアトラスに含めておくこと）
		//   設定音量ボクセルの出現ベース数倍率得点標準次壊したときから反映低いほど上がります上下選択左右変更閉じる難易度ステージ厳しいはさらに段階目
		constexpr const char* kRequiredChars = u8"設定音量ボクセルの出現ベース数倍率得点標準次壊したときから反映低いほど上がります上下選択左右変更閉じる難易度ステージ厳しいはさらに段階目";

		struct State
		{
			bool open = false;
			int selected = 0;

			std::string sceneKey;
			bool isTitle = false;
			KdGameObject* pauseObj = nullptr;
			int findTimer = 0;

			std::shared_ptr<KdGameObject> menuObj, hintObj;
			std::shared_ptr<KdTextComponent> menuText, hintText;
			std::string lastText;
			bool dirty = true;  // 文字を作り直す必要がある
			int  visState = -1; // 表示状態（0=非表示 1=設定画面 2=ヒントのみ、-1=未設定）

			bool styled = false; // 既存テキストの見た目を引き継ぎ済みか
			int styleTries = 0;
			int styleTimer = 0;

			int holdDir = 0;
			float holdTimer = 0.0f;
			float repeatTimer = 0.0f;
			std::chrono::steady_clock::time_point last{};
			bool hasLast = false;
		};

		inline State& S()
		{
			static State s;
			return s;
		}

		inline std::shared_ptr<KdGameObject> CreateText(const std::shared_ptr<KdScene>& scene, const char* name,
			float x, float y, float fontSize, const Math::Color& color, std::shared_ptr<KdTextComponent>& outText)
		{
			auto obj = std::make_shared<KdGameObject>();
			obj->Initialize(name);
			obj->SetSerializable(false);

			outText = obj->AddComponent<KdTextComponent>();
			outText->SetFontSize(fontSize);
			outText->SetColor(color);
			outText->SetOutline(kOutlineWidth, kOutlineColor);
			outText->SetText("");

			obj->GetTransform()->SetPosition(KdVector3(x, y, 0.0f));
			obj->SetParent(scene->GetRootObject(), true);
			obj->SetEnable(false);
			return obj;
		}

		inline void ResetObjects()
		{
			State& s = S();
			s.menuObj.reset();
			s.hintObj.reset();
			s.menuText.reset();
			s.hintText.reset();
			s.lastText.clear();
			s.styled = false;
			s.styleTries = 0;
			s.styleTimer = 0;
			s.dirty = true;
			s.visState = -1;
		}

		// シーン内の既存テキスト（スコアの "Num" を優先）から、フォント・マテリアル・縁取りの太さを引き継ぐ。
		// 色は赤・縁は黒に固定する。見つかったら true
		inline bool ApplyEditorStyle(const std::shared_ptr<KdScene>& scene)
		{
			State& s = S();
			if (!s.menuText || !s.hintText) return false;

			KdTextComponent* best = nullptr;
			for (auto&& obj : scene->GetCollectedObjects())
			{
				if (!obj) continue;
				const std::string name = obj->GetName();
				if (name.rfind("GameSettings", 0) == 0) continue; // 自分自身は除く

				auto tc = obj->GetComponent<KdTextComponent>();
				if (!tc || !tc->HasFont()) continue;

				if (name == "Num") { best = tc.get(); break; } // スコアの数字（赤＋縁取りで調整済み）を最優先
				if (!best) best = tc.get();
			}
			if (!best) return false;

			const float width = best->GetOutlineWidth() > 0.0f ? best->GetOutlineWidth() : kOutlineWidth;
			for (auto& text : { s.menuText, s.hintText })
			{
				text->CopyFontAndMaterialFrom(*best);
				text->SetColor(kTextColor);
				text->SetOutline(width, kOutlineColor);
			}
			s.lastText.clear(); // 次のフレームで文字を作り直す
			s.dirty = true;
			return true;
		}

		// 状態が変わったときだけ SetEnable を呼ぶ（毎フレーム呼ばない）
		inline void SetVisible(bool menu, bool hint)
		{
			State& s = S();
			const int state = menu ? 1 : (hint ? 2 : 0);
			if (state == s.visState) return;
			s.visState = state;
			if (s.menuObj) s.menuObj->SetEnable(menu);
			if (s.hintObj) s.hintObj->SetEnable(hint);
		}

		inline std::string Percent(float v)
		{
			char buf[32];
			std::snprintf(buf, sizeof(buf), "%d%%", (int)std::lround(v * 100.0f));
			return buf;
		}

		inline std::string BuildMenuText(bool isTitle, int selected)
		{
			KdGameSettings& g = KdGameSettings::Get();
			char buf[64];

			auto row = [&](int index, const char* label, const std::string& value) -> std::string
				{
					std::string line = (selected == index) ? "> " : "   ";
					line += label;
					line += "    ";
					line += "< " + value + " >";
					return line + "\n";
				};

			std::string t;
			t.reserve(384);
			t = u8"設定\n\n";
			t += row(0, u8"BGM音量", Percent(g.GetBgmVolume()));
			t += row(1, u8"SE音量", Percent(g.GetSeVolume()));

			if (!isTitle)
			{
				// ポーズ中（ゲーム中）：実際に掛かっている得点倍率と内訳。記号は日本語フォントに無くても出る ASCII の x を使う
				std::snprintf(buf, sizeof(buf), "x%.2f", g.GetScoreRate());
				t += u8"\n   得点倍率    " + std::string(buf) + "\n";
				t += u8"   ステージ " + std::to_string(g.GetStageStep() + 1) + u8"段階目   ";
				t += u8"ベース数 " + std::to_string(g.GetEffectiveDivideCount()) + u8"  倍率 " + std::to_string(g.GetEffectiveSubdivideLevel()) + "\n";
				std::snprintf(buf, sizeof(buf), "x%.2f\n", g.GetRandomScoreRate());
				t += "   Random " + std::string(buf);
				t += u8"   厳しいほど得点倍率が上がります（Randomはさらに上がります）\n";
			}

			if (isTitle && ret)
			{
				// 難易度（タイトル画面でのみ調整できる）
				std::string baseText = std::to_string(g.GetDivideCount());
				if (g.GetDivideCount() == KdGameSettings::kDefaultDivide) baseText += u8"（標準）";
				std::string levelText = std::to_string(g.GetSubdivideLevel());
				if (g.GetSubdivideLevel() == KdGameSettings::kDefaultLevel) levelText += u8"（標準）";

				t += row(2, u8"ボクセルの出現ベース数", baseText);
				t += row(3, u8"ボクセルの出現倍率", levelText);

				std::snprintf(buf, sizeof(buf), "x%.2f", g.GetScoreRate());
				t += u8"\n   得点倍率    " + std::string(buf) + "\n";
				t += u8"   ベース数・倍率が低いほど得点倍率が上がります\n";
				t += u8"   変更は次にボクセルを壊したときから反映されます\n";
			}

			t += u8"\n上下:選択   左右:変更   F2:閉じる";
			return t;
		}

		// dir=-1/+1 で選択中の項目を変更する
		inline void Change(int selected, int dir)
		{
			S().dirty = true;
			KdGameSettings& g = KdGameSettings::Get();
			switch (selected)
			{
			case 0:
				g.SetBgmVolume(std::round((g.GetBgmVolume() + dir * 0.05f) * 20.0f) / 20.0f); // 再生中の音にも KdAudioManager 経由で即反映
				break;
			case 1:
				g.SetSeVolume(std::round((g.GetSeVolume() + dir * 0.05f) * 20.0f) / 20.0f);
				break;
			case 2:
				g.SetDivideCount(g.GetDivideCount() + dir);
				break;
			case 3:
				g.SetSubdivideLevel(g.GetSubdivideLevel() + dir);
				break;
			default: break;
			}
		}
	}

	// 毎フレーム1回呼ぶ（KdFramework::Update）
	inline void Update()
	{
		using namespace detail;
		State& s = S();

		auto scene = KdFramework::GetInstance().GetScene();
		if (!scene) { SetVisible(false, false); return; }

		//-------------------------------------------------
		// シーンが変わったら、状態と生成済みの文字を作り直す
		//-------------------------------------------------
		const std::string& guid = scene->GetSceneGuid();
		if (guid != s.sceneKey)
		{
			s.sceneKey = guid;
			s.open = false;
			s.selected = 0;
			s.pauseObj = nullptr;
			s.findTimer = 0;
			ResetObjects();

			const std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
			s.isTitle = path.find(kTitleSceneKeyword) != std::string::npos;
		}

		//-------------------------------------------------
		// ポーズ中か（"Pouse" オブジェクトが有効か）
		//-------------------------------------------------
		if (!s.isTitle && --s.findTimer <= 0)
		{
			// Find はシーン全体を再帰検索するので重い。見つかるまでは30フレームごと、
			// 見つけた後は（破棄された場合に備えて）300フレームごとにだけ探し直す
			s.pauseObj = scene->Find(kPauseObjectName);
			s.findTimer = s.pauseObj ? 300 : 30;
		}
		const bool paused = !s.isTitle && s.pauseObj && s.pauseObj->IsEnable();

		if (!s.isTitle && !paused)
		{
			s.open = false;
			SetVisible(false, false);
			return;
		}

		//-------------------------------------------------
		// 文字オブジェクトの生成（初回だけ）
		//-------------------------------------------------
		if (!s.menuObj)
		{
			s.menuObj = CreateText(
				scene, "GameSettingsMenu",
				1400.0f, 200.0f, 30.0f,
				kTextColor, s.menuText);

			s.hintObj = CreateText(
				scene, "GameSettingsHint",
				1800.0f, 100.0f, 30.0f,
				kTextColor, s.hintText);
			if (s.hintText) s.hintText->SetText(u8"F2:設定");
			s.styled = false;
		}

		// エディタで調整した見た目（フォント・縁取り）を既存のテキストから引き継ぐ（見つかるまで10フレームごとに最大30回試す）
		// 全オブジェクトを走査するので、10フレームごとに最大30回だけ試す
		if (!s.styled && s.styleTries < 30 && --s.styleTimer <= 0)
		{
			s.styleTimer = 10;
			++s.styleTries;
			s.styled = ApplyEditorStyle(scene);
		}

		//-------------------------------------------------
		// 入力
		//-------------------------------------------------
		float dt = 0.0f;
		if (s.open) // 開いている間だけ時間を計る
		{
			const auto now = std::chrono::steady_clock::now();
			dt = s.hasLast ? std::chrono::duration<float>(now - s.last).count() : 0.0f;
			s.last = now;
			s.hasLast = true;
			dt = std::min(dt, 0.1f);
		}
		else
		{
			s.hasLast = false;
		}

		auto& input = KdInput::GetInstance();
		auto& tracker = input.GetKeyboardTracker();
		const auto& keys = input.GetKeyboardState();

		if (tracker.IsKeyPressed(DirectX::Keyboard::Keys::F2))
		{
			s.open = !s.open;
			s.holdDir = 0;
			s.dirty = true;
		}

		if (s.open)
		{
			const int itemCount = s.isTitle ? 4 : 2; // ポーズ中は音量だけ
			if (s.selected >= itemCount) s.selected = 0;

			if (tracker.IsKeyPressed(DirectX::Keyboard::Keys::Up)) { s.selected = (s.selected + itemCount - 1) % itemCount; s.dirty = true; }
			if (tracker.IsKeyPressed(DirectX::Keyboard::Keys::Down)) { s.selected = (s.selected + 1) % itemCount; s.dirty = true; }

			int dir = 0;
			if (tracker.IsKeyPressed(DirectX::Keyboard::Keys::Left))  dir = -1;
			if (tracker.IsKeyPressed(DirectX::Keyboard::Keys::Right)) dir = +1;

			if (dir != 0)
			{
				s.holdDir = dir;
				s.holdTimer = 0.0f;
				s.repeatTimer = 0.0f;
				Change(s.selected, dir);
			}
			else if (s.holdDir != 0)
			{
				const bool held = (s.holdDir < 0) ? keys.Left : keys.Right;
				if (!held)
				{
					s.holdDir = 0;
				}
				else
				{
					// 押しっぱなし：0.4秒後から 0.07秒ごとに連続変更
					s.holdTimer += dt;
					if (s.holdTimer > 0.4f)
					{
						s.repeatTimer += dt;
						while (s.repeatTimer >= 0.07f)
						{
							s.repeatTimer -= 0.07f;
							Change(s.selected, s.holdDir);
						}
					}
				}
			}

			// 値・選択・開閉が変わったときだけ文字を作り直す（毎フレーム作らない）
			if (s.dirty && s.menuText)
			{
				std::string text = BuildMenuText(s.isTitle, s.selected);
				if (text != s.lastText)
				{
					s.menuText->SetText(text);
					s.lastText = std::move(text);
				}
				s.dirty = false;
			}
		}

		SetVisible(s.open, !s.open);
	}
}