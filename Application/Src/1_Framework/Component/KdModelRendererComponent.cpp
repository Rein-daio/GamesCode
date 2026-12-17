#include "KdModelRendererComponent.h"
#include "KdFramework.h"
#include "Editor/KdEditorData.h"
#include <map>
#include "1_Framework/KdRenderCull.h"
#include "1_Framework/KdPerfProbe.h"

//==========================================================
// クラスのアセンブリ登録
//==========================================================
SetClassAssembly(KdModelRendererComponent, "Component");

//==========================================================
// モデルレンダラコンポーネント 実装
//==========================================================

//----------------------------------------------------------
// データのロード処理
//----------------------------------------------------------
void KdModelRendererComponent::Load()
{
	std::string filepath;
	if (KdEditorData::GetInstance().OpenFileDialog(filepath))
	{
		auto model = KdResourceManager::GetInstance().LoadAsset<KdModel>(filepath);
		SetMode(model);
	}
}

//----------------------------------------------------------
// モデルデータを設定・初期化する
//----------------------------------------------------------
void KdModelRendererComponent::SetMode(const std::shared_ptr<KdModel>& model, bool cloneBreakableMaterials)
{
	Release();
	if (!model) return;

	m_sourceModel = model;
	m_sourceModel->CreateNodeTransforms(m_allNodeTransforms);
	m_pAppliedTransforms = &m_allNodeTransforms;

	m_materials = m_sourceModel->GetMaterials();
	m_nodeVisibility.assign(m_sourceModel->GetAllNodes().size(), true);
	m_cachedWorldMatrices.assign(m_sourceModel->GetAllNodes().size(), {});

	if (m_sourceModel->HasSkinMesh())
	{
		m_cbBoneMatrices = std::make_shared<KdConstantBufferType<KdSkinningShader::CBufferData>>();
		m_cbBoneMatrices->CreateConstantBuffer();
		m_gpuSkinningData.resize(m_sourceModel->GetMeshIndices().size());
		for (uint32_t i = 0; i < m_sourceModel->GetMeshIndices().size(); i++)
		{
			uint32_t meshNodeIdx = m_sourceModel->GetMeshIndices()[i];
			m_gpuSkinningData[i] = m_sourceModel->GetAllNodes()[meshNodeIdx].Mesh->CreateGPUSkinningData();
		}
	}

	// breakableMaterials は必ずCloneして独立させる
	m_breakableMaterials.clear();
	for (auto& mat : m_materials)
	{
		// 破片など壊れない用途では複製せず共有する（Clone はシェーダのパスまで作り直すため重い）
		m_breakableMaterials.push_back((mat && cloneBreakableMaterials) ? mat->Clone() : mat);
	}
}

void KdModelRendererComponent::SetSharedMaterial(
	int slot,
	const std::shared_ptr<KdMaterial>& mat)
{
	if (!mat) return;

	if (slot < 0 ||
		slot >= (int)m_materials.size())
	{
		return;
	}

	m_materials[slot] = mat;
}

//----------------------------------------------------------
// 描画前処理
// ボーンアニメーションの計算・スキニング等を行う
//----------------------------------------------------------
void KdModelRendererComponent::PreDraw()
{
	if (m_sourceModel == nullptr) return;
	if (IsEnable() == false) return;
	// 描画登録 (Framework側へ自身を登録する)
	KdFramework::GetInstance().m_renderingData.m_currentScreenData->m_drawList.push_back(this);
	auto& allNodes = m_sourceModel->GetAllNodes();

	// デフォルトは自身の持つTransform
	m_pAppliedTransforms = &m_allNodeTransforms;

	// アニメーションで管理されている場合はそちらを利用する
	if (auto spAnimated = m_animatedTransform.lock())
	{
		m_pAppliedTransforms = spAnimated.get();
	}

	// スキンメッシュ時は、ボーン行列を定数バッファに書き込む
	if (m_sourceModel->HasSkinMesh())
	{
		for (uint32_t iBone = 0; iBone < m_sourceModel->GetBoneIndices().size(); iBone++)
		{
			uint32_t boneNodeIndex = m_sourceModel->GetBoneIndices()[iBone];
			// ボーンの最終行列 = ボーンオフセット行列 * ボーンのワールド行列
			m_cbBoneMatrices->EditCB().mBoneMatrix[iBone] =
				allNodes[boneNodeIndex].BoneOffsetMatrix * (*m_pAppliedTransforms)[boneNodeIndex].GetWorldMatrix();
		}
		m_cbBoneMatrices->WriteWorkData();
	}

	// (SkinMesh限定) 頂点のGPUスキニングを実行
	for (uint32_t iMesh = 0; iMesh < m_sourceModel->GetMeshIndices().size(); iMesh++)
	{
		uint32_t nodeIdx = m_sourceModel->GetMeshIndices()[iMesh];
		const KdModel::Node& node = m_sourceModel->GetAllNodes()[nodeIdx];

		if (node.Mesh->IsSkinMesh())
		{
			m_cbBoneMatrices->SetVS(0);
			node.Mesh->GPUSkinning(*m_gpuSkinningData[iMesh]);
		}
	}

	// 描画登録 (Framework側へ自身を登録する)
	KdFramework::GetInstance().m_renderingData.m_currentScreenData->m_drawList.push_back(this);
}

