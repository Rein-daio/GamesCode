
#include "KdAnimationComponent.h"
#include "KdModelRendererComponent.h"

#include "KdFramework.h"
#include "KdTime.h"
#include "Editor/KdEditorData.h"
#include "../imgui/imgui.h"

#include "../../2_CoreSystem/ResourceManager/KdResourceManager.h"
#include "../../2_CoreSystem/ResourceManager/KdAssetManager.h"
#include "../../2_CoreSystem/Math/KdMath.h"
#include "../../2_CoreSystem/Graphics/KdMesh.h"
#include "../../2_CoreSystem/nlohmann/KdJsonUtility.h"

SetClassAssembly(KdAnimationComponent, "Component");

//=========================================================
// ライフサイクルイベント
//=========================================================
void KdAnimationComponent::Awake()
{
	// 同一階層のモデル描画コンポーネントを探して設定
	SetModelComponent(GetGameObject()->GetComponent<KdModelRendererComponent>());
}

void KdAnimationComponent::Update()
{
	// コンポーネント自体が非アクティブ
	if (!m_enable) { return; }

	// アニメーションデータのチェック
	if (m_calculatedTransform == nullptr) { return; }
	if (m_runtimeDatas.empty()) { return; }

	// 管理しているモデル描画コンポーネント
	auto modelComp = m_modelComponent.lock();
	if (modelComp == nullptr) { return; }

	// 描画する予定のモデルデータ
	const auto modelData = modelComp->GetSourceModel();
	if (modelData == nullptr) { return; }

	// 実行中のすべてのアニメーションの更新
	bool isUse = false; // 有効なアニメーションが一つでも有るか
	for (auto&& runtime : m_runtimeDatas)
	{
		runtime.UpdateAnimation(modelComp);
		isUse |= runtime.isEnable;
	}
	if (!isUse) { return; }

	// 有効な行列を合成
	for (size_t idx = 0; idx < (*m_calculatedTransform).size(); ++idx)
	{
		auto& trans = (*m_calculatedTransform)[idx];
		trans.SetLocalMatrix(KdMatrix());

		for (auto&& runtime : m_runtimeDatas)
		{
			if (runtime.InterpolatedTransform.empty()) { continue; }
			if (!runtime.isEnable) { continue; }

			auto& synth = runtime.InterpolatedTransform[idx];

			// 移動量のみ m_positionScale で倍率調整
			auto sypos = trans.GetLocalPosition() + synth.GetLocalPosition() * m_positionScale;
			trans.SetLocalPosition(sypos);

			trans.SetLocalScale(synth.GetLocalScale());
			trans.SetLocalRotation(synth.GetLocalRotation());
		}
	}

	// 管理しているモデルに計算結果を渡す
	modelComp->SetAnimatedTransform(m_calculatedTransform);
}

//=========================================================
// アニメーション制御・再生関数
//=========================================================
void KdAnimationComponent::Load()
{
	std::string filepath;
	if (KdEditorData::GetInstance().OpenFileDialog(filepath, "kdanim"))
	{
		AddAnimation(filepath);
	}
}

void KdAnimationComponent::Play(const std::string& name, bool isLoop)
{
	auto modelComp = m_modelComponent.lock();
	if (modelComp == nullptr) { return; }

	auto model = modelComp->GetSourceModel();
	if (model == nullptr) { return; }

	for (auto&& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }

		if (anim.AnimationAsset->GetData().Name == name)
		{
			anim.isEnable = true;
			anim.isPlaying = true;
			anim.isStart = true;
			anim.isLoop = isLoop;
			anim.isEnded = false; // 再生を開始し直すので終了状態をリセット
			anim.ProgressTime = 0.0;
		}
	}
}

