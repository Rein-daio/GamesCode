#include "KdFramework.h"
#include "GameScene.h"
#include "KdGameSettings.h"
#include "0_App/Scripts/System/StageScoreRate.h"
#include "Component/KdVoxelDebrisComponent.h"

#include <vector>
#include <memory>
#include <functional>
#include <string>

SetClassAssembly(GameScene, "Component/Script/System");

namespace
{
    const char* const kGameSceneFileName = "Game.scene";
    const char* const kMapObjectName = "Map";

    constexpr int kMaxExistingMapRemove = 16;

    const char* const kDebrisObjectName = "VoxelDebris";
}

int GameScene::s_selectedMapIndex = GameScene::kMapNotSelected;

//=========================================================
// ライフサイクルイベント
//=========================================================

void GameScene::Awake()
{
    KdComponent::Awake();
}

void GameScene::Start()
{
    KdComponent::Start();

    auto scene = KdFramework::GetInstance().GetScene();
    if (!scene) return;

    // シーンをまたいでGameSceneを維持
    auto owner = GetGameObject();

    if (owner)
    {
        scene->DontDestroyOnLoad(owner);
    }
}

void GameScene::Update()
{
    KdComponent::Update();

    // 自身が有効か確認
    auto owner = GetGameObject();

    if (!owner || owner->IsDestroy()) return;

    auto scene = KdFramework::GetInstance().GetScene();

    if (!scene) return;

    // 現在のシーンのルートを取得
    auto currentRoot = scene->GetRootObject();

    if (!currentRoot) return;

    // 前回保持したシーンを取得
    auto lastRoot = m_LastSceneRoot.lock();

    // 同じシーンなら処理をスキップ
    if (lastRoot == currentRoot)
    {
        return;
    }

    // 異なるシーンなら現在のシーンを保持
    m_LastSceneRoot = currentRoot;

    // シーン切り替え処理
    OnSceneChanged(GetCurrentSceneKind(*scene));
}

void GameScene::LateUpdate()
{
    KdComponent::LateUpdate();
}

//=========================================================
// 内部処理
//=========================================================

GameScene::SceneKind GameScene::GetCurrentSceneKind(
    const KdScene& scene) const
{
    const std::string& path =
        KdAssetManager::GetInstance().GetFilePathWithGuid(
            scene.GetSceneGuid());

    // Game.scene判定
    if (path.find(kGameSceneFileName) != std::string::npos)
    {
        return SceneKind::Game;
    }

    return SceneKind::Other;
}

void GameScene::OnSceneChanged(SceneKind kind)
{
    // 前のマップを破棄
    DestroyMap();

    // ステージ段階・Random倍率・ボクセル数の倍率は Game.scene でマップを選んだときだけ掛ける（他のシーンは元に戻す）
    KdGameSettings::Get().SetStageStep(0);
    KdGameSettings::Get().SetRandomScoreRate(1.0f);
    KdGameSettings::Get().SetVoxelTargetScale(1.0f);

    switch (kind)
    {
        /*
        case SceneKind::Tutorial:
        {
            SpawnMap(m_TutorialMapPrefab);
            break;
        }
        */

    case SceneKind::Game:
    {
        const bool isRandom = IsRandomSelection();
        const int index = PickGameMapIndex();

        if (index >= 0)
        {
            // 実際に選ばれたマップ（ランダムの場合も確定した番号）のステージ段階。
            // 段階が上がるごとにベース数・倍率が1ずつ下がり、破片が減って得点倍率が上がる。
            // Random はさらに得点が上がる代わりに、ボクセル数が減る。
            // ボクセル化はマップ生成時に目標数から大きさを決めるので、必ず SpawnMap より前に設定する
            KdGameSettings& settings = KdGameSettings::Get();
            settings.SetStageStep(StageScoreRate::StageStep(index));
            settings.SetRandomScoreRate(isRandom ? StageScoreRate::RandomBonus() : 1.0f);
            settings.SetVoxelTargetScale(isRandom ? StageScoreRate::kRandomVoxelScale : 1.0f);

            SpawnMap(m_MapPrefabs[static_cast<size_t>(index)]);
        }

        break;
    }

    default:
        break;
    }
}

bool GameScene::IsRandomSelection() const
{
    // PickGameMapIndex と同じ判定：有効な番号指定でなければランダム
    const int wanted = (s_selectedMapIndex != kMapNotSelected) ? s_selectedMapIndex : m_GameMapIndex;
    const bool specified =
        wanted >= 0 &&
        wanted < static_cast<int>(m_MapPrefabs.size()) &&
        m_MapPrefabs[static_cast<size_t>(wanted)].GetAsset();
    return !specified;
}

int GameScene::PickGameMapIndex() const
{
    // 有効なPrefabだけを候補にする
    std::vector<int> valid;

    for (size_t i = 0; i < m_MapPrefabs.size(); ++i)
    {
        if (m_MapPrefabs[i].GetAsset())
        {
            valid.push_back(static_cast<int>(i));
        }
    }

    if (valid.empty()) return -1;

    // プレイヤーの選択を優先し、未選択ならエディタ設定を使う（-1 や範囲外はランダム）
    const int wanted = (s_selectedMapIndex != kMapNotSelected) ? s_selectedMapIndex : m_GameMapIndex;

    // 番号指定が有効なら指定番号を使用
    if (wanted >= 0 &&
        wanted < static_cast<int>(m_MapPrefabs.size()) &&
        m_MapPrefabs[static_cast<size_t>(wanted)].GetAsset())
    {
        return wanted;
    }

    // それ以外はランダム
    return valid[
        static_cast<size_t>(
            KdRandom::GetInt(
                0,
                static_cast<int>(valid.size()) - 1
            )
            )
    ];
}

