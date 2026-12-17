import re

file_path = "c:/Users/fyoup/Desktop/KDFramework2.0/KDFW2/Application/Src/1_Framework/Component/KdColliderComponent.cpp"
with open(file_path, "r", encoding="utf-8") as f:
    content = f.read()

# 一旦、崩れた可能性のある部分をリセットするため、元の構造に近い形を定義し直します
# nodeHitPotential の直後から、ノードループの終わりまでを置換対象にします

# 判定部分（processFaceの中身になる部分）を正確に切り出すためのパターン
# Sphere, Box, Capsule の判定処理をまとめたブロック
inner_logic = r"""
                auto processFace = [&](const KdModelData::FaceData& face) {
                    // A側が球
                    if (typeA == KdCollisionShape::ShapeId::Sphere) {
                        const auto* sphere = static_cast<const KdCollisionShapeSphere*>(shapeA);
                        DirectX::XMVECTOR V0 = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[0]]), mNodeWorld);
                        DirectX::XMVECTOR V1 = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[1]]), mNodeWorld);
                        DirectX::XMVECTOR V2 = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[2]]), mNodeWorld);

                        KdVector3 cSphere = KdVector3::Transform(sphere->m_offset, worldA);
                        DirectX::XMVECTOR sCenter = DirectX::XMLoadFloat3(&cSphere);
                        DirectX::XMVECTOR sRadV = DirectX::XMVectorReplicate(sphere->radius);
                        DirectX::XMVECTOR sMin = DirectX::XMVectorSubtract(sCenter, sRadV);
                        DirectX::XMVECTOR sMax = DirectX::XMVectorAdd(sCenter, sRadV);

                        DirectX::XMVECTOR triMin = DirectX::XMVectorMin(V0, DirectX::XMVectorMin(V1, V2));
                        DirectX::XMVECTOR triMax = DirectX::XMVectorMax(V0, DirectX::XMVectorMax(V1, V2));
                        DirectX::XMVECTOR diff = DirectX::XMVectorMax(DirectX::XMVectorSubtract(triMin, sMax), DirectX::XMVectorSubtract(sMin, triMax));
                        if (DirectX::XMVectorGetX(diff) > 0 || DirectX::XMVectorGetY(diff) > 0 || DirectX::XMVectorGetZ(diff) > 0) return;

                        KdVector3 v[3];
                        DirectX::XMStoreFloat3(&v[0], V0);
                        DirectX::XMStoreFloat3(&v[1], V1);
                        DirectX::XMStoreFloat3(&v[2], V2);

                        KdVector3 triP = KdMath::ClosestPointOnTriangle(cSphere, v[0], v[1], v[2]);
                        KdVector3 toSphere = cSphere - triP;
                        float distSq = toSphere.LengthSquared();
                        if (distSq <= sphere->radius * sphere->radius) {
                            float dist = sqrt(distSq);
                            hit = true;
                            result.nodeIndex = nodeIdx;
                            KdVector3 pushWorld;
                            if (dist > 0.0001f) pushWorld = (toSphere / dist) * (sphere->radius - dist);
                            else pushWorld = KdVector3::Zero;

                            bool isAdded = false;
                            for (auto& existingPush : hitPushes) {
                                float dot = existingPush.Dot(pushWorld);
                                float lengths = existingPush.Length() * pushWorld.Length();
                                if (dot > lengths * 0.99f) {
                                    if (pushWorld.LengthSquared() > existingPush.LengthSquared()) existingPush = pushWorld;
                                    isAdded = true;
                                    break;
                                }
                            }
                            if (!isAdded) hitPushes.push_back(pushWorld);
                        }
                    }
                    // A側が箱
                    else if (typeA == KdCollisionShape::ShapeId::Box) {
                        const auto* box = static_cast<const KdCollisionShapeBox*>(shapeA);
                        DirectX::XMMATRIX mNodeToBoxLocalMat = DirectX::XMLoadFloat4x4(&nodeToBoxLocal);
                        DirectX::XMVECTOR offset = DirectX::XMLoadFloat3(&box->m_offset);
                        DirectX::XMVECTOR P0 = DirectX::XMVectorSubtract(DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[0]]), mNodeToBoxLocalMat), offset);
                        DirectX::XMVECTOR P1 = DirectX::XMVectorSubtract(DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[1]]), mNodeToBoxLocalMat), offset);
                        DirectX::XMVECTOR P2 = DirectX::XMVectorSubtract(DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[2]]), mNodeToBoxLocalMat), offset);

                        KdVector3 extents = { box->m_width * 0.5f, box->m_height * 0.5f, box->m_depth * 0.5f };
                        DirectX::XMVECTOR E = DirectX::XMLoadFloat3(&extents);
                        DirectX::XMVECTOR negE = DirectX::XMVectorNegate(E);
                        DirectX::XMVECTOR triMin = DirectX::XMVectorMin(P0, DirectX::XMVectorMin(P1, P2));
                        DirectX::XMVECTOR triMax = DirectX::XMVectorMax(P0, DirectX::XMVectorMax(P1, P2));
                        DirectX::XMVECTOR diff = DirectX::XMVectorMax(DirectX::XMVectorSubtract(triMin, E), DirectX::XMVectorSubtract(negE, triMax));
                        if (DirectX::XMVectorGetX(diff) > 0 || DirectX::XMVectorGetY(diff) > 0 || DirectX::XMVectorGetZ(diff) > 0) return;

                        KdVector3 p[3];
                        DirectX::XMStoreFloat3(&p[0], P0);
                        DirectX::XMStoreFloat3(&p[1], P1);
                        DirectX::XMStoreFloat3(&p[2], P2);

                        KdVector3 pushLocal;
                        if (KdMath::CheckTriangleVsBox(p[0], p[1], p[2], extents, pushLocal)) {
                            hit = true;
                            result.nodeIndex = nodeIdx;
                            KdVector3 pushWorld = KdVector3::TransformNormal(pushLocal, worldA);
                            bool isAdded = false;
                            for (auto& existingPush : hitPushes) {
                                float dot = existingPush.Dot(pushWorld);
                                float lengths = existingPush.Length() * pushWorld.Length();
                                if (dot > lengths * 0.99f) {
                                    if (pushWorld.LengthSquared() > existingPush.LengthSquared()) existingPush = pushWorld;
                                    isAdded = true;
                                    break;
                                }
                            }
                            if (!isAdded) hitPushes.push_back(pushWorld);
                        }
                    }
                    // A側がカプセル
                    else if (typeA == KdCollisionShape::ShapeId::Capsule) {
                        const auto* cap = static_cast<const KdCollisionShapeCapsule*>(shapeA);
                        KdVector3 cp1, cp2;
                        GetCapsulePoints(cap, worldA, cp1, cp2);
                        DirectX::XMVECTOR V0 = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[0]]), mNodeWorld);
                        DirectX::XMVECTOR V1 = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[1]]), mNodeWorld);
                        DirectX::XMVECTOR V2 = DirectX::XMVector3Transform(DirectX::XMLoadFloat3(&mesh.Vertex.PosList[face.Idx[2]]), mNodeWorld);

                        DirectX::XMVECTOR cP1 = DirectX::XMLoadFloat3(&cp1);
                        DirectX::XMVECTOR cP2 = DirectX::XMLoadFloat3(&cp2);
                        DirectX::XMVECTOR cMin = DirectX::XMVectorMin(cP1, cP2);
                        DirectX::XMVECTOR cMax = DirectX::XMVectorMax(cP1, cP2);
                        DirectX::XMVECTOR rV = DirectX::XMVectorReplicate(cap->radius);
                        cMin = DirectX::XMVectorSubtract(cMin, rV);
                        cMax = DirectX::XMVectorAdd(cMax, rV);

                        DirectX::XMVECTOR triMin = DirectX::XMVectorMin(V0, DirectX::XMVectorMin(V1, V2));
                        DirectX::XMVECTOR triMax = DirectX::XMVectorMax(V0, DirectX::XMVectorMax(V1, V2));
                        DirectX::XMVECTOR diff = DirectX::XMVectorMax(DirectX::XMVectorSubtract(triMin, cMax), DirectX::XMVectorSubtract(cMin, triMax));
                        if (DirectX::XMVectorGetX(diff) > 0 || DirectX::XMVectorGetY(diff) > 0 || DirectX::XMVectorGetZ(diff) > 0) return;

                        KdVector3 v[3];
                        DirectX::XMStoreFloat3(&v[0], V0);
                        DirectX::XMStoreFloat3(&v[1], V1);
                        DirectX::XMStoreFloat3(&v[2], V2);

                        KdVector3 cSeg, cTri;
                        KdMath::ClosestPointOnSegmentToTriangle(cp1, cp2, v[0], v[1], v[2], cSeg, cTri);
                        KdVector3 toSeg = cSeg - cTri;
                        float distSq = toSeg.LengthSquared();
                        if (distSq <= cap->radius * cap->radius) {
                            float dist = sqrt(distSq);
                            hit = true;
                            result.nodeIndex = nodeIdx;
                            KdVector3 pushWorld;
                            if (dist > 0.0001f) pushWorld = (toSeg / dist) * (cap->radius - dist);
                            else pushWorld = KdVector3::Zero;

                            bool isAdded = false;
                            for (auto& existingPush : hitPushes) {
                                float dot = existingPush.Dot(pushWorld);
                                float lengths = existingPush.Length() * pushWorld.Length();
                                if (dot > lengths * 0.99f) {
                                    if (pushWorld.LengthSquared() > existingPush.LengthSquared()) existingPush = pushWorld;
                                    isAdded = true;
                                    break;
                                }
                            }
                            if (!isAdded) hitPushes.push_back(pushWorld);
                        }
                    }
                };
"""