//----------------------------------------------------------
// 描画処理本体
//----------------------------------------------------------
void KdModelRendererComponent::Draw(bool opaque, KdShader::PassTags passTag)
{
	KD_PERF("Renderer.Draw (ModelRenderer)");
	if (!m_sourceModel) return;

	// このパス（不透明 / 半透明）で描くマテリアルが1つも無いなら、ノードごとの定数バッファ更新やメッシュ設定を丸ごと省く
	{
		bool anyMaterial = false;
		for (const auto& m : m_materials)
		{
			if (m && m->IsOpaque() == opaque) { anyMaterial = true; break; }
		}
		if (!anyMaterial) return;
	}

	// スキンメッシュ（アニメで形が変わる）はカリングしない
	const bool canCull = KdRenderCull::IsEnabled() && !m_sourceModel->HasSkinMesh() && m_pAppliedTransforms != nullptr;

	auto& allNodes = m_sourceModel->GetAllNodes();
	auto breakable = GetGameObject()->GetComponent<KdBreakableComponent>();

	for (uint32_t i = 0; i < m_sourceModel->GetMeshIndices().size(); i++)
	{
		uint32_t nodeIdx = m_sourceModel->GetMeshIndices()[i];
		const auto& node = allNodes[nodeIdx];

		if (!node.Mesh) continue;

		// ★ 修正: 以前は breakable の有無だけで false を返す致命的なバグがあり、
		//   破壊可能オブジェクトが常に非表示になっていた。
		//   正しくは m_nodeVisibility[index] のみを見る。
		if (!GetNodeVisibility(nodeIdx, breakable)) continue;

		// 描画範囲（カメラの視錐台 / 影カスケード）の外ならこのノードは描かない
		if (canCull)
		{
			const KdMatrix cullWorld = (*m_pAppliedTransforms)[nodeIdx].GetWorldMatrix() * GetGameObject()->GetTransform()->GetWorldMatrix();
			if (!KdRenderCull::IsVisible(node.Mesh->GetBoundingBox(), cullWorld)) continue;
		}

		bool drawnByBreakable = false;

		if (breakable)
		{
			const auto* groupMap = breakable->GetGroupMeshes(nodeIdx);

			if (groupMap && !groupMap->empty() && breakable->HasDestroyedGroup(nodeIdx))
			{
				DrawBreakableNode(nodeIdx, *groupMap, opaque, passTag, breakable);
				drawnByBreakable = true;
			}
		}

		if (!drawnByBreakable)
		{
			DrawOriginalNode(nodeIdx, node, opaque, passTag);
		}
	}
}

//----------------------------------------------------------
// Jsonへのシリアライズ (保存)
//----------------------------------------------------------
void KdModelRendererComponent::Serialize(nlohmann::json& outJson) const
{
	KdComponent::Serialize(outJson);

	// アセットパスとGUID
	if (m_sourceModel != nullptr)
	{
		std::string path = m_sourceModel->GetAssetPath();
		outJson["m_assetPath"] = path;
		outJson["m_modelGuid"] = KdAssetManager::GetInstance().GetGuidWithFilePath(path);
	}
	else
	{
		outJson["m_assetPath"] = "";
		outJson["m_modelGuid"] = "";
	}

	// マテリアル情報（インスタンス化されたもののみ個別保存）
	auto materialAry = nlohmann::json::array();
	for (uint32_t i = 0; i < m_materials.size(); ++i)
	{
		auto& mate = m_materials[i];
		if (mate->IsInstanced())
		{
			nlohmann::json js;
			mate->Serialize(js);
			js["Index"] = i;
			materialAry.push_back(js);
		}
	}
	outJson["Materials"] = materialAry;
}

