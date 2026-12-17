#pragma once
class KdSound:public KdObject
{
public:
	KdSound(){
		m_soundEffect = nullptr;
		m_guid = "";
	};
	~KdSound(){};
	bool Load(const std::string& filePath);

	std::shared_ptr<KdSoundEffect> m_soundEffect;
	std::string m_guid;
};