# 全体のノードループ部分を再構築
new_full_loop = r"""
            if (!nodeHitPotential)
                continue;

            auto subAABBIt = meshShape->m_subAABBMap.find(node.Mesh);
            bool hasSubAABB = (subAABBIt != meshShape->m_subAABBMap.end());

            DirectX::XMMATRIX mNodeWorld = DirectX::XMLoadFloat4x4(&nodeWorld);

            uint32_t meshDataIdx = 0;
            for (const auto& mesh : node.Mesh->GetSourceMeshDatas()) {""" + inner_logic + r"""
                if (hasSubAABB) {
                    for (const auto& sub : subAABBIt->second) {
                        if (sub.meshDataIdx != meshDataIdx) continue;
                        
                        bool subHit = false;
                        if (typeA == KdCollisionShape::ShapeId::Sphere) subHit = sub.box.Intersects(localSphere);
                        else if (typeA == KdCollisionShape::ShapeId::Box) subHit = sub.box.Intersects(localOBB);
                        else if (typeA == KdCollisionShape::ShapeId::Capsule) subHit = sub.box.Intersects(localCapAABB);

                        if (!subHit) continue;

                        for (uint32_t f = sub.faceStart; f < sub.faceStart + sub.faceCount; ++f) {
                            if (f >= mesh.FaceDatas.size()) continue;
                            processFace(mesh.FaceDatas[f]);
                        }
                    }
                } else {
                    for (const auto& face : mesh.FaceDatas) {
                        processFace(face);
                    }
                }
                meshDataIdx++;
            }
            nodeIdx++;
        }
"""

# KdCheckCollisionShape 内の Mesh 判定部分を探して置換
# nodeHitPotential の直後から nodeIdx++; } まで
start_marker = r"if\s*\(!nodeHitPotential\)\s*continue;"
end_marker = r"nodeIdx\+\+;\s*\}"

# 正規表現で一気に置換（前のスクリプトで壊れた可能性のある範囲をカバー）
pattern = re.compile(re.escape("if (!nodeHitPotential)") + r".*?" + re.escape("nodeIdx++;") + r"\s*\}", re.DOTALL)
content = pattern.sub(new_full_loop, content)

with open(file_path, "w", encoding="utf-8") as f:
    f.write(content)
print("Corrected")