//----------------------------------------------------------
// Jsonからのデシリアライズ (読み込み)
//----------------------------------------------------------
void KdModelRendererComponent::Deserialize(const nlohmann::json& jsonObj)
{
	KdComponent::Deserialize(jsonObj);

	std::string assetPath;
	KdJsonUtility::GetValue(jsonObj, "m_assetPath", &assetPath);
	KdJsonUtility::GetValue(jsonObj, "m_modelGuid", &m_modelGuid);

	std::shared_ptr<KdModel> model = nullptr;

	// GUIDがあれば優先的にロード、無ければパスからロード
	if (!m_modelGuid.empty())
	{
		model = KdResourceManager::GetInstance().LoadAssetWithGuid<KdModel>(m_modelGuid);
	}
	if (!model && !assetPath.empty())
	{
		model = KdResourceManager::GetInstance().LoadAsset<KdModel>(assetPath);
	}

	SetMode(model);

	// マテリアル情報の設定復元
	KdJsonUtility::GetArray(jsonObj, "Materials", [this](uint32_t idx, nlohmann::json jsonObj)
		{
			int matIdx = -1;
			KdJsonUtility::GetValue(jsonObj, "Index", &matIdx);
			if (matIdx >= 0 && matIdx < (int)m_materials.size())
			{
				m_materials[matIdx] = m_materials[matIdx]->Clone();
				m_materials[matIdx]->Deserialize(jsonObj);
			}
		});
}

