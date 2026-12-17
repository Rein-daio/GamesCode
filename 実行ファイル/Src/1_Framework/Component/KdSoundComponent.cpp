#include "KdSoundComponent.h"
#include"1_Framework/Editor/KdEditorData.h"
#include "KdFramework.h"

namespace
{
	// BGM or SE?  Known BGM names, names containing "BGM", or any looping sound except the looping SEs.
	// (BGM/SE volume is applied inside KdSoundInstance::Play using this category.)
	KdSoundCategory GetSoundCategory(const std::string& name, bool loop)
	{
		if (name == "Title" || name == "Result" || name == "Load" || name == "GameStart") return KdSoundCategory::BGM;
		if (name.find("BGM") != std::string::npos || name.find("Bgm") != std::string::npos || name.find("bgm") != std::string::npos) return KdSoundCategory::BGM;
		if (loop && name != "MoveF" && name != "MoveT") return KdSoundCategory::BGM;
		return KdSoundCategory::SE;
	}
}
SetClassAssembly(KdSoundComponent, "Component");

void KdSoundComponent::Awake()
{
	KdComponent::Awake();
	KdAudioManager::GetInstance().StopAll();
}

void KdSoundComponent::Start()
{
	KdComponent::Start();
	
}

void KdSoundComponent::Update()
{
	KdComponent::Update();
}

void KdSoundComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
	static char soundName[256] = "";
	ImGui::InputText(u8"サウンド名", soundName, sizeof(soundName));
	ImGui::SameLine();
	if (ImGui::Button(u8"サウンド登録"))
	{
		auto* prop = KdAssetManager::GetInstance().GetSelectedAsset();
		if (prop&&prop->Type=="Sound"&&soundName[0]!='\0')
		{
			RegisterSound(soundName, prop->FilePath);
		}
	}
	if (ImGui::TreeNode(u8"登録済みサウンド"))
	{
		for (auto& pair:m_managedSounds)
		{
			ImGui::Text("%s", pair.first.c_str());
			ImGui::SameLine();
			if (ImGui::Button((std::string(u8"再生##") + pair.first).c_str()))
			{
				Play(pair.first);
			}
		}
		ImGui::TreePop();
	}
}

void KdSoundComponent::Deserialize(const nlohmann::json& jsonData)
{
	KdComponent::Deserialize(jsonData);
	auto it = jsonData.find("ManagedSounds");
	if (it != jsonData.end() && it->is_array())
	for (const auto& soundData : *it)
	{
		if (!soundData.is_object()) continue;  // ← 重要！
		std::string strId = soundData.value("Id", "");
		std::string guid = soundData.value("AssetGuid", "");
		if (!strId.empty()&& !guid.empty())
		{
			std::string filePath = KdAssetManager::GetInstance().GetFilePathWithGuid(guid);
			RegisterSound(strId, filePath);
		}
	}
		

	

}

void KdSoundComponent::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);
	//登録しているサウンドを保存
	auto soundArray = nlohmann::json::array();
	for (const auto& pair : m_managedSounds)
	{
		// サウンド単体の保存
		nlohmann::json soundObj;
		soundObj["Id"] = pair.first; // XID
		soundObj["AssetGuid"] = pair.second.m_guid; // GUID
		soundArray.push_back(soundObj);
	}
	outJson["ManagedSounds"] = soundArray;
}

void KdSoundComponent::Play(
	const std::string& soundName,
	bool loop)
{
	auto it =
		m_managedSounds.find(soundName);

	if (it ==
		m_managedSounds.end())
	{
		return;
	}

	if (!it->second.m_soundEffect)
	{
		return;
	}

	auto inst =
		it->second
		.m_soundEffect
		->CreateInstance(false);

	if (!inst)
	{
		return;
	}

	// tell the instance whether it is BGM or SE; its Play() applies the matching master volume
	inst->SetCategory(GetSoundCategory(soundName, loop));

	inst->Play(loop);

	m_playingSounds[soundName].Instance =
		inst;
}

void KdSoundComponent::Stop(const std::string& soundName)
{
	auto it =
		m_playingSounds.find(soundName);

	if (it ==
		m_playingSounds.end())
	{
		return;
	}

	if (it->second.Instance)
	{
		it->second.Instance->Stop();
	}
}

void KdSoundComponent::Pause(const std::string& soundName)
{
	auto it =
		m_playingSounds.find(soundName);

	if (it ==
		m_playingSounds.end())
	{
		return;
	}

	if (it->second.Instance)
	{
		it->second.Instance->Pause();
	}
}
void KdSoundComponent::Resume(const std::string& soundName)
{
	auto it =
		m_playingSounds.find(soundName);

	if (it ==
		m_playingSounds.end())
	{
		return;
	}

	if (it->second.Instance)
	{
		it->second.Instance->Resume();
	}
}

bool KdSoundComponent::IsPlaying(const std::string& soundName)
{
	auto it =
		m_playingSounds.find(soundName);

	if (it ==
		m_playingSounds.end())
	{
		return false;
	}

	if (!it->second.Instance)
	{
		return false;
	}

	return
		it->second.Instance->IsPlay();
}
void KdSoundComponent::SetVolume(const std::string& soundName, float volume)
{
	auto it =
		m_playingSounds.find(soundName);

	if (it ==
		m_playingSounds.end())
	{
		return;
	}

	if (it->second.Instance)
	{
		it->second.Instance->SetVolume(volume);
	}

	it->second.Volume = volume;
}
void KdSoundComponent::StopAll()
{
	for (auto& [name, sound] : m_playingSounds)
	{
		if (sound.Instance)
		{
			sound.Instance->Stop();
		}
	}
}
void KdSoundComponent::PauseAll()
{
	for (auto& [name, sound] : m_playingSounds)
	{
		if (sound.Instance)
		{
			sound.Instance->Pause();
		}
	}
}
void KdSoundComponent::ResumeAll()
{
	for (auto& [name, sound] : m_playingSounds)
	{
		if (sound.Instance)
		{
			sound.Instance->Resume();
		}
	}
}
bool KdSoundComponent::RegisterSound(const std::string& soundName, const std::string& filePath)
{
	auto sound = std::make_shared<KdSound>();
	if (!sound->Load(filePath))
	{
		return false;
	}
	m_managedSounds[soundName] = *sound;
	return true;
}
