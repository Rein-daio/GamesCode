#include "KdFramework.h"
#include "Score.h"
#include "Component/UI/KdTextComponent.h"

SetClassAssembly(Score, "Component/Script/UI");

namespace
{
	constexpr int64_t kMaxScore = 999999999; // 表示・保持するスコアの上限

	// シーン別のスコア表示位置
	const KdVector3 kResultScenePosition  = { 950.0f, 450.0f, 0.0f }; // Resultシーン（画面中央付近）
	const KdVector3 kDefaultScenePosition = { 200.0f, 0.0f, 0.0f };   // 通常シーン

	const char* const kScoreTextObjectName = "Num";          // スコアテキストを持つオブジェクト名
	const char* const kScoreRootObjectName = "Score";        // スコアのルートオブジェクト名
	const char* const kResultSceneFileName = "Result.scene"; // Resultシーンのファイル名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Score::Awake()
{
	KdComponent::Awake();
}

void Score::Start()
{
	KdComponent::Start();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// 自身の名前が "Num" であればテキストコンポーネントを取得
	if (auto owner = GetGameObject())
	{
		if (owner->GetName() == kScoreTextObjectName)
		{
			m_text = owner->GetComponent<KdTextComponent>();
		}
	}

	// 親オブジェクトが "Score" であればシーン遷移時に破棄されないよう登録
	if (auto parent = GetGameObject()->GetParent())
	{
		m_scoreRoot = parent;
		if (parent->GetName() == kScoreRootObjectName)
		{
			scene->DontDestroyOnLoad(parent);
		}
	}
}

void Score::Update()
{
	KdComponent::Update();

	auto text = m_text.lock();
	if (!text) return;

	if (m_scoreNum > kMaxScore)
	{
		m_scoreNum = kMaxScore;
	}
	if (m_scoreNum < -kMaxScore)
	{
		m_scoreNum = -kMaxScore;
	}

	/*if (m_scoreNum <0)
	{
		m_scoreNum = 0;
	}*/
	text->SetText(std::to_string(m_scoreNum));
}

void Score::LateUpdate()
{
	KdComponent::LateUpdate();
	UpdatePositionByScene();
}

//=========================================================
// 内部処理
//=========================================================
void Score::UpdatePositionByScene()
{
	auto root = m_scoreRoot.lock();
	if (!root) return;

	auto transform = root->GetTransform();
	if (!transform) return;

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	const std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(scene->GetSceneGuid());

	// Result シーンなら画面中央、通常シーンならデフォルト位置に配置
	if (path.find(kResultSceneFileName) != std::string::npos)
	{
		transform->SetPosition(kResultScenePosition);
	}
	else
	{
		transform->SetPosition(kDefaultScenePosition);
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Score::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	ImGui::Text(u8"現在のスコア: %lld", m_scoreNum);
	ImGui::DragFloat(u8"コンボ倍率", &m_comboMultiplier, 0.01f, 1.0f, 10.0f);
}

void Score::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	/*if (jsonData.contains("ScoreNum"))
	{
		m_scoreNum = jsonData["ScoreNum"].get<int64_t>();
	}*/
}

void Score::PostDeserialize()
{
}

void Score::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	//outJson["ScoreNum"] = m_scoreNum;
}