//----------------------------------------------------------
// エディタ上でのImGui表示設定
//----------------------------------------------------------
void KdModelRendererComponent::Editor_ImGui()
{
	KdComponent::Editor_ImGui();

	//-------------------------------
	// モデルのロード関係
	//-------------------------------
	if (ImGui::CollapsingHeader(u8"モデル読み込み関係", ImGuiTreeNodeFlags_DefaultOpen))
	{
		ImGui::Indent();

		if (ImGui::Button(u8"モデル読み込み"))
		{
			Load();
		}

		ImGui::SameLine();

		if (ImGui::Button(u8"選択中のアセットを適用"))
		{
			auto* prop = KdAssetManager::GetInstance().GetSelectedAsset();
			if (prop && prop->Type == "Model")
			{
				auto model = KdResourceManager::GetInstance().LoadAssetWithGuid<KdModel>(prop->guid);
				if (model)
				{
					SetMode(model);
					m_modelGuid = prop->guid;
				}
			}
		}

		ImGui::SameLine();

		if (ImGui::Button(u8"モデル解除"))
		{
			Release();
			m_modelGuid = "";
		}

		ImGui::Unindent();
	}

	//-------------------------------
	// モデル設定の詳細表示
	//-------------------------------
	if (m_sourceModel != nullptr)
	{
		// アニメーションリスト
		if (ImGui::CollapsingHeader(u8"アニメーションリスト", ImGuiTreeNodeFlags_DefaultOpen))
		{
			ImGui::Indent();
			for (auto& anim : m_sourceModel->GetAnimations())
			{
				ImGui::Text(anim.Name.c_str());
				ImGui::SameLine();
				if (ImGui::Button((u8"保存##" + anim.Name).c_str()))
				{
					// 保存ダイアログを開いて保存
					std::string filepath;
					if (KdEditorData::GetInstance().SaveFileDialog(filepath, u8"アニメーションを保存", "kdanimファイル\0*.kdanim\0", "kdanim"))
					{
						// const外し (Save関数はconstではないため)
						const_cast<KdAnimationData&>(anim).Save(filepath);
					}
				}
			}
			ImGui::Unindent();
		}

		// 全Node情報のツリー表示
		if (ImGui::CollapsingHeader(u8"全Node情報", ImGuiTreeNodeFlags_DefaultOpen))
		{
			static int selectNodeIndex = -1;

			{
				//------------------
				// 全ノードツリー構築
				//------------------
				int index = 0;
				std::function<void(const KdModel::Node&)> RecNode = [this, &RecNode, &index](const KdModel::Node& node)
					{
						ImGui::PushID(&node);

						int flags = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_OpenOnArrow;
						if (selectNodeIndex == index)
						{
							flags |= ImGuiTreeNodeFlags_Selected;
						}

						//---------------
						// ツリー項目の装飾
						//---------------
						// 文字色変更 (ボーンとメッシュとその他)
						if (node.BoneIndex >= 0)
							ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.3f, 0.3f, 1, 1));
						else if (node.Mesh != nullptr)
							ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 1, 0, 1));
						else
							ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));

						bool bTreeOpen = ImGui::TreeNodeEx((void*)&node, flags, node.NodeName.c_str());
						ImGui::PopStyleColor(1);

						if (ImGui::IsItemClicked(0))
						{
							selectNodeIndex = index;
						}

						index++;

						if (bTreeOpen)
						{
							// 子再帰
							for (size_t iChild = 0; iChild < node.Children.size(); iChild++)
							{
								RecNode(m_sourceModel->GetAllNodes()[node.Children[iChild]]);
							}

							ImGui::TreePop();
						}
						ImGui::PopID();
					};

				// 全ノード一覧用の小ウインドウ
				ImGui::BeginChild("All Node", ImVec2(0, 200), ImGuiChildFlags_Borders);

				// ルートノードから全ノードにアクセスしツリー表示
				RecNode(m_sourceModel->GetAllNodes()[0]);

				ImGui::EndChild();

				//------------------
				// 選択ノード情報表示
				//------------------
				auto& allNodes = m_sourceModel->GetAllNodes();

				ImGui::BeginChild("Node Info", ImVec2(0, 300), ImGuiChildFlags_Borders);
				if (selectNodeIndex >= 0 && selectNodeIndex < allNodes.size())
				{
					auto& node = allNodes[selectNodeIndex];

					KdVector3 pos;
					KdVector3 angles;
					KdVector3 scale;
					KdMatrix mLocal = m_allNodeTransforms[selectNodeIndex].GetLocalMatrix();
					ImGuizmo::DecomposeMatrixToComponents(&mLocal._11, &pos.x, &angles.x, &scale.x);

					//++++++++++++++++
					// トランスフォーム
					//++++++++++++++++
					if (ImGui::CollapsingHeader(u8"トランスフォーム", ImGuiTreeNodeFlags_DefaultOpen))
					{
						ImGui::Indent();

						// 座標
						if (ImGui::DragFloat3(u8"座標", &pos.x, 0.01f))
						{
							m_allNodeTransforms[selectNodeIndex].SetLocalPosition(pos);
						}

						// 回転(オイラー角)
						if (ImGui::DragFloat3(u8"回転", &angles.x, 1))
						{
							// 回転角度からクォータニオンへ
							KdMatrix m;
							ImGuizmo::RecomposeMatrixFromComponents(&KdVector3::Zero.x, &angles.x, &KdVector3::One.x, &m._11);
							m_allNodeTransforms[selectNodeIndex].SetLocalRotation(KdQuaternion::CreateFromRotationMatrix(m));
						}

						// 拡大
						if (ImGui::DragFloat3(u8"拡大", &scale.x, 0.01f))
						{
							m_allNodeTransforms[selectNodeIndex].SetLocalScale(scale);
						}

						ImGui::Unindent();
					}

					//++++++++++++++++
					// メッシュ
					//++++++++++++++++
					if (node.Mesh != nullptr)
					{
						if (ImGui::CollapsingHeader(u8"メッシュ情報", ImGuiTreeNodeFlags_DefaultOpen))
						{
							ImGui::Indent();

							// マテリアルリスト
							if (ImGui::CollapsingHeader(u8"マテリアルリスト", ImGuiTreeNodeFlags_DefaultOpen))
							{
								for (uint32_t i = 0; i < m_materials.size(); i++)
								{
									auto mate = m_materials[i];
									ImGui::LabelText("Name", mate->GetName().c_str());

									// インスタンス化状態での操作
									if (mate->IsInstanced())
									{
										ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 0.0f, 0.0f, 1));
										ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 0.3f, 0.3f, 1));
										if (ImGui::Button(u8"★インスタンス削除"))
										{
											m_materials[i] = m_sourceModel->GetMaterials()[i];
										}
										ImGui::PopStyleColor(2);
									}
									else
									{
										if (ImGui::Button(u8"インスタンス化"))
										{
											m_materials[i] = mate->Clone();
										}
									}

									// 非インスタンスの場合は編集を無効化
									if (mate->IsInstanced() == false) ImGui::BeginDisabled();

									KdMaterial::Pass* pass = mate->GetPass(0);
									auto& layoutInfo = pass->m_cBuffer->GetLayoutInfo();

									// 全テクスチャ情報の編集
									for (auto&& pair : pass->m_textures)
									{
										ImGui::PushID(pair.first);

										ImGui::Text("[%d]", pair.first);
										if (pair.second != nullptr)
										{
											ImGui::SameLine();
											ImGui::Image((ImTextureID)pair.second->GetSRView().Get(), ImVec2(50, 50));
										}

										ImGui::SameLine();

										ImGui::BeginGroup();
										{
											if (ImGui::Button(u8"変更"))
											{
												std::string filepath;
												if (KdEditorData::GetInstance().OpenFileDialog(filepath))
												{
													pair.second = KdResourceManager::GetInstance().LoadAsset<KdTexture>(filepath);
												}
											}

											if (ImGui::Button(u8"解除"))
											{
												pair.second = nullptr;
											}
										}
										ImGui::EndGroup();

										ImGui::PopID();
									}

									// 全パラメータ(シェーダー定数)の編集
									for (auto&& variable : layoutInfo.GetVariableMaps())
									{
										ImGui::PushID(&variable);

										// Float型
										if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Float &&
											variable.second.Rows == 1 && variable.second.Columns == 1)
										{
											float val = 0;
											pass->m_cBuffer->GetValue(variable.second.Name, val);

											if (ImGui::DragFloat(variable.second.Name.c_str(), &val, 0.01f))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, val);
											}
										}
										// Vector2型
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Float &&
											variable.second.Rows == 1 && variable.second.Columns == 2)
										{
											KdVector2 val;
											pass->m_cBuffer->GetValue(variable.second.Name, val);

											if (ImGui::DragFloat2(variable.second.Name.c_str(), &val.x, 0.01f))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, val);
											}
										}
										// Vector3型
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Float &&
											variable.second.Rows == 1 && variable.second.Columns == 3)
										{
											KdVector3 val;
											pass->m_cBuffer->GetValue(variable.second.Name, val);

											if (ImGui::DragFloat3(variable.second.Name.c_str(), &val.x, 0.01f))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, val);
											}
										}
										// Vector4型
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Float &&
											variable.second.Rows == 1 && variable.second.Columns == 4)
										{
											KdVector4 val;
											pass->m_cBuffer->GetValue(variable.second.Name, val);

											if (ImGui::DragFloat4(variable.second.Name.c_str(), &val.x, 0.01f))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, val);
											}
										}
										// Matrix4x4型 (未実装)
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Float &&
											variable.second.Rows == 4 && variable.second.Columns == 4)
										{
											// 行列型のUI対応は未実装
										}
										// Int型
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Int)
										{
											int val = 0;
											pass->m_cBuffer->GetValue(variable.second.Name, val);
											if (ImGui::DragInt(variable.second.Name.c_str(), &val))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, val);
											}
										}
										// Bool型
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::Bool)
										{
											bool val = false;
											pass->m_cBuffer->GetValue(variable.second.Name, val);
											if (ImGui::Checkbox(variable.second.Name.c_str(), &val))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, val);
											}
										}
										// UInt型
										else if (variable.second.Type == KdConstantBufferLayoutInfo::Types::UInt)
										{
											UINT val = 0;
											pass->m_cBuffer->GetValue(variable.second.Name, val);
											int iVal = (int)val;
											if (ImGui::DragInt(variable.second.Name.c_str(), &iVal, 1.0f, 0))
											{
												pass->m_cBuffer->SetValue(variable.second.Name, (UINT)iVal);
											}
										}

										ImGui::PopID();
									}

									if (mate->IsInstanced() == false) ImGui::EndDisabled();
								}
							}
							ImGui::Unindent();
						}
					}

				}
				ImGui::EndChild();
			}
		}
	}
}

