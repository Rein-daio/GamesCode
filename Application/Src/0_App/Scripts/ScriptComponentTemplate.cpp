#include "KdFramework.h"
#include "#InputName.h"

SetClassAssembly(#InputName, "Component/Script");

void #InputName::Awake()
{
	KdComponent::Awake();
}

void #InputName::Start()
{
	KdComponent::Start();
}

void #InputName::Update()
{
	KdComponent::Update();
}

void #InputName::LateUpdate()
{
	KdComponent::LateUpdate();
}


void #InputName::Editor_ImGui()
{
	KdComponent::Editor_ImGui();
}



void #InputName::Deserialize(const nlohmann::json& jsonData) {
	KdComponent::Deserialize(jsonData);
}

void #InputName::PostDeserialize() {
}


void #InputName::Serialize(nlohmann::json& outJson) const {
	KdComponent::Serialize(outJson);
}
