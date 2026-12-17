#include "KdFramework.h"
#include "ObjNum.h"
#include "Score.h"
#include "Time.h"
#include "0_App/Scripts/Character/Fighteraircraft.h"
#include "0_App/Scripts/Character/Tank.h"
#include "0_App/Scripts/System/MapSystem.h"
#include "Component/KdBreakableComponent.h"
#include "Component/UI/KdTextComponent.h"
#include <algorithm>
#include <climits>
#include <cmath>

SetClassAssembly(ObjNum, "Component/Script/UI");

namespace
{
	//=========================================================
	// ボクセル残数・スコア
	//=========================================================
	constexpr float kInitTimeoutDecayScale = 10.0f;      // 待機タイムアウトの減算倍率（deltaTimeに掛ける）
	constexpr float kPercentScale = 100.0f;              // 割合→パーセント変換
	constexpr int   kDebugSkipScore = 10000000;          // デバッグ即時遷移時に加算するスコア
	constexpr int   kAllBreakBonusScore = 1000000;      // 全破壊時のクリアボーナス
	constexpr float kTimeBonusPerSecond = 100000.0f;    // 残り時間1秒あたりのボーナス

	//=========================================================
	// 敵スポーン共通
	//=========================================================
	constexpr size_t kMaxEnemyCount = 10;                // 同時に存在できる敵の最大数
	constexpr float  kFullRemainPercent = 100.0f;        // この残存率以上ではスポーンしない（未破壊）
	constexpr float  kEnemySpawnScale = 3.0f;            // スポーン時の敵スケール

	//=========================================================
	// 戦車スポーン
	//=========================================================
	constexpr float kTankMinSpawnGap = 30.0f;            // 他の敵との最小スポーン間隔
	constexpr float kGroundEnemyHeightRange = 20.0f;     // 路面からこの高さ未満の敵を「地上の敵」とみなす
	constexpr int   kTankSpawnMaxTries = 8;              // 空き地点を探す最大試行回数

	//=========================================================
	// 戦闘機スポーン
	//=========================================================
	constexpr float kFighterSpawnHeight = 200.0f;        // 戦闘機の固定スポーン高度

	//=========================================================
	// 名前・サウンド
	//=========================================================
	const char* const kTankRoadPointPattern = "TankPoint";
	const char* const kGameStartSoundName = "GameBGM";
	const char* const kGameSetSoundName = "GameSet";

	using EnemyList = std::vector<std::weak_ptr<KdGameObject>>;

	//=========================================================
	// ヘルパー（メンバに触らないものはここにまとめる）
	//=========================================================

	// 破棄済みの敵を管理リストから除去する
	void PruneExpiredEnemies(EnemyList& enemies)
	{
		enemies.erase(
			std::remove_if(enemies.begin(), enemies.end(),
				[](const std::weak_ptr<KdGameObject>& enemy) { return enemy.expired(); }),
			enemies.end());
	}

	// Breakable が付いているマップオブジェクトから MapSystem を取得する
	std::shared_ptr<MapSystem> ResolveMapSystem(const std::shared_ptr<KdBreakableComponent>& breakable)
	{
		if (!breakable) return nullptr;

		auto mapObject = breakable->GetGameObject();
		if (!mapObject) return nullptr;

		return mapObject->GetComponent<MapSystem>();
	}

	// 参照先オブジェクトの Score コンポーネントにスコアを加算する（無ければ何もしない）
	void AddScore(KdRefGameObject& scoreRef, int amount)
	{
		auto scoreObject = scoreRef.GetGameObject();
		if (!scoreObject) return;

		if (auto score = scoreObject->GetComponent<Score>())
		{
			score->SetScoreNum(amount);
		}
	}

	// 参照先オブジェクトの Time コンポーネントを取得する（無ければ nullptr）
	std::shared_ptr<Time> FindTime(KdRefGameObject& timeRef)
	{
		auto timeObject = timeRef.GetGameObject();
		return timeObject ? timeObject->GetComponent<Time>() : nullptr;
	}

	// 敵の初期配置（位置・スケール）
	void PlaceEnemy(const std::shared_ptr<KdGameObject>& enemy, const KdVector3& position)
	{
		if (auto transform = enemy->GetTransform())
		{
			transform->SetPosition(position);
			transform->SetScale({ kEnemySpawnScale, kEnemySpawnScale, kEnemySpawnScale });
		}
	}