void GameScene::SpawnMap(const KdRefPrefab& prefab)
{
    auto prefabAsset = prefab.GetAsset();

    if (!prefabAsset) return;

    auto scene = KdFramework::GetInstance().GetScene();

    if (!scene) return;

    // 既に生成済みのマップがあれば生成しない
    if (auto spawned = m_MapObject.lock())
    {
        if (!spawned->IsDestroy()) return;
    }

    // 古いマップの破片を処分
    DisposeOldDebris();

    // 既存のMapを削除
    for (int i = 0; i < kMaxExistingMapRemove; ++i)
    {
        auto existing = scene->Find(kMapObjectName);

        if (!existing) break;

        existing->Destroy();
    }

    // Prefabからマップを生成
    auto mapObject = scene->Instatiate(prefabAsset->guid);

    if (!mapObject) return;

    // シリアライズ対象外にする
    mapObject->SetSerializable(false);

    // 生成したマップを保持
    m_MapObject = mapObject;
}

void GameScene::DisposeOldDebris()
{
    auto scene = KdFramework::GetInstance().GetScene();

    if (!scene) return;

    auto root = scene->GetRootObject();

    if (!root) return;

    // 有効な破片を収集
    std::vector<std::shared_ptr<KdVoxelDebrisComponent>> liveDebris;

    std::function<void(const std::shared_ptr<KdGameObject>&)> collect =
        [&](const std::shared_ptr<KdGameObject>& obj)
        {
            if (!obj || obj->IsDestroy()) return;

            if (obj->IsEnable() &&
                obj->GetName() == kDebrisObjectName)
            {
                if (auto debris =
                    obj->GetComponent<KdVoxelDebrisComponent>())
                {
                    liveDebris.push_back(debris);
                }

                return;
            }

            for (auto&& child : obj->GetChildren())
            {
                collect(child);
            }
        };

    collect(root);

    // 古い地形参照を破棄してプールへ戻す
    for (auto& debris : liveDebris)
    {
        debris->Recycle();
    }
}

void GameScene::DestroyMap()
{
    if (auto old = m_MapObject.lock())
    {
        old->Destroy();
    }

    m_MapObject.reset();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================

void GameScene::Editor_ImGui()
{
    KdComponent::Editor_ImGui();

    m_TutorialMapPrefab.Editor_ImGui(u8"Tutorial Map");

    ImGui::Separator();

    ImGui::Text(u8"Game Maps（この中から1つ選ぶ）");

    ImGui::InputInt(
        u8"Game Map Index (-1=ランダム)",
        &m_GameMapIndex
    );

    int removeIndex = -1;

    for (size_t i = 0; i < m_MapPrefabs.size(); ++i)
    {
        ImGui::PushID(static_cast<int>(i));

        m_MapPrefabs[i].Editor_ImGui(
            "Map Prefab " + std::to_string(i)
        );

        ImGui::SameLine();

        if (ImGui::SmallButton("X"))
        {
            removeIndex = static_cast<int>(i);
        }

        ImGui::PopID();
    }

    // 削除
    if (removeIndex >= 0)
    {
        m_MapPrefabs.erase(
            m_MapPrefabs.begin() + removeIndex
        );
    }

    // 追加
    if (ImGui::Button("Add Map"))
    {
        m_MapPrefabs.emplace_back();
    }
}

void GameScene::Deserialize(
    const nlohmann::json& jsonData)
{
    KdComponent::Deserialize(jsonData);

    m_TutorialMapPrefab.Deserialize(
        "TutorialMapPrefab",
        jsonData
    );

    m_GameMapIndex = jsonData.value(
        "GameMapIndex",
        -1
    );

    const size_t count = jsonData.value(
        "MapPrefabCount",
        static_cast<size_t>(0)
    );

    m_MapPrefabs.clear();

    m_MapPrefabs.resize(count);

    for (size_t i = 0; i < count; ++i)
    {
        m_MapPrefabs[i].Deserialize(
            "MapPrefab_" + std::to_string(i),
            jsonData
        );
    }
}

void GameScene::PostDeserialize()
{
    KdComponent::PostDeserialize();

    m_TutorialMapPrefab.Link();

    for (auto& prefab : m_MapPrefabs)
    {
        prefab.Link();
    }
}

void GameScene::Serialize(
    nlohmann::json& outJson) const
{
    KdComponent::Serialize(outJson);

    m_TutorialMapPrefab.Serialize(
        "TutorialMapPrefab",
        outJson
    );

    outJson["GameMapIndex"] = m_GameMapIndex;

    outJson["MapPrefabCount"] = m_MapPrefabs.size();

    for (size_t i = 0; i < m_MapPrefabs.size(); ++i)
    {
        m_MapPrefabs[i].Serialize(
            "MapPrefab_" + std::to_string(i),
            outJson
        );
    }
}