void KdModelRendererComponent::InstantiateAllMaterials()
{
	for (auto& m : m_materials)
	{
		if (m && !m->IsInstanced())
		{
			m = m->Clone();
		}
	}
}

//----------------------------------------------------------
// ノードの可視状態判定
// ★ 修正: breakable の有無で false を返していた致命的なバグを削除。
//   グループ単位の破壊表示は Draw() / DrawBreakableNode 側で別途処理されるため、
//   ここでは m_nodeVisibility[index] のみを見ればよい。
//----------------------------------------------------------
bool KdModelRendererComponent::GetNodeVisibility(int index, const std::shared_ptr<KdBreakableComponent>& breakable) const
{
	(void)breakable; // 現状このオーバーロードでは未使用（将来の拡張用にシグネチャは維持）

	if (index < 0 || index >= (int)m_nodeVisibility.size())
		return true;

	return m_nodeVisibility[index];
}

// 後方互換用: 従来のシグネチャで呼ばれた場合は内部で1回だけ GetComponent する
bool KdModelRendererComponent::GetNodeVisibility(int index) const
{
	auto breakable = GetGameObject()->GetComponent<KdBreakableComponent>();
	return GetNodeVisibility(index, breakable);
}

//----------------------------------------------------------
// 破壊済みグループを反映したメッシュの描画
// ★ 変更点: breakable を const& で受け取る（値渡しのatomic参照カウント増減を回避）
//----------------------------------------------------------
void KdModelRendererComponent::DrawBreakableNode(int nodeIdx,
	const std::unordered_map<int, KdModelData::MeshData>& groupMap,
	bool opaque,
	KdShader::PassTags passTag,
	const std::shared_ptr<KdBreakableComponent>& breakable)
{
	/*static int count = 0;

	count++;

	char buf[128];

	sprintf_s(
		buf,
		"[DrawBreakableNode] %d\n",
		count);

	OutputDebugStringA(buf);*/
	auto drawMesh = GetDrawMesh(nodeIdx, breakable);
	if (!drawMesh) return;

	GRAPHICSDATA.m_cbPerDraw->EditCB().mW =
		(*m_pAppliedTransforms)[nodeIdx].GetWorldMatrix()
		* GetGameObject()->GetTransform()->GetWorldMatrix();
	GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

	drawMesh->SetToDevice(nullptr);

	for (uint32_t s = 0; s < drawMesh->GetSubsets().size(); s++)
	{
		auto& subset = drawMesh->GetSubsets()[s];
		if (subset.FaceCount == 0) continue;

		// ★★★ 一時的な検証用: m_breakableMaterials → m_materials に差し替え ★★★
		if (subset.MaterialNo >= m_materials.size()) continue;
		auto& material = m_materials[subset.MaterialNo]; // ← ここだけ変更

		if (!material) continue;
		if (material->IsOpaque() != opaque) continue;
		if (!material->SetToDevice(passTag)) continue;

		drawMesh->DrawSubset(s);
	}
}