	// 他の地上の敵と重ならない経路ノードをランダムに選ぶ。見つからなければ false
	template<typename Points>
	bool FindFreeRoadPoint(const Points& roadPoints, float roadY, const EnemyList& enemies, KdVector3& outPosition)
	{
		// 地上にいる敵（路面付近）の位置だけを先に集める。空を飛ぶ Fighter は対象外
		std::vector<std::pair<float, float>> groundEnemies;
		for (const auto& weakEnemy : enemies)
		{
			auto enemy = weakEnemy.lock();
			if (!enemy) continue;

			auto enemyTransform = enemy->GetTransform();
			if (!enemyTransform) continue;

			const auto pos = enemyTransform->GetPosition();
			if (std::abs(pos.y - roadY) < kGroundEnemyHeightRange)
			{
				groundEnemies.emplace_back(pos.x, pos.z);
			}
		}

		const int pointCount = static_cast<int>(roadPoints.size());
		for (int tryCount = 0; tryCount < kTankSpawnMaxTries; ++tryCount)
		{
			const auto& point = roadPoints[KdRandom::GetInt(0, pointCount - 1)];

			const bool isBlocked = std::any_of(groundEnemies.begin(), groundEnemies.end(),
				[&](const std::pair<float, float>& e)
				{
					const float dx = e.first - point.x;
					const float dz = e.second - point.z;
					return dx * dx + dz * dz < kTankMinSpawnGap * kTankMinSpawnGap;
				});

			if (!isBlocked)
			{
				outPosition = { point.x, roadY, point.z };
				return true;
			}
		}
		return false;
	}
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void ObjNum::Awake()
{
	KdComponent::Awake();
}

void ObjNum::Start()
{
	KdComponent::Start();

	RefreshMap();

	// 自身のTextComponentを取得
	if (auto owner = GetGameObject())
	{
		m_text = owner->GetComponent<KdTextComponent>();
	}

	m_isAllBreak = false;
	m_isInitialized = false;
	m_isResultReserved = false;
}

void ObjNum::Update()
{
	KdComponent::Update();
	RefreshMap();
	if (m_spawnTimer > 0.0f)
	{
		m_spawnTimer -= KdTime::GetInstance().GetDeltaTime();
	}
}

void ObjNum::HeavyUpdate()
{
	KdComponent::HeavyUpdate();

	UpdateVoxelScore(); 
	SpawnEnemy();
}

void ObjNum::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// ボクセル残数・リザルト遷移
//=========================================================
void ObjNum::UpdateVoxelScore()
{
	// リザルト遷移を予約したら、以降は何もしない（二重予約・スコアの重複加算を防ぐ）
	if (m_isResultReserved) return;

	// デバッグ用ショートカット（Mキーで即時リザルト遷移）
	if (KdInput::GetInstance().GetKeyboardState().M && m_resultTransitionEnabled)
	{
		DebugSkipToResult();
		return;
	}

	auto breakable = m_breakable.lock();
	auto text = m_text.lock();
	if (!breakable || !text) return;

	// ボクセル生成完了の待機処理
	if (!m_isInitialized)
	{
		if (breakable->GetCurrentVoxelCount() > 0)
		{
			m_isInitialized = true;
			auto sound = m_sound.GetRefComponent();
			if (sound && !sound->IsPlaying(kGameStartSoundName))
			{
				sound->Play(kGameStartSoundName, true);
			}
		}
		else
		{
			// 一定時間待ってもボクセルが生成されなければ、待たずに進める
			m_initTimeout -= KdTime::GetInstance().GetDeltaTime() * kInitTimeoutDecayScale;
			if (m_initTimeout <= 0.0f)
			{
				m_isInitialized = true;
			}
			return;
		}
	}

	m_maxCount = static_cast<int>(breakable->GetMaxVoxelCount());
	m_currentCount = static_cast<int>(breakable->GetCurrentVoxelCount());

	// 全破壊済み：時間が残っているときだけクリア扱いでリザルトへ。
	// タイムアップ後の全破壊（自爆演出）は Time 側がリザルト遷移を行うので、ここでは何もしない
	if (m_isAllBreak)
	{
		auto time = FindTime(m_timeObject);
		time-> SetPaused(true);
		const bool isTimeUp = time && time->GetTimeNum() <= 0.0f;
		if (m_resultTransitionEnabled && !isTimeUp)
		{
			TransitionToResultOnAllBreak();
		}
		return;
	}

	// 残存率と破壊率（残りが少しでもあれば 100% にしない）
	m_remainRatePercent = (m_maxCount > 0)
		? (static_cast<float>(m_currentCount) / static_cast<float>(m_maxCount) * kPercentScale)
		: 0.0f;
	const int destroyedPercent = static_cast<int>(kPercentScale - m_remainRatePercent);

	// 完結判定（全ボクセル破壊）
	if (m_maxCount > 0 && m_currentCount == 0)
	{
		m_isAllBreak = true;
	}

	text->SetText("Target Delete: " + std::to_string(destroyedPercent) + "%");
}

void ObjNum::DebugSkipToResult()
{
	auto resultScene = m_resultScene.GetAsset();
	if (!resultScene) return;

	AddScore(m_scoreObject, kDebugSkipScore);

	m_isResultReserved = true;
	KdFramework::GetInstance().SceneTransitionReservation(resultScene->guid.c_str());
}

void ObjNum::TransitionToResultOnAllBreak()
{
	auto resultScene = m_resultScene.GetAsset();
	if (!resultScene) return;

	if (auto sound = m_sound.GetRefComponent())
	{
		if (!sound->IsPlaying(kGameSetSoundName))
		{
			sound->Play(kGameSetSoundName);
		}
	}

	// 残り時間ボーナス + 全破壊ボーナス（int の上限を超えないようにする）
	const auto time = FindTime(m_timeObject);
	const double remainingTime = time ? time->GetTimeNum() : 0.0;
	const double bonus = remainingTime * kTimeBonusPerSecond + kAllBreakBonusScore;
	AddScore(m_scoreObject, static_cast<int>(std::min(bonus, static_cast<double>(INT_MAX))));

	m_isResultReserved = true;
	KdFramework::GetInstance().SceneTransitionReservation(resultScene->guid.c_str());
}

//=========================================================
// 敵スポーン
//=========================================================
void ObjNum::SpawnEnemy()
{
	PruneExpiredEnemies(m_enemies);

	if (!m_enemySpawnEnabled) return;
	if (m_spawnTimer > 0.0f) return;
	if (m_remainRatePercent >= kFullRemainPercent) return;
	if (m_enemies.size() >= kMaxEnemyCount) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	auto mapSystem = ResolveMapSystem(m_breakable.lock());
	if (!mapSystem) return;

	// 1/2 で戦車（プレハブがあるとき）、それ以外は戦闘機
	const bool pickTank = (KdRandom::GetInt(0, 1) == 0) && m_tankPrefab.GetAsset();
	if (pickTank)
	{
		SpawnTank(scene, mapSystem);
	}
	else
	{
		SpawnFighter(scene, mapSystem->GetMapBounds());
	}
}

bool ObjNum::SpawnTutorialEnemy()
{
	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return false;

	auto mapSystem = ResolveMapSystem(m_breakable.lock());
	if (!mapSystem) return false;

	return SpawnTank(scene, mapSystem);
}

int ObjNum::GetAliveEnemyCount()
{
	PruneExpiredEnemies(m_enemies);
	return static_cast<int>(m_enemies.size());
}

bool ObjNum::SpawnTank(const std::shared_ptr<KdScene>& scene, const std::shared_ptr<MapSystem>& mapSystem)
{
	auto prefabAsset = m_tankPrefab.GetAsset();
	if (!prefabAsset) return false;

	// 道路（マップの TankPoint ノードを結ぶ周回路）の上にスポーンする
	// マップの準備ができていない間は何もせず、次の機会にまた試す
	const auto roadPoints = mapSystem->FindPointsByNamePatternSorted(kTankRoadPointPattern);
	if (roadPoints.empty()) return false;

	const float roadY = mapSystem->HasRoad() ? mapSystem->GetRoadHeight() : roadPoints[0].y;

	KdVector3 spawnPosition;
	if (!FindFreeRoadPoint(roadPoints, roadY, m_enemies, spawnPosition)) return false; // 空き地点なし（次の機会にまた試す）

	auto enemy = scene->Instatiate(prefabAsset->guid);
	if (!enemy) return false;

	enemy->SetSerializable(false);
	PlaceEnemy(enemy, spawnPosition);

	m_enemies.push_back(enemy);
	m_spawnTimer = m_spawnInterval;
	return true;
}

void ObjNum::SpawnFighter(const std::shared_ptr<KdScene>& scene, const DirectX::BoundingBox& mapBounds)
{
	auto prefabAsset = m_fighterPrefab.GetAsset();
	if (!prefabAsset) return;

	// マップ範囲内のランダムな位置、固定の高さ
	const KdVector3 spawnPosition = {
		KdRandom::GetFloat(mapBounds.Center.x - mapBounds.Extents.x, mapBounds.Center.x + mapBounds.Extents.x),
		kFighterSpawnHeight,
		KdRandom::GetFloat(mapBounds.Center.z - mapBounds.Extents.z, mapBounds.Center.z + mapBounds.Extents.z)
	};

	auto enemy = scene->Instatiate(prefabAsset->guid);
	if (!enemy) return;

	enemy->SetSerializable(false);
	if (auto fighter = enemy->GetComponent<Fighteraircraft>())
	{
		fighter->SetRand();
	}
	PlaceEnemy(enemy, spawnPosition);

	m_enemies.push_back(enemy);
	m_spawnTimer = m_spawnInterval;
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void ObjNum::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	m_resultScene.Editor_ImGui(u8"リザルト画面");
	m_scoreObject.Editor_ImGui(u8"スコア");
	m_timeObject.Editor_ImGui(u8"タイム");
	m_fighterPrefab.Editor_ImGui("Fighteraircraft Prefab");
	m_tankPrefab.Editor_ImGui("Tank Prefab");
	m_sound.Editor_ImGui("Sound");
}

void ObjNum::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	if (jsonData.contains("ResultScene"))     m_resultScene.Deserialize("ResultScene", jsonData);
	if (jsonData.contains("Score"))           m_scoreObject.Deserialize("Score", jsonData);
	if (jsonData.contains("Time"))            m_timeObject.Deserialize("Time", jsonData);
	if (jsonData.contains("Fighteraircraft")) m_fighterPrefab.Deserialize("Fighteraircraft", jsonData);
	if (jsonData.contains("Tank"))            m_tankPrefab.Deserialize("Tank", jsonData);
	if (jsonData.contains("m_Sound"))         m_sound.Deserialize("m_Sound", jsonData);
}

