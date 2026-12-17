#pragma once

// ScriptComponentのテンプレートファイル
// このファイルがプロジェクトに含まれているわけでは無い

class #InputName : public KdScriptComponent
{
public:
	#InputName(){}
	~#InputName(){}
	void Awake();
	void Start() override;
	void Update() override;
	void LateUpdate() override;

	void Editor_ImGui() override;


    virtual void Deserialize(const nlohmann::json& jsonData);
    virtual void Serialize(nlohmann::json& outJson) const;
	virtual void PostDeserialize();

private:
};