//----------------------------------------------------------
// 元メッシュの描画
//----------------------------------------------------------
void KdModelRendererComponent::DrawOriginalNode(int nodeIdx, const KdModel::Node& node, bool opaque, KdShader::PassTags passTag)
{
	GRAPHICSDATA.m_cbPerDraw->EditCB().mW =
		(*m_pAppliedTransforms)[nodeIdx].GetWorldMatrix()
		* GetGameObject()->GetTransform()->GetWorldMatrix();
	GRAPHICSDATA.m_cbPerDraw->WriteWorkData();

	node.Mesh->SetToDevice(nullptr);

	for (uint32_t s = 0; s < node.Mesh->GetSubsets().size(); s++)
	{
		auto& subset = node.Mesh->GetSubsets()[s];
		if (subset.FaceCount == 0) continue;
		if (subset.MaterialNo >= m_materials.size()) continue;

		auto material = m_materials[subset.MaterialNo];
		if (!material) continue;
		if (material->IsOpaque() != opaque) continue;
		if (!material->SetToDevice(passTag)) continue;

		node.Mesh->DrawSubset(s);
	}
}

//----------------------------------------------------------
// 静的メンバの実体定義
//----------------------------------------------------------
const std::shared_ptr<KdMesh> KdModelRendererComponent::s_nullMesh = nullptr;