void ObjNum::PostDeserialize()
{
	m_resultScene.Link();
	m_scoreObject.Link();
	m_timeObject.Link();
	m_fighterPrefab.Link();
	m_tankPrefab.Link();
	m_sound.Link();
}

void ObjNum::RefreshMap()
{
	// 今の Map がまだ有効なら何もしない
	if (auto current = m_breakable.lock())
	{
		auto owner = current->GetGameObject();
		if (owner && !owner->IsDestroy()) return;
	}

	// Map が無い間は、0.5秒に1回だけ探す（Find は全オブジェクトを走査するため）
	m_refreshMapTimer -= KdTime::GetInstance().GetDeltaTime();
	if (m_refreshMapTimer > 0.0f) return;
	m_refreshMapTimer = 0.5f;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// KdScene::Find は、破棄予約済みのオブジェクトを返さない
	if (auto mapObject = scene->Find("Map"))
	{
		auto breakable = mapObject->GetComponent<KdBreakableComponent>();
		if (breakable)
		{
			m_breakable = breakable;
			m_isInitialized = false;   // 新しい Map のボクセル生成を待ち直す
			m_initTimeout = kInitTimeoutDecayScale; // ※ 既存のタイムアウト初期値に合わせてください
		}
	}
}

void ObjNum::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	m_resultScene.Serialize("ResultScene", outJson);
	m_scoreObject.Serialize("Score", outJson);
	m_timeObject.Serialize("Time", outJson);
	m_fighterPrefab.Serialize("Fighteraircraft", outJson);
	m_tankPrefab.Serialize("Tank", outJson);
	m_sound.Serialize("m_Sound", outJson);
}