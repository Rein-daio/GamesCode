#pragma once

class KdEditorWindowBase
{
public:
	KdEditorWindowBase(){}
	virtual ~KdEditorWindowBase(){}

	virtual void Update(){} 
	virtual void DrawImGui();

	virtual bool OpenImGuiWindow(); 

	virtual void Serialize(nlohmann::json& outJson) const;
	virtual void Deserialize(const nlohmann::json& jsonData);

	bool IsEnable() const {return m_enable;}
	void SetEnable(bool enable) { m_enable = enable; }
	const std::string GetWindowName() const {return m_windowName;}

protected:
	bool m_enable = true;
	std::string m_windowName = "";
};

class KdInspectorWindow : public KdEditorWindowBase
{
public:
	KdInspectorWindow() { m_enable = true; m_windowName = "Inspector"; }
	virtual void DrawImGui() override;
};

class KdHierarchyWindow : public KdEditorWindowBase
{
public:
	KdHierarchyWindow() { m_enable = true; m_windowName = "Hierarchy"; }
	virtual void DrawImGui() override;
};

class KdRenderSettingsWindow : public KdEditorWindowBase
{
public:
	KdRenderSettingsWindow() { m_enable = true; m_windowName = "Render Settings"; }
	virtual void DrawImGui() override;
};

class KdAssetManagerWindow : public KdEditorWindowBase
{
public:
	KdAssetManagerWindow() { m_enable = true; m_windowName = "Asset Manager"; }
	virtual void DrawImGui() override;
};

class KdLogWindowWrapper : public KdEditorWindowBase
{
public:
	KdLogWindowWrapper() { m_enable = true; m_windowName = "Log Window"; }
	virtual void DrawImGui() override;
};
