#pragma once

#include "Component/KdScriptComponent.h"
#include <vector>
#include <memory>

/// <summary>
/// シーンごとに使うマップを切り替えるスクリプト
/// Tutorial.scene : 専用マップ
/// Game.scene     : 登録した複数のマップから1つを選択
/// シーンのルートオブジェクトを比較して切り替えを検知する
/// </summary>
class GameScene : public KdScriptComponent
{
public:
    GameScene() = default;
    ~GameScene() override = default;

    //=========================================================
    // ライフサイクルイベント
    //=========================================================
    void Awake() override;
    void Start() override;
    void Update() override;
    void LateUpdate() override;

    //=========================================================
    // エディタ・シリアライズ
    //=========================================================
    void Editor_ImGui() override;
    void Deserialize(const nlohmann::json& jsonData) override;
    void Serialize(nlohmann::json& outJson) const override;
    void PostDeserialize() override;

    //=========================================================
    // 公開API
    //=========================================================
    /// <summary>
    /// Game.sceneで使用するマップ番号を指定する
    /// -1の場合はランダム
    /// </summary>
    void SetGameMapIndex(int index)
    {
        m_GameMapIndex = index;
    }

    //=========================================================
    // タイトル画面などからのマップ選択（静的。シーンをまたいで保持）
    //=========================================================
    /// <summary>未選択を表す値（この場合はエディタ設定の m_GameMapIndex を使う）</summary>
    static constexpr int kMapNotSelected = -2;

    /// <summary>プレイヤーが選んだマップ番号。-1=ランダム、0以上=その番号</summary>
    static void SetSelectedMapIndex(int index) { s_selectedMapIndex = index; }
    static int  GetSelectedMapIndex() { return s_selectedMapIndex; }

private:
    //=========================================================
    // シーンの種類
    //=========================================================
    enum class SceneKind
    {
        Other,
        // Tutorial,
        Game,
    };

    //=========================================================
    // 内部処理
    //=========================================================
    SceneKind GetCurrentSceneKind(const KdScene& scene) const;

    void OnSceneChanged(SceneKind kind);

    int PickGameMapIndex() const;


    /// <summary>マップ選択が Random（番号指定なし・無効）か</summary>

    bool IsRandomSelection() const;

    void SpawnMap(const KdRefPrefab& prefab);

    void DestroyMap();

    void DisposeOldDebris();

private:
    //=========================================================
    // メンバ変数
    //=========================================================

    // Tutorial.scene用マップ
    KdRefPrefab m_TutorialMapPrefab;

    // Game.scene用マップ一覧
    std::vector<KdRefPrefab> m_MapPrefabs;

    // 使用するマップ番号（-1でランダム）
    int m_GameMapIndex = -1;

    // プレイヤーが選んだマップ番号（kMapNotSelected なら m_GameMapIndex を使う）
    static int s_selectedMapIndex;

    // 生成済みマップ
    std::weak_ptr<KdGameObject> m_MapObject;

    // 前回処理したシーンのルート
    std::weak_ptr<KdGameObject> m_LastSceneRoot;
};