//----------------------------------------------------------
// 描画メッシュ再構築
// 「ソースメッシュの面」AND「非破壊グループの面」を合成して
// nodeIdx に対応する描画用 KdMesh を作り直す
// ★ 変更点: breakable を引数で受け取るオーバーロードを追加し、
//   呼び出し元のキャッシュ済み breakable を再利用できるようにした
//----------------------------------------------------------
void KdModelRendererComponent::RebuildDrawMesh(int nodeIdx, const std::shared_ptr<KdBreakableComponent>& breakable)
{
	if (!breakable) return;
	KD_PERF("Renderer.RebuildDrawMesh (建物メッシュ再構築)");
	// ※ 以前ここにあった OutputDebugStringA（再構築のたびに出力）は、デバッガ接続中に非常に重いため削除
	int visibleCount=0;
	const auto* groupMap = breakable->GetGroupMeshes(nodeIdx);
	if (!groupMap || groupMap->empty()) return;

	// 表示中のグループを集める（メッシュはコピーせずポインタで持つ）。
	// 同じマテリアルのグループは1つの MeshData にまとめて作る：
	//   ・コピー回数が減る（以前は グループ数 × 数回の丸ごとコピー）
	//   ・サブセット数（= 描画コール数 / マテリアル切り替え回数）がグループ数からマテリアル数に減る
	std::map<uint32_t, std::vector<const KdModelData::MeshData*>> byMaterial;
	for (const auto& kv : *groupMap)
	{
		const int key = kv.first;
		if (!breakable->IsGroupVisible(nodeIdx, key)) continue;
		if (kv.second.FaceDatas.empty()) continue;
		byMaterial[kv.second.MaterialIndex].push_back(&kv.second);
		visibleCount++;
	}

	std::vector<KdModelData::MeshData> merged;
	merged.reserve(byMaterial.size());

	for (const auto& [materialIndex, list] : byMaterial)
	{
		size_t vtxCount = 0, faceCount = 0;
		bool hasUV = false, hasTangent = false, hasColor = false;
		for (const auto* src : list)
		{
			vtxCount += src->Vertex.PosList.size();
			faceCount += src->FaceDatas.size();
			hasUV |= !src->Vertex.UVList.empty();
			hasTangent |= !src->Vertex.TangentList.empty();
			hasColor |= !src->Vertex.ColorList.empty();
		}

		KdModelData::MeshData out;
		out.MaterialIndex = materialIndex;
		auto& ov = out.Vertex;
		ov.PosList.reserve(vtxCount);
		ov.NormalList.reserve(vtxCount);
		if (hasUV) ov.UVList.reserve(vtxCount);
		if (hasTangent) ov.TangentList.reserve(vtxCount);
		if (hasColor) ov.ColorList.reserve(vtxCount);
		out.FaceDatas.reserve(faceCount);

		for (const auto* src : list)
		{
			const auto& sv = src->Vertex;
			const size_t n = sv.PosList.size();
			const uint32_t base = (uint32_t)ov.PosList.size();

			ov.PosList.insert(ov.PosList.end(), sv.PosList.begin(), sv.PosList.end());

			// 属性の長さがそろっていないものは既定値で埋める（結合後に配列長がズレないように）
			if (hasUV)
			{
				if (sv.UVList.size() == n) ov.UVList.insert(ov.UVList.end(), sv.UVList.begin(), sv.UVList.end());
				else ov.UVList.insert(ov.UVList.end(), n, KdVector2(0, 0));
			}
			if (hasTangent)
			{
				if (sv.TangentList.size() == n) ov.TangentList.insert(ov.TangentList.end(), sv.TangentList.begin(), sv.TangentList.end());
				else ov.TangentList.insert(ov.TangentList.end(), n, KdVector3(1, 0, 0));
			}
			if (hasColor)
			{
				if (sv.ColorList.size() == n) ov.ColorList.insert(ov.ColorList.end(), sv.ColorList.begin(), sv.ColorList.end());
				else ov.ColorList.insert(ov.ColorList.end(), n, 0xFFFFFFFFu);
			}

			// 法線：あればそのまま、無ければ面法線から作る
			if (sv.NormalList.size() == n)
			{
				ov.NormalList.insert(ov.NormalList.end(), sv.NormalList.begin(), sv.NormalList.end());
			}
			else
			{
				ov.NormalList.resize(ov.NormalList.size() + n, KdVector3(0, 0, 0));
				for (const auto& face : src->FaceDatas)
				{
					const KdVector3& p0 = sv.PosList[face.Idx[0]];
					const KdVector3& p1 = sv.PosList[face.Idx[1]];
					const KdVector3& p2 = sv.PosList[face.Idx[2]];
					KdVector3 fn = (p1 - p0).Cross(p2 - p0);
					if (fn.LengthSquared() > 1e-12f) fn.Normalize();
					ov.NormalList[base + face.Idx[0]] += fn;
					ov.NormalList[base + face.Idx[1]] += fn;
					ov.NormalList[base + face.Idx[2]] += fn;
				}
				for (size_t i = 0; i < n; ++i)
				{
					KdVector3& nm = ov.NormalList[base + i];
					if (nm.LengthSquared() > 1e-12f) nm.Normalize(); else nm = KdVector3(0, 1, 0);
				}
			}

			for (const auto& face : src->FaceDatas)
			{
				KdModelData::FaceData f;
				f.Idx[0] = face.Idx[0] + base;
				f.Idx[1] = face.Idx[1] + base;
				f.Idx[2] = face.Idx[2] + base;
				out.FaceDatas.push_back(f);
			}
		}

		merged.push_back(std::move(out));
	}

	auto mesh = std::make_shared<KdMesh>();
	auto t0 =
		std::chrono::high_resolution_clock::now();

	// 描画専用なので元データのコピーは保持しない
	mesh->CreateFromMeshDatas(merged, false);

	auto t1 =
		std::chrono::high_resolution_clock::now();

	/*char buf[256];

	sprintf_s(
		buf,
		"[CreateFromMeshDatas] %.2f ms\n",
		std::chrono::duration<float, std::milli>(t1 - t0).count());

	OutputDebugStringA(buf);*/

	// ★ デバッグ: 実際に生成されたsubsetのMaterialNoを確認
	/*for (auto& s : mesh->GetSubsets())
	{
		char buf[128];
		sprintf_s(buf, "[RebuildDrawMesh] nodeIdx=%d subset MaterialNo=%u FaceCount=%u\n",
			nodeIdx, s.MaterialNo, s.FaceCount);
		OutputDebugStringA(buf);
	}*/
	
	m_drawMeshCache[nodeIdx] = mesh;
	m_drawMeshDirty.erase(nodeIdx);
	/*char buf3[256];

	sprintf_s(
		buf3,
		"[RebuildDrawMesh] node=%d filteredMeshes=%zu\n",
		nodeIdx,
		filteredMeshes.size());

	OutputDebugStringA(buf3);
	char buf2[128];

	sprintf_s(
		buf2,
		"[Rebuild] count=%d \n",
		visibleCount);

	OutputDebugStringA(buf2);*/
}