void KdAnimationComponent::Stop(const std::string& name)
{
	for (auto& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }

		// 名前が指定されている場合は、そのアニメーションだけ停止
		if (name != "none" &&
			anim.AnimationAsset->GetData().Name != name)
		{
			continue;
		}

		anim.isPlaying = false;
		anim.isStart = false;
		anim.isEnable = false;
		anim.isEnded = false;
		anim.ProgressTime = 0.0;
	}

	// 全停止の場合のみ、すべてのノードの姿勢をリセット
	if (name == "none" && m_calculatedTransform)
	{
		for (auto& trans : *m_calculatedTransform)
		{
			trans.SetLocalMatrix(KdMatrix());
		}

		auto modelComp = m_modelComponent.lock();
		if (modelComp)
		{
			modelComp->SetAnimatedTransform(m_calculatedTransform);
		}
	}
}


void KdAnimationComponent::Pause(const std::string& name)
{
	for (auto& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }

		// 名前が指定されている場合は対象を限定
		if (name != "none" &&
			anim.AnimationAsset->GetData().Name != name)
		{
			continue;
		}

		if (anim.isPlaying)
		{
			anim.isPlaying = false;
			anim.isStart = false;
			anim.isEnable = true;
		}
	}
}
void KdAnimationComponent::Resume(const std::string& name)
{
	for (auto& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }

		// 名前が指定されている場合は対象を限定
		if (name != "none" &&
			anim.AnimationAsset->GetData().Name != name)
		{
			continue;
		}

		if (!anim.isPlaying && anim.isEnable)
		{
			anim.isPlaying = true;
			anim.isStart = true;
		}
	}
}

void KdAnimationComponent::SetEndCallback(std::function<void()> callback, const std::string& name)
{
	for (auto&& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }

		if (anim.AnimationAsset->GetData().Name == name)
		{
			anim.OnEndCallback = callback;
		}
	}
}

//=========================================================
// 状態判定関数
//=========================================================
bool KdAnimationComponent::IsPlaying(const std::string& name) const
{
	for (auto& anim : m_runtimeDatas)
	{
		if (!anim.AnimationAsset) continue;
		if (anim.AnimationAsset->GetData().Name == name)
		{
			return anim.isPlaying;
		}
	}
	return false;
}

bool KdAnimationComponent::IsStarted(const std::string& name) const
{
	for (auto&& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }
		if (anim.AnimationAsset->GetData().Name == name)
		{
			return anim.isStart;
		}
	}
	return false;
}

bool KdAnimationComponent::IsEnded(const std::string& name) const
{
	for (auto&& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }
		if (anim.AnimationAsset->GetData().Name == name)
		{
			return anim.isEnded;
		}
	}
	return false;
}

bool KdAnimationComponent::IsAnimEnable(const std::string& name) const
{
	auto modelComp = m_modelComponent.lock();
	if (modelComp == nullptr) { return false; }

	auto model = modelComp->GetSourceModel();
	if (model == nullptr) { return false; }

	for (auto&& anim : m_runtimeDatas)
	{
		if (anim.AnimationAsset == nullptr) { continue; }

		if (anim.AnimationAsset->GetData().Name == name)
		{
			return anim.isEnable;
		}
	}
	return false;
}

//=========================================================
// 設定・ゲッター / セッター
//=========================================================
void KdAnimationComponent::SetModelComponent(std::shared_ptr<KdModelRendererComponent> modelComp)
{
	if (modelComp == nullptr) { return; }
	if (modelComp->GetModel() == nullptr) { return; }

	m_modelComponent = modelComp;
	auto model = modelComp->GetSourceModel();
	if (model == nullptr) { return; }

	// 計算結果を格納する領域確保
	m_calculatedTransform = std::make_shared<std::vector<KdTransform>>();
	if (m_calculatedTransform)
	{
		model->CreateNodeTransforms(*m_calculatedTransform);
	}

	// 各アニメーションデータ内にも計算用の領域確保
	for (auto& runtimeData : m_runtimeDatas)
	{
		model->CreateNodeTransforms(runtimeData.InterpolatedTransform);
	}
}

