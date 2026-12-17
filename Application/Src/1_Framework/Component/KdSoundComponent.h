#pragma once


#include "KdComponent.h"


// 指定したGameObjectを追従するコンポーネント
class KdSound;
class KdSoundComponent : public KdComponent
{
public:

	virtual void Awake() override;
	virtual void Start() override;
	virtual void Update() override;

	virtual void Editor_ImGui() override;

	// 保存・読み込み
	virtual void Deserialize(const nlohmann::json& jsonData) override;
	virtual void Serialize(nlohmann::json& outJson) const override;

	void Play(const std::string& filePath, bool loop=false);
	void Stop(const std::string& soundName);
	void Pause(const std::string& soundName);
	void Resume(const std::string& soundName);
	bool IsPlaying(const std::string& soundName);
	void SetVolume(const std::string& soundName,float volume);
	// 全停止
	void StopAll();

	// 全一時停止
	void PauseAll();

	// 全再開
	void ResumeAll();
	bool RegisterSound(const std::string& soundName, const std::string& filePath);
private:
	struct PlayingSound
	{
		std::shared_ptr<KdSoundInstance> Instance;

		float Volume = 0.25f;
	};
	std::map<std::string,PlayingSound> m_playingSounds;
	std::string m_gameSound; // 追従するゲームオブジェクトのGuid
	std::map<std::string, KdSound> m_managedSounds; // 音の位置と音の情報を保存するマップ

};
