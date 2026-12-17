#include "KdTween.h"
#include "Editor/KdEditorData.h"

SetClassAssembly(KdTransformTween, "Component/Tween");
SetClassAssembly(KdColorTween, "Component/Tween");
SetClassAssembly(KdTweenController, "Component/Tween");

// KdEaseのプルダウンを表示するヘルパー関数
bool DrawEaseTypeCombo(const char* label, KdEase::EaseType& currentType)
{
	bool changed = false;
	const char* names[] = { "Linear", "InQuad", "OutQuad", "OutBack" };
	int currentItem = (int)currentType;

	if (ImGui::Combo(label, &currentItem, names, IM_ARRAYSIZE(names)))
	{
		currentType = (KdEase::EaseType)currentItem;
		changed = true;
	}
	return changed;
}


void KdTweenComponent::Update()
{
	KdComponent::Update();

	if(m_isPlaying == false){ return; }

	auto deltaTime = KdTime::GetInstance().GetDeltaTime();
	m_progress += deltaTime; // 時間更新
	if(m_progress >= m_lifespan)
	{
		if(m_loop == true)
		{
			m_progress -= m_lifespan;
		}
		else
		{
			m_isPlaying = false;
			m_progress = m_lifespan; // 最後の状態で待機
		}
	}
}

void KdTweenComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	// 再生
	if( ImGui::Button(u8"Play") )
	{
		Play();
	}

	// 一時停止
	ImGui::SameLine();
	if (ImGui::Button(u8"Pause"))
	{
		Pause();
	}

	// 停止
	ImGui::SameLine();
	if (ImGui::Button(u8"Stop"))
	{
		Stop();
	}

	// ループするかどうか
	ImGui::Checkbox("Loop", &m_loop);

	// 再生具合
	if(m_isPlaying == true)
	{
		// 編集できないシークバー
		float dummy = m_progress;
		ImGui::SliderFloat("Progress", &dummy, 0.0f, m_lifespan);
	}
	else
	{
		// シークバー
		ImGui::SliderFloat("Progress", &m_progress, 0.0f, m_lifespan);
	}

	ImGui::DragFloat("Lifespan", &m_lifespan, 0.01f, 0.0f, 100.0f);
}

void KdTweenComponent::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	if (jsonData.contains("Lifespan")) { m_lifespan = jsonData["Lifespan"]; }
	if (jsonData.contains("Loop")) { m_loop = jsonData["Loop"]; }
}

void KdTweenComponent::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	outJson["Lifespan"] = m_lifespan;
	outJson["Loop"] = m_loop;
}





void KdTransformTween::Awake()
{
	KdTweenComponent::Awake();
}

void KdTransformTween::Update()
{
	KdTweenComponent::Update();

	// 進行具合0-1
	float par = m_progress / m_lifespan;

	// 更新
	float p = KdEase::Calc(m_scaleEaseType, par);
	auto vLerpScale = KdVector3::Lerp(m_vStartScale, m_vEndScale, p);

	auto gameObject = GetGameObject();
	if(gameObject == nullptr){return;}

	auto trans = gameObject->GetTransform();
	if(trans == nullptr){return;}

	trans->SetLocalScale(vLerpScale);
}

