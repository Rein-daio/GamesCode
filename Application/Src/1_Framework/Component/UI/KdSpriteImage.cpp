#include "KdSpriteImage.h"

#include "../../KdFramework.h"
#include "../../../2_CoreSystem/ResourceManager/KdAssetManager.h"
#include "../../../2_CoreSystem/Graphics/Shader/KdShaderManager.h"
#include "../../../2_CoreSystem/Graphics/KdPolygon.h"
#include "../../../2_CoreSystem/Graphics/KdGraphicsData.h"

#include "imgui/imgui.h"

SetClassAssembly(KdSpriteImage, "Component/UI");

Math::Rectangle KdSpriteImage::GetRect() const
{
	auto gameObject = GetGameObject();
	if (gameObject == nullptr) { return { 0,0,0,0 }; }
	auto trans = gameObject->GetTransform();
	if (trans == nullptr) { return { 0,0,0,0 }; }

	// ワールド行列からワールド位置とスケールを取得（親オブジェクトの変形も反映）
	KdMatrix mW = trans->GetWorldMatrix();
	KdVector3 pos = mW.Translation();
	KdVector3 scale = mW.Scale();

	long width = static_cast<long>(m_size.x * scale.x);
	long height = static_cast<long>(m_size.y * scale.y);

	// pos.x, pos.y はすでに左上(0,0)〜右下(1920,1080)のスクリーンスペース座標
	long left = static_cast<long>(pos.x - width * m_pivot.x);
	long top = static_cast<long>(pos.y - height * m_pivot.y);

	return { left, top, width, height };
}


void KdSpriteImage::Awake()
{
	// ポリゴンの生成
	if (m_polygon == nullptr)
	{
		m_polygon = std::make_shared<KdPolygon>();
		m_polygon->Initialize();
	}

	// マテリアルの生成（SpriteShaderを使用）
	if (m_material == nullptr)
	{
		auto shader = KdShaderManager::GetInstance().GetShader("SpriteShader");
		// もし専用シェーダーが未登録ならUnlitで代用
		if (shader == nullptr) { shader = KdShaderManager::GetInstance().GetShader("Unlit"); }

		if (shader)
		{
			m_material = shader->CreateMaterial();
		}
	}
}

void KdSpriteImage::Update()
{
}

void KdSpriteImage::PreDraw()
{
	if (IsEnable() == false) { return; }

	// UI描画リストに登録
	KdFramework::GetInstance().m_renderingData.m_currentScreenData->m_drawList.push_back(this);
}

void KdSpriteImage::Draw(bool opaque, KdShader::PassTags passTag)
{
	// Spriteパス以外、または不透明描画時は何もしない
	if (passTag != KdShader::PassTags::Sprite) { return; }
	if (opaque == true) { return; }
	if (m_polygon == nullptr) { return; }

	//---------------------------------------------------------
	// 行列計算
	//---------------------------------------------------------
	// 1. 基本となるトランスフォーム（位置・回転・元のスケール）
	KdMatrix mW = GetGameObject()->GetTransform()->GetWorldMatrix();

	// 2. サイズ(Width, Height)と基点(Pivot)の反映
	// KdPolygonのデフォルト矩形は中心原点の1x1サイズを想定
	KdMatrix mS = KdMatrix::CreateScale(m_size.x, -m_size.y, 1.0f);

	// ピボットによるオフセット計算
	// pivot(0.5, 0.5)が中心。そこからのズレをピクセル単位で変換
	KdMatrix mPivotOffset = KdMatrix::CreateTranslation(
		(0.5f - m_pivot.x) * m_size.x,
		(0.5f - m_pivot.y) * m_size.y,
		0.0f
	);

	// 全て合成
	mW = mS * mPivotOffset * mW;

	// 描画バッファへセット
	GRAPHICSDATA.m_cbPerDraw->EditCB().mW = mW;
	GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

	// ポリゴン描画
	m_polygon->Draw(m_material.get());
}

void KdSpriteImage::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	if (ImGui::TreeNodeEx("Sprite Settings", ImGuiTreeNodeFlags_DefaultOpen))
	{
		// サイズ
		ImGui::DragFloat2("Size", &m_size.x, 1.0f, 0.0f, 4096.0f);

		// ピボット
		ImGui::SliderFloat2("Pivot", &m_pivot.x, 0.0f, 1.0f);

		// マテリアル情報（テクスチャ等）
		if (m_material)
		{
			if (ImGui::TreeNodeEx("Material", ImGuiTreeNodeFlags_DefaultOpen))
			{
				m_material->Editor_ImGui();
				ImGui::TreePop();
			}
		}
		if (ImGui::Button("PivotHarf"))
		{
			m_pivot = { 0.5,0.5 };
		}
		ImGui::TreePop();
	}
}

void KdSpriteImage::Deserialize(const nlohmann::json& jsonObj)
{
	KdRendererComponent::Deserialize(jsonObj);

	// Vector2系の型は配列として取得する
	KdJsonUtility::GetArray(jsonObj, "Size", &m_size.x, 2);
	KdJsonUtility::GetArray(jsonObj, "Pivot", &m_pivot.x, 2);

	if (jsonObj.contains("Material"))
	{
		if (m_material == nullptr)
		{
			auto shader = KdShaderManager::GetInstance().GetShader("SpriteShader");
			if (shader == nullptr) { shader = KdShaderManager::GetInstance().GetShader("Unlit"); }
			if (shader)
			{
				m_material = shader->CreateMaterial();
			}
		}

		if (m_material)
		{
			m_material->Deserialize(jsonObj["Material"]);
		}
	}
}

void KdSpriteImage::Serialize(nlohmann::json& outJson) const
{
	KdRendererComponent::Serialize(outJson);

	outJson["Size"] = KdJsonUtility::CreateArray(&m_size.x, 2);
	outJson["Pivot"] = KdJsonUtility::CreateArray(&m_pivot.x, 2);

	if (m_material)
	{
		nlohmann::json matJson;
		m_material->Serialize(matJson);
		outJson["Material"] = matJson;
	}
}


