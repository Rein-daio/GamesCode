#include "KdSpriteAnimation.h"
#include "../../KdFramework.h"
#include "../../../2_CoreSystem/Graphics/KdPolygon.h"
#include "imgui/imgui.h"

SetClassAssembly(KdSpriteAnimation, "Component/UI");

void KdSpriteAnimation::Awake()
{
	// 親クラスのAwakeでm_polygonが生成・初期化（画像全体UV）される
	KdSpriteImage::Awake();

	// その後、アニメーションの設定に合わせてUVを上書きする
	UpdateUV();
}

void KdSpriteAnimation::Update()
{
	KdSpriteImage::Update();

	if (m_isPlaying)
	{
		m_animTimer += KdTime::GetInstance().GetDeltaTime();

		if (m_animTimer >= m_animSpeed)
		{
			m_animTimer -= m_animSpeed;
			
			// パターンが設定されている場合はパターンに従って再生
			if (!m_animPattern.empty())
			{
				m_animCursor++;
				if (m_animCursor >= m_animPattern.size())
				{
					m_animCursor = 0; // ループ
				}
				SetFrame(m_animPattern[m_animCursor]);
			}
			else if (m_splitX > 1) // パターンがない場合は横方向に進むだけの簡易アニメーション
			{
				m_frameX++;
				// 端まで行ったらループ
				if (m_frameX >= m_splitX)
				{
					m_frameX = 0;
				}
				UpdateUV();
			}
		}
	}
}

void KdSpriteAnimation::SetAnimationPattern(const std::vector<int>& pattern)
{
	m_animPattern = pattern;
	m_animCursor = 0;
	m_animTimer = 0.0f;
	
	if (!m_animPattern.empty())
	{
		SetFrame(m_animPattern[m_animCursor]);
	}
}

void KdSpriteAnimation::SetSplit(int splitX, int splitY)
{
	if (splitX < 1) splitX = 1;
	if (splitY < 1) splitY = 1;

	m_splitX = splitX;
	m_splitY = splitY;
	
	UpdateUV();
}

void KdSpriteAnimation::SetFrame(int x, int y)
{
	if (x >= 0 && x < m_splitX) m_frameX = x;
	if (y >= 0 && y < m_splitY) m_frameY = y;
	UpdateUV();
}

void KdSpriteAnimation::SetFrame(int index)
{
	int x = index % m_splitX;
	int y = index / m_splitX;
	SetFrame(x, y);
}

void KdSpriteAnimation::ResetAnimation()
{
	m_frameX = 0;
	m_animTimer = 0.0f;
	UpdateUV();
}

void KdSpriteAnimation::UpdateUV()
{
	// Awake等でポリゴンが作られる前なら処理しない
	if (!m_polygon) return;

	float uvWidth  = 1.0f / m_splitX;
	float uvHeight = 1.0f / m_splitY;

	float minX = uvWidth * m_frameX;
	float minY = uvHeight * m_frameY;
	float maxX = uvWidth * (m_frameX + 1);
	float maxY = uvHeight * (m_frameY + 1);

	// 一度クリアして、UV座標を上書きした頂点を入れ直す
	m_polygon->Release();

	m_polygon->AddVertex({ -0.5f,  0.5f, 0.0f }, { minX, minY });
	m_polygon->AddVertex({  0.5f,  0.5f, 0.0f }, { maxX, minY });
	m_polygon->AddVertex({ -0.5f, -0.5f, 0.0f }, { minX, maxY });
	m_polygon->AddVertex({  0.5f, -0.5f, 0.0f }, { maxX, maxY });
}

void KdSpriteAnimation::Editor_ImGui()
{
	KdSpriteImage::Editor_ImGui();

	if (ImGui::TreeNodeEx("Animation Settings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		int split[2] = { m_splitX, m_splitY };
		if (ImGui::DragInt2("Split (X,Y)", split, 1, 1, 64))
		{
			SetSplit(split[0], split[1]);
		}

		int frame[2] = { m_frameX, m_frameY };
		if (ImGui::DragInt2("Current Frame", frame, 1, 0, 64))
		{
			SetFrame(frame[0], frame[1]);
		}
		
		ImGui::Checkbox("Is Playing", &m_isPlaying);
		ImGui::DragFloat("Anim Speed", &m_animSpeed, 0.01f, 0.01f, 5.0f);

		ImGui::TreePop();
	}
}

void KdSpriteAnimation::Deserialize(const nlohmann::json& jsonObj)
{
	KdSpriteImage::Deserialize(jsonObj);

	if (jsonObj.contains("SplitX")) { m_splitX = jsonObj["SplitX"]; }
	if (jsonObj.contains("SplitY")) { m_splitY = jsonObj["SplitY"]; }
	if (jsonObj.contains("FrameX")) { m_frameX = jsonObj["FrameX"]; }
	if (jsonObj.contains("FrameY")) { m_frameY = jsonObj["FrameY"]; }
	if (jsonObj.contains("IsPlaying")) { m_isPlaying = jsonObj["IsPlaying"]; }
	if (jsonObj.contains("AnimSpeed")) { m_animSpeed = jsonObj["AnimSpeed"]; }
	if (jsonObj.contains("AnimPattern")) { m_animPattern = jsonObj["AnimPattern"].get<std::vector<int>>(); }

	UpdateUV();
}

void KdSpriteAnimation::Serialize(nlohmann::json& outJson) const
{
	KdSpriteImage::Serialize(outJson);

	outJson["SplitX"] = m_splitX;
	outJson["SplitY"] = m_splitY;
	outJson["FrameX"] = m_frameX;
	outJson["FrameY"] = m_frameY;
	outJson["IsPlaying"] = m_isPlaying;
	outJson["AnimSpeed"] = m_animSpeed;
	outJson["AnimPattern"] = m_animPattern;
}