//=========================================================
// エディタ・シリアライズ
//=========================================================
void KdAnimationComponent::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);

	m_runtimeDatas.clear();

	if (jsonData.contains("Animations"))
	{
		for (auto& animNode : jsonData["Animations"])
		{
			std::string guid = animNode["Guid"];
			std::string path = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
			if (!path.empty())
			{
				if (AddAnimation(path))
				{
					auto& runtime = m_runtimeDatas.back();
					runtime.isLoop = animNode.value("IsLoop", false);
					runtime.speed = animNode.value("Speed", 1.0f);
					runtime.AnimationGuid = guid;
				}
			}
		}
	}

	// 位置移動倍率
	KdJsonUtility::GetValue(jsonData, "PositionScale", &m_positionScale);
}

void KdAnimationComponent::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	nlohmann::json anims = nlohmann::json::array();
	for (auto& runtime : m_runtimeDatas)
	{
		nlohmann::json node;
		node["Guid"] = runtime.AnimationGuid;
		node["IsLoop"] = runtime.isLoop;
		node["Speed"] = runtime.speed;
		anims.push_back(node);
	}
	outJson["Animations"] = anims;

	// 位置移動倍率
	outJson["PositionScale"] = m_positionScale;
}

float KdAnimationComponent::GetProgressRatio(const std::string& name) const
{
	for (auto& anim : m_runtimeDatas)
	{
		if (!anim.AnimationAsset) continue;
		if (anim.AnimationAsset->GetData().Name != name) continue;

		const double length = anim.AnimationAsset->GetData().LengthInSecond;
		if (length <= 0.0) return 0.0f;

		return static_cast<float>(anim.ProgressTime / length);
	}
	return 0.0f;
}

void KdAnimationComponent::SetSpeed(const std::string& name, float speed)
{
	for (auto& anim : m_runtimeDatas)
	{
		if (!anim.AnimationAsset) continue;
		if (anim.AnimationAsset->GetData().Name != name) continue;
		anim.speed = speed;
	}
}

void KdAnimationComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	// 管理しているアニメーション一覧
	if (ImGui::CollapsingHeader(u8"アニメーション一覧", ImGuiTreeNodeFlags_DefaultOpen))
	{
		for (int i = 0; i < (int)m_runtimeDatas.size(); ++i)
		{
			auto& anim = m_runtimeDatas[i];
			if (anim.AnimationAsset == nullptr) { continue; }

			ImGui::PushID(&anim);

			bool isOpen = ImGui::CollapsingHeader(anim.AnimationAsset->GetData().Name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);

			// 削除ボタン
			ImGui::SameLine(ImGui::GetWindowWidth() - 30);
			if (ImGui::Button("X", ImVec2(20, 20)))
			{
				m_runtimeDatas.erase(m_runtimeDatas.begin() + i);
				--i;
				ImGui::PopID();
				continue;
			}

			if (isOpen)
			{
				ImGui::Indent();

				ImGui::LabelText(u8"総再生時間", "%.2f sec", anim.AnimationAsset->GetData().LengthInSecond);

				// 再生進行度 (シークバー)
				float progress = (float)anim.ProgressTime;
				if (ImGui::SliderFloat(u8"再生位置", &progress, 0.0f, (float)anim.AnimationAsset->GetData().LengthInSecond, "%.2f sec"))
				{
					anim.ProgressTime = (double)progress;
				}

				// ループ設定
				ImGui::Checkbox(u8"ループ再生", &anim.isLoop);

				// 再生速度
				ImGui::DragFloat(u8"再生速度", &anim.speed, 0.01f, 0.0f, 100.0f);

				// 状態表示
				ImGui::Text(u8"開始中: %s / 終了済み: %s",
					anim.isStart ? "true" : "false",
					anim.isEnded ? "true" : "false");

				// 再生ボタン
				if (ImGui::Button(u8"Play"))
				{
					Play(anim.AnimationAsset->GetData().Name, anim.isLoop);
				}
				ImGui::SameLine();
				if (ImGui::Button(u8"Stop"))
				{
					anim.isPlaying = false;
					anim.isStart = false;
					anim.isEnable = false;
					anim.isEnded = false;
					anim.ProgressTime = 0.0;
				}

				ImGui::Unindent();
			}
			ImGui::PopID();
		}
	}

	// 移動量スケール
	if (ImGui::CollapsingHeader(u8"移動量スケール", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::DragFloat(u8"Position Scale", &m_positionScale, 0.01f, 0.0f, 10.0f);
	}

	// ファイル読み込み
	if (ImGui::CollapsingHeader(u8"ファイル読み込み", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent();

		const auto* selAsset = KdAssetManager::GetInstance().GetSelectedAsset();
		bool isAnimSelected = (selAsset && selAsset->Type == "Animation");
		if (!isAnimSelected) { ImGui::BeginDisabled(); }

		if (ImGui::Button(u8"選択中のアセットを割り当てる"))
		{
			AddAnimation(selAsset->FilePath);
		}

		if (!isAnimSelected) { ImGui::EndDisabled(); }

		ImGui::Separator();

		if (ImGui::Button(u8"アニメーションデータ読み込み"))
		{
			Load();
		}

		ImGui::Unindent();
	}
}

//=========================================================
// 内部補助関数
//=========================================================
bool KdAnimationComponent::AddAnimation(const std::string& filepath)
{
	auto modelComp = m_modelComponent.lock();
	std::shared_ptr<KdModel> model = nullptr;
	if (modelComp != nullptr) { model = modelComp->GetSourceModel(); }

	auto animAsset = KdResourceManager::GetInstance().LoadAsset<KdAnimation>(filepath);
	if (animAsset)
	{
		RuntimeAnimationData runtime;
		runtime.AnimationAsset = animAsset;
		runtime.AnimationGuid = KdAssetManager::GetInstance().GetGuidWithFilePath(filepath);

		m_runtimeDatas.push_back(runtime);

		if (model)
		{
			model->CreateNodeTransforms(m_runtimeDatas.back().InterpolatedTransform);
		}

		return true;
	}

	return false;
}

//=========================================================
// RuntimeAnimationData 実装
//=========================================================
bool KdAnimationComponent::RuntimeAnimationData::UpdateAnimation(std::shared_ptr<KdModelRendererComponent> modelComp)
{
	if (!isPlaying) { return false; }
	if (!isEnable) { return false; }
	if (AnimationAsset == nullptr) { return false; }

	auto& modelData = modelComp->GetSourceModel();

	bool isEnd = false;
	auto& time = KdTime::GetInstance();
	const KdAnimationData& animData = AnimationAsset->GetData();

	// 時間の更新とループ
	ProgressTime += time.GetDeltaTime() * speed;
	if (ProgressTime > animData.LengthInSecond)
	{
		isEnd = true;
		if (isLoop)
		{
			ProgressTime = ProgressTime - animData.LengthInSecond;
		}
		else
		{
			ProgressTime = animData.LengthInSecond;
			isPlaying = false;
			isEnable = false;
			isEnded = true;

			if (OnEndCallback)
			{
				OnEndCallback();
			}
		}
	}

	// 現在のTick時間を算出
	double currentTick = ProgressTime * animData.TicksParSecond;

	// ノード毎に補完
	for (auto&& perNode : animData.PerNodes)
	{
		const std::string& nodeName = perNode.Name;

		auto node = modelData->GetNode(nodeName);
		if (node == nullptr) { continue; }

		if (InterpolatedTransform.size() <= node->NodeIndex) { continue; }
		auto& trans = InterpolatedTransform[node->NodeIndex];
		trans.SetLocalMatrix(KdMatrix());

		// 移動補完
		trans.SetLocalPosition(perNode.GetInterpolatedPosition(currentTick));

		// 回転補完
		trans.SetLocalRotation(perNode.GetInterpolatedRotation(currentTick));

		// 拡縮補完
		trans.SetLocalScale(perNode.GetInterpolatedScale(currentTick));
	}

	return isEnd;
}