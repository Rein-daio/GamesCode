#pragma once

#include "KdComponent.h"
#include "../../2_CoreSystem/nlohmann/KdJsonUtility.h"
#include "../../2_CoreSystem/Graphics/KdAnimationData.h"
#include "../../2_CoreSystem/Graphics/KdMeshLoader.h"
#include "../../2_CoreSystem/Math/KdMath.h"
#include "../../2_CoreSystem/KdObject.h"

#include <memory>
#include <vector>
#include <string>
#include <functional>
#include <map>

// 前方宣言
class KdModelRendererComponent;

//=========================================================
// アニメーションデータ保持クラス
// KdResourceManagerで一括管理するためにKdObjectを継承
//=========================================================
class KdAnimation : public KdObject
{
public:
	KdAnimation() = default;
	virtual ~KdAnimation() = default;

	/// <summary>
	/// アニメーションファイルの読み込み
	/// </summary>
	/// <param name="filename">ファイルパス</param>
	/// <returns>読み込み成功判定</returns>
	bool Load(const std::string& filename)
	{
		return m_data.Load(filename);
	}

	// ゲッター
	const KdAnimationData& GetData() const { return m_data; }
	KdAnimationData& GetData() { return m_data; }

private:
	KdAnimationData m_data;
};

//=========================================================
// アニメーション管理コンポーネント
// モデルへのアニメーション適用、再生・停止・合成などを管理する
//=========================================================
class KdAnimationComponent : public KdComponent
{
public:
	//=========================================================
	// 構造体定義
	//=========================================================
	/// <summary>
	/// 実行時の個々のアニメーション再生状態データ
	/// </summary>
	struct RuntimeAnimationData
	{
		std::function<void()>                   OnEndCallback = nullptr; // 終了時コールバック関数
		std::map<double, std::function<void()>> callbacks;               // 指定時間発生コールバック関数群
		std::string                             AnimationGuid = "";      // アセットのGUID
		std::shared_ptr<KdAnimation>            AnimationAsset = nullptr;// アニメーションアセット参照
		double                                  ProgressTime = 0.0;      // 現在の進行時間（秒）

		bool isEnable = false;  // 合成対象フラグ
		bool isPlaying = false; // 更新・再生中フラグ
		bool isStart = false;   // 開始済みフラグ
		bool isEnded = false;   // 終了済みフラグ
		bool isLoop = false;    // ループ再生フラグ

		float speed = 1.0f;     // 再生速度倍率

		std::vector<KdTransform> InterpolatedTransform; // 補完済み変換行列配列

		/// <summary>
		/// 単一のアニメーション状態を更新する
		/// </summary>
		/// <param name="modelComp">対象のモデルコンポーネント</param>
		/// <returns>アニメーションが終了した瞬間か</returns>
		bool UpdateAnimation(std::shared_ptr<KdModelRendererComponent> modelComp);
	};

	//=========================================================
	// コンストラクタ / デストラクタ
	//=========================================================
	KdAnimationComponent() = default;
	~KdAnimationComponent() override = default;

	//=========================================================
	// ライフサイクルイベント
	//=========================================================
	void Awake() override;
	void Update() override;
	void Draw() {};

	//=========================================================
	// アニメーション制御・再生関数
	//=========================================================
	/// <summary>
	/// モデルデータからの自動アニメーション読み込み
	/// </summary>
	void Load();

	/// <summary>
	/// アニメーションを再生する
	/// </summary>
	/// <param name="name">アニメーション名</param>
	/// <param name="isLoop">ループさせるか</param>
	void Play(const std::string& name, bool isLoop = false);

	/// <summary>
	/// アニメーションの再生を停止する
	/// </summary>
	void Stop(const std::string& name = "none");

	/// <summary>
	/// アニメーションの再生を一時停止する
	/// </summary>
	void Pause(const std::string& name = "none");
	
	/// <summary>
	/// 一時停止中のアニメーションを再開する
	/// </summary>
	void Resume(const std::string& name = "none");

	/// <summary>
	/// 再生終了時のコールバック関数を設定
	/// </summary>
	/// <param name="callback">呼び出す関数</param>
	/// <param name="name">対象アニメーション名</param>
	void SetEndCallback(std::function<void()> callback, const std::string& name);

	//=========================================================
	// 状態判定関数
	//=========================================================
	/// <summary>
	/// 指定したアニメーションが再生中かどうか
	/// </summary>
	bool IsPlaying(const std::string& name) const;

	/// <summary>
	/// 指定したアニメーションが開始済みかどうか
	/// </summary>
	bool IsStarted(const std::string& name) const;

	/// <summary>
	/// 指定したアニメーションが終了したかどうか
	/// </summary>
	bool IsEnded(const std::string& name) const;

	/// <summary>
	/// アニメーションが有効化（合成対象）されているか
	/// </summary>
	bool IsAnimEnable(const std::string& name) const;

	/// <summary>
	/// モデルコンポーネントが設定済みか
	/// </summary>
	bool IsModelComponentSet() const { return !m_modelComponent.expired(); }

	//=========================================================
	// 設定・ゲッター / セッター
	//=========================================================
	/// <summary>
	/// 対象となるモデルコンポーネントを設定
	/// </summary>
	void SetModelComponent(std::shared_ptr<KdModelRendererComponent> modelComp);

	void SetPositionScale(float scale) { m_positionScale = scale; }
	float GetPositionScale() const { return m_positionScale; }

	float GetProgressRatio(const std::string& name) const;
	void SetSpeed(const std::string& name, float speed);
	//=========================================================
	// エディタ・シリアライズ
	//=========================================================
	void Editor_ImGui() override;
	void Deserialize(const nlohmann::json& jsonData) override;
	void Serialize(nlohmann::json& outJson) const override;

private:
	//=========================================================
	// 内部補助関数
	//=========================================================
	/// <summary>
	/// ファイルパスからアニメーションデータを追加登録
	/// </summary>
	bool AddAnimation(const std::string& filepath);

private:
	//=========================================================
	// メンバー変数
	//=========================================================
	std::weak_ptr<KdModelRendererComponent>   m_modelComponent;      // アニメーション適用対象のモデルコンポーネント
	std::vector<RuntimeAnimationData>         m_runtimeDatas;        // 管理中の再生用データ一覧
	RuntimeAnimationData                      m_playingData;         // 現在再生中のメインデータ
	std::shared_ptr<std::vector<KdTransform>> m_calculatedTransform; // 有効アニメーション合成結果
	double                                    m_progressTime = 0.0;  // 進行時間
	float                                     m_positionScale = 1.0f;// 位置計算のスケール係数
};