// 後方互換用: breakable を渡されなかった場合は自前で取得する
void KdModelRendererComponent::RebuildDrawMesh(int nodeIdx)
{
	auto breakable = GetGameObject()->GetComponent<KdBreakableComponent>();
	RebuildDrawMesh(nodeIdx, breakable);
}

//----------------------------------------------------------
// 指定ノードの描画メッシュを「要再構築」としてマークする
// KdBreakableComponent の破壊処理から呼ばれる
//----------------------------------------------------------
void KdModelRendererComponent::MarkDrawMeshDirty(int nodeIdx)
{
//	__debugbreak();
//	char buf[512];
//
//	sprintf_s(
//		buf,
//		"[Dirty] node=%d\n",
//		nodeIdx);
//
//	OutputDebugStringA(buf);
//
//#ifdef _MSC_VER
//	OutputDebugStringA(__FUNCTION__);
//	OutputDebugStringA("\n");
//#endif
	std::lock_guard<std::mutex> lock(m_drawMeshMutex);
	m_drawMeshDirty.insert(nodeIdx);
	m_anyDrawMeshDirty.store(true, std::memory_order_relaxed);
}

//----------------------------------------------------------
// キャッシュ済み描画メッシュを返す
// dirty なら先に RebuildDrawMesh() を実行する
// ★ 変更点: breakable を引数で受け取るオーバーロードを追加
//----------------------------------------------------------
std::shared_ptr<KdMesh> KdModelRendererComponent::GetDrawMesh(int nodeIdx, const std::shared_ptr<KdBreakableComponent>& breakable) const
{
	// dirtyが1件も無ければロック不要（relaxedで十分。整合性はdirty追加時のロックで担保）
	if (!m_anyDrawMeshDirty.load(std::memory_order_relaxed))
	{
		auto it = m_drawMeshCache.find(nodeIdx);
		if (it == m_drawMeshCache.end()) return s_nullMesh;
		return it->second;
	}

	std::lock_guard<std::mutex> lock(m_drawMeshMutex);
	if (m_drawMeshDirty.count(nodeIdx))
	{
		const_cast<KdModelRendererComponent*>(this)->RebuildDrawMesh(nodeIdx, breakable);
	}
	if (m_drawMeshDirty.empty())
	{
		m_anyDrawMeshDirty.store(false, std::memory_order_relaxed);
	}
	auto it = m_drawMeshCache.find(nodeIdx);
	if (it == m_drawMeshCache.end()) return s_nullMesh;
	return it->second;
}

// 後方互換用: breakable を渡されなかった場合は自前で取得する
std::shared_ptr<KdMesh> KdModelRendererComponent::GetDrawMesh(int nodeIdx) const
{
	auto breakable = GetGameObject()->GetComponent<KdBreakableComponent>();
	return GetDrawMesh(nodeIdx, breakable);
}

//----------------------------------------------------------
// 破壊時用マテリアルの再設定（外部から複製元を渡してインスタンス化する）
//----------------------------------------------------------
void KdModelRendererComponent::SetBreakableMaterials(const std::vector<std::shared_ptr<KdMaterial>>& mats)
{
	m_breakableMaterials.clear();
	m_breakableMaterials.resize(mats.size());
	for (size_t i = 0; i < mats.size(); ++i)
	{
		m_breakableMaterials[i] = mats[i] ? mats[i]->Clone() : nullptr;
	}
}