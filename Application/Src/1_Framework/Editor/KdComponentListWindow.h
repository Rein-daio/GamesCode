#pragma once

#include "KdEditorWindowBase.h"

class KdComponentListWindow : public KdEditorWindowBase
{
public:
	KdComponentListWindow();
	~KdComponentListWindow() override;

	void DrawImGui() override;

public:
	// コンポーネント追加メニューに表示するかどうかの状態を取得
	bool IsComponentVisible(const std::string& className) const;

	void Serialize(nlohmann::json& outJson) const override;
	void Deserialize(const nlohmann::json& jsonData) override;

private:
	char m_searchBuffer[256] = "";

	// コンポーネントごとの表示設定 (Key: className, Value: 表示するかどうか)
	std::map<std::string, bool> m_compVisibility;
};
