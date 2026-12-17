#include "KdFramework.h"
#include "Comment.h"

SetClassAssembly(Comment, "Component/Script/System");

namespace
{
	// 表示する操作説明コメント一覧
	const char* const kCommentList[] = {
	u8"WSADで移動",
	u8"マウスで視点移動",
	u8"左クリック長押しで吸収",
	u8"吸収するとサイズとエネルギー増加",
	u8"左クリックを離してレーザー発射",
	u8"レーザー発射中は無敵",
	u8"右クリックで爆撃",
	u8"連続破壊でコンボ倍率アップ",
	u8"戦車・戦闘機に注意",
	u8"敵と弾も吸収可能",
	u8"時間内に街を破壊しよう！"
	};

	const char* const kCommentObjectName = "Comment"; // コメントテキストを持つオブジェクト名
}

//=========================================================
// ライフサイクルイベント
//=========================================================
void Comment::Awake()
{
	KdComponent::Awake();
	GetGameObject()->StartInit();
}

void Comment::Start()
{
	KdComponent::Start();
	GetGameObject()->StartInit();

	auto scene = KdFramework::GetInstance().GetScene();
	if (!scene) return;

	// "Comment" オブジェクトから KdTextComponent を検索・取得
	auto textObject = scene->Find(kCommentObjectName);
	if (textObject)
	{
		m_text = textObject->GetComponent<KdTextComponent>();
	}

	m_comments.assign(std::begin(kCommentList), std::end(kCommentList));
	m_commentCount = static_cast<int>(m_comments.size());
	m_commentIndex = 0;
}

void Comment::Update()
{
	KdComponent::Update();

	auto text = m_text.lock();
	if (!text) return;

	const auto& keyboard = KdInput::GetInstance().GetKeyboardState();
	const float deltaTime = KdTime::GetInstance().GetDeltaTime();
	m_timer += deltaTime;

	// Enterキーで次のコメントへ進む（一定時間経過でも推進）
	if (keyboard.Enter|| m_timer >= m_autoAdvanceInterval)
	{
		if (!m_isKeyPressed)
		{
			m_timer = 0.0f;
			m_isKeyPressed = true;
			m_commentIndex += 1;
		}
	}

	// Backキーで前のコメントへ戻る
	if (keyboard.Back)
	{
		if (!m_isKeyPressed)
		{
			m_isKeyPressed = true;
			if (m_commentIndex > 0)
			{
				m_commentIndex -= 1;
			}
		}
	}
	//Spaceキーでコメントをスキップして終了する
	if (keyboard.Space)
	{
		if (!m_isKeyPressed)
		{
			m_isKeyPressed = true;
			m_commentIndex = m_commentCount; // コメントをスキップして終了
		}
	}

	if (!keyboard.Space && !keyboard.Enter && !keyboard.Back)
	{
		m_isKeyPressed = false;
	}

	// 2周目以降：ロード完了したらコメント表示を終了位置へ
	if (m_loopCount > 0)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		if (!scene) return;

		if (scene->CheckAllLoadObjectsInitialized())
		{
			m_commentIndex = m_commentCount;
			return;
		}
	}

	// 最後のコメントまで進んだ場合：ロード未完了なら最初から繰り返し、完了なら非表示にする
	if (m_commentIndex >= m_commentCount)
	{
		auto scene = KdFramework::GetInstance().GetScene();
		if (!scene) return;

		if (!scene->CheckAllLoadObjectsInitialized())
		{
			m_commentIndex = 0;
			m_loopCount++;
			return;
		}

		GetGameObject()->EndInit();
		GetGameObject()->SetEnable(false);
		return; // 範囲外アクセスを防止
	}

	text->SetText(m_comments[m_commentIndex]);
}

void Comment::LateUpdate()
{
	KdComponent::LateUpdate();
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void Comment::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
}

void Comment::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
}

void Comment::PostDeserialize()
{
}

void Comment::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
}