void KdTransformTween::Editor_ImGui()
{
	KdTweenComponent::Editor_ImGui();

	if (ImGui::TreeNodeEx("Scale Tween", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat3("Start Scale", &m_vStartScale.x, 0.01f);
		ImGui::DragFloat3("End Scale", &m_vEndScale.x, 0.01f);
		ImGui::TreePop();
	}
	DrawEaseTypeCombo("EaseType", m_scaleEaseType);
}

void KdTransformTween::Deserialize(const nlohmann::json & jsonData)
{
	KdTweenComponent::Deserialize(jsonData);
	
	if (jsonData.contains("StartScale"))
	{
		auto arr = jsonData["StartScale"];
		m_vStartScale = { arr[0], arr[1], arr[2] };
	}
	if (jsonData.contains("EndScale"))
	{
		auto arr = jsonData["EndScale"];
		m_vEndScale = { arr[0], arr[1], arr[2] };
	}
	if (jsonData.contains("ScaleEaseType"))
	{
		m_scaleEaseType = (KdEase::EaseType)jsonData["ScaleEaseType"].get<int>();
	}
}

void KdTransformTween::Serialize(nlohmann::json & outJson) const
{
	KdTweenComponent::Serialize(outJson);
	
	outJson["StartScale"] = { m_vStartScale.x, m_vStartScale.y, m_vStartScale.z };
	outJson["EndScale"] = { m_vEndScale.x, m_vEndScale.y, m_vEndScale.z };
	outJson["ScaleEaseType"] = (int)m_scaleEaseType;
}

void KdColorTween::Awake()
{
	KdTweenComponent::Awake();
}

void KdColorTween::Start()
{
	KdTweenComponent::Start();

	// 自身のGameObjectから ITweenMaterialTarget を持つコンポーネントを探す
	if (auto gameObject = GetGameObject())
	{
		if (auto target = gameObject->GetComponent<ITweenMaterialTarget>())
		{
			auto materials = target->GetTweenMaterials();
			if (!materials.empty())
			{
				m_targetMaterial = materials[0]; // ひとまず0番目をターゲットにする
				m_targetValueName = target->GetBaseColorValueName();
				m_passIdx = target->GetUsePassIdx();
			}
		}
	}
}

void KdColorTween::Update()
{
	KdTweenComponent::Update();

	// 進行具合0-1
	float par = m_progress / m_lifespan;

	// 更新
	float p = KdEase::Calc(m_colorEaseType, par);
	m_currentColor = Math::Color::Lerp(m_startColor, m_endColor, p);

	// ターゲットマテリアルが有効ならシェーダーへ値を送る
	if (std::shared_ptr<KdMaterial> mat = m_targetMaterial.lock())
	{
		mat->SetValue(m_passIdx, m_targetValueName, m_currentColor);
	}
}

void KdColorTween::Editor_ImGui()
{
	KdTweenComponent::Editor_ImGui();

	if (ImGui::TreeNodeEx("Color Tween", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::ColorEdit4("Start Color", &m_startColor.x);
		ImGui::ColorEdit4("End Color", &m_endColor.x);
		ImGui::TreePop();
	}
	DrawEaseTypeCombo("EaseType", m_colorEaseType);

	ImGui::Spacing();
	if (ImGui::TreeNodeEx("Target Settings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		char buf[256];
		strcpy_s(buf, m_targetValueName.c_str());
		if (ImGui::InputText("Target Value Name", buf, sizeof(buf)))
		{
			m_targetValueName = buf;
		}
		ImGui::InputInt("Pass Index", &m_passIdx);
		ImGui::TreePop();
	}
}

void KdColorTween::Deserialize(const nlohmann::json & jsonData)
{
	KdTweenComponent::Deserialize(jsonData);
	
	if (jsonData.contains("StartColor"))
	{
		auto arr = jsonData["StartColor"];
		m_startColor = { arr[0], arr[1], arr[2], arr[3] };
	}
	if (jsonData.contains("EndColor"))
	{
		auto arr = jsonData["EndColor"];
		m_endColor = { arr[0], arr[1], arr[2], arr[3] };
	}
	if (jsonData.contains("ColorEaseType"))
	{
		m_colorEaseType = (KdEase::EaseType)jsonData["ColorEaseType"].get<int>();
	}
	if (jsonData.contains("TargetValueName"))
	{
		m_targetValueName = jsonData["TargetValueName"].get<std::string>();
	}
	if (jsonData.contains("PassIdx"))
	{
		m_passIdx = jsonData["PassIdx"].get<int>();
	}
}

void KdColorTween::Serialize(nlohmann::json & outJson) const
{
	KdTweenComponent::Serialize(outJson);
	
	outJson["StartColor"] = { m_startColor.x, m_startColor.y, m_startColor.z, m_startColor.w };
	outJson["EndColor"] = { m_endColor.x, m_endColor.y, m_endColor.z, m_endColor.w };
	outJson["ColorEaseType"] = (int)m_colorEaseType;
	outJson["TargetValueName"] = m_targetValueName;
	outJson["PassIdx"] = m_passIdx;
}

void KdTweenController::Start()
{
	if (m_playOnStart && !m_isEditorStarted)
	{
		PlayAll();
	}
}

void KdTweenController::Update()
{
	if (m_destroyOnEnd && !m_isEditorStarted)
	{
		if (auto go = GetGameObject())
		{
			std::vector<std::shared_ptr<KdTweenComponent>> tweens;
			if (m_includeChildren)
				go->GetComponentsInChildren<KdTweenComponent>(tweens);
			else
				go->GetComponents<KdTweenComponent>(tweens);

			bool allEnded = true;
			// 再生中のTweenが1つでもあるかチェック
			for (auto& t : tweens)
			{
				if (!t->IsEnd())
				{
					allEnded = false;
					break;
				}
			}

			if (allEnded && !tweens.empty())
			{
				go->Destroy();
			}
		}
	}
}

void KdTweenController::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	if (jsonData.contains("IncludeChildren"))
	{
		m_includeChildren = jsonData["IncludeChildren"].get<bool>();
	}
	if (jsonData.contains("PlayOnStart"))
	{
		m_playOnStart = jsonData["PlayOnStart"].get<bool>();
	}
	if (jsonData.contains("DestroyOnEnd"))
	{
		m_destroyOnEnd = jsonData["DestroyOnEnd"].get<bool>();
	}
}

void KdTweenController::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	outJson["IncludeChildren"] = m_includeChildren;
	outJson["PlayOnStart"] = m_playOnStart;
	outJson["DestroyOnEnd"] = m_destroyOnEnd;
}

void KdTweenController::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	ImGui::Text("Tween Controller");
	ImGui::Checkbox("Include Children", &m_includeChildren);
	ImGui::Checkbox("Play On Start", &m_playOnStart);
	ImGui::Checkbox("Destroy On End", &m_destroyOnEnd);

	if (ImGui::Button("Play All Tweens"))
	{
		m_isEditorStarted = true;
		PlayAll();
	}
	ImGui::SameLine();
	if (ImGui::Button("Pause All"))
	{
		PauseAll();
	}
	ImGui::SameLine();
	if (ImGui::Button("Stop All"))
	{
		StopAll();
	}
}

void KdTweenController::PlayAll()
{
	if (auto go = GetGameObject())
	{
		std::vector<std::shared_ptr<KdTweenComponent>> tweens;
		if (m_includeChildren)
			go->GetComponentsInChildren<KdTweenComponent>(tweens);
		else
			go->GetComponents<KdTweenComponent>(tweens);

		for (auto& t : tweens)
		{
			t->Play();
		}
	}
}

void KdTweenController::PauseAll()
{
	if (auto go = GetGameObject())
	{
		std::vector<std::shared_ptr<KdTweenComponent>> tweens;
		if (m_includeChildren)
			go->GetComponentsInChildren<KdTweenComponent>(tweens);
		else
			go->GetComponents<KdTweenComponent>(tweens);

		for (auto& t : tweens)
		{
			t->Pause();
		}
	}
}

void KdTweenController::StopAll()
{
	if (auto go = GetGameObject())
	{
		std::vector<std::shared_ptr<KdTweenComponent>> tweens;
		if (m_includeChildren)
			go->GetComponentsInChildren<KdTweenComponent>(tweens);
		else
			go->GetComponents<KdTweenComponent>(tweens);

		for (auto& t : tweens)
		{
			t->Stop();
		}
	}
}
