#include "KdSound.h"
#include"1_Framework/KdScene.h"
bool KdSound::Load(const std::string& filePath)
{
	m_soundEffect = std::make_shared<KdSoundEffect>();
	if (m_soundEffect->Load(filePath)==false)
	{
		return false;
	}
	m_guid = KdAssetManager::GetInstance().GetGuidWithFilePath(filePath);
	return true;
}