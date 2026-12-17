#include "KdVoxelUtility.h"
#include "2_CoreSystem/Graphics/KdMesh.h"
#include "2_CoreSystem/Graphics/KdMeshLoader.h"

bool MeshIntersectsVoxel(
    const KdVector3& center,
    float size,
    const KdModelData::MeshData& md,
    const KdMatrix& nodeWorld)
{
    KdVector3 half(size * 0.5f, size * 0.5f, size * 0.5f);

    for (const auto& face : md.FaceDatas)
    {
        // ★ ワールド座標に変換
        KdVector3 p0 = KdVector3::Transform(md.Vertex.PosList[face.Idx[0]], nodeWorld);
        KdVector3 p1 = KdVector3::Transform(md.Vertex.PosList[face.Idx[1]], nodeWorld);
        KdVector3 p2 = KdVector3::Transform(md.Vertex.PosList[face.Idx[2]], nodeWorld);

        // ★ ボクセル中心からの相対座標に変換してAABBテスト
        KdVector3 lp0 = p0 - center;
        KdVector3 lp1 = p1 - center;
        KdVector3 lp2 = p2 - center;

        KdVector3 dummy;
        if (KdMath::CheckTriangleVsBox(lp0, lp1, lp2, half, dummy))
        {
            return true;
        }
    }
    return false;
}

std::vector<Voxel> VoxelizeMesh_AABB(
    const KdVector3& minPos,
    const KdVector3& maxPos,
    float voxelSize,
    const KdMatrix& world)
{
    std::vector<Voxel> out;

    KdVector3 size = maxPos - minPos;

    int nx = (int)(size.x / voxelSize);
    int ny = (int)(size.y / voxelSize);
    int nz = (int)(size.z / voxelSize);

    if (nx <= 0 || ny <= 0 || nz <= 0)
        return out;

    out.reserve(nx * ny * nz);

    for (int x = 0; x < nx; x++)
        for (int y = 0; y < ny; y++)
            for (int z = 0; z < nz; z++)
            {
                KdVector3 localCenter(
                    minPos.x + x * voxelSize + voxelSize * 0.5f,
                    minPos.y + y * voxelSize + voxelSize * 0.5f,
                    minPos.z + z * voxelSize + voxelSize * 0.5f
                );

                KdVector3 worldCenter = KdVector3::Transform(localCenter, world);

                Voxel v;
                v.center = worldCenter;
                v.size = voxelSize;

                out.push_back(v);
            }

    return out;
}

std::vector<Voxel> VoxelizeMesh_ChunkedAABB(
    const KdVector3& minPos,
    const KdVector3& maxPos,
    float voxelSize,
    float chunkSize,
    const KdMatrix& world)
{
    std::vector<Voxel> out;

    KdVector3 size = maxPos - minPos;

    int chunkX = (int)std::ceil(size.x / chunkSize);
    int chunkY = (int)std::ceil(size.y / chunkSize);
    int chunkZ = (int)std::ceil(size.z / chunkSize);

    for (int cx = 0; cx < chunkX; cx++)
        for (int cy = 0; cy < chunkY; cy++)
            for (int cz = 0; cz < chunkZ; cz++)
            {
                KdVector3 cMin(
                    minPos.x + cx * chunkSize,
                    minPos.y + cy * chunkSize,
                    minPos.z + cz * chunkSize
                );

                KdVector3 cMax(
                    std::min(cMin.x + chunkSize, maxPos.x),
                    std::min(cMin.y + chunkSize, maxPos.y),
                    std::min(cMin.z + chunkSize, maxPos.z)
                );

                KdVector3 cSize = cMax - cMin;

                int nx = (int)(cSize.x / voxelSize);
                int ny = (int)(cSize.y / voxelSize);
                int nz = (int)(cSize.z / voxelSize);

                if (nx <= 0 || ny <= 0 || nz <= 0) continue;

                for (int x = 0; x < nx; x++)
                    for (int y = 0; y < ny; y++)
                        for (int z = 0; z < nz; z++)
                        {
                            KdVector3 localCenter(
                                cMin.x + x * voxelSize + voxelSize * 0.5f,
                                cMin.y + y * voxelSize + voxelSize * 0.5f,
                                cMin.z + z * voxelSize + voxelSize * 0.5f
                            );

                            KdVector3 worldCenter = KdVector3::Transform(localCenter, world);

                            Voxel v;
                            v.center = worldCenter;
                            v.size = voxelSize;

                            out.push_back(v);
                        }
            }

    return out;
}

std::vector<Voxel> VoxelizeMesh_ChunkedAABB_Range(
    const KdVector3& minPos,
    const KdVector3& maxPos,
    float voxelSize,
    float chunkSize,
    const KdVector3& playerPos,
    float activeRange,
    const KdMatrix& nodeWorld,
    const KdVector4& color,
    int materialIndex,
    const KdModelData::MeshData& md)
{
    std::vector<Voxel> result;

    if (voxelSize <= 0.0f || chunkSize <= 0.0f) return result;

    KdVector3 mapSize = maxPos - minPos;
    if (mapSize.x <= 0.0f || mapSize.y <= 0.0f || mapSize.z <= 0.0f) return result;

    // ============================================================
    // ★ X/Y/Z それぞれで独立したボクセルサイズを計算する
    //    目標分割数は各軸の長さの比率から決める
    // ============================================================
    // 最長辺を基準にして分割数を決める
    float maxLen = std::max({ mapSize.x, mapSize.y, mapSize.z });
    int   divBase = std::max(1, (int)std::round(maxLen / voxelSize));

    // 各軸の分割数（最長辺をdivBase分割、他の軸は比率で決める）
    int divX = std::max(1, (int)std::round(mapSize.x / voxelSize));
    int divY = std::max(1, (int)std::round(mapSize.y / voxelSize));
    int divZ = std::max(1, (int)std::round(mapSize.z / voxelSize));

    // ★ 各軸の実際のボクセルサイズ（軸ごとに異なる）
    float sizeX = mapSize.x / divX;
    float sizeY = mapSize.y / divY;
    float sizeZ = mapSize.z / divZ;

    {
        char buf[256];
        sprintf_s(buf,
            "[Voxelizer] divX=%d divY=%d divZ=%d "
            "sizeX=%.2f sizeY=%.2f sizeZ=%.2f\n",
            divX, divY, divZ, sizeX, sizeY, sizeZ);
        OutputDebugStringA(buf);
    }

    // ============================================================
    // ★ チャンク単位でループ（activeRangeによる絞り込み）
    // ============================================================
    float chunkSizeX = sizeX * std::max(1, (int)std::round(chunkSize / sizeX));
    float chunkSizeY = sizeY * std::max(1, (int)std::round(chunkSize / sizeY));
    float chunkSizeZ = sizeZ * std::max(1, (int)std::round(chunkSize / sizeZ));

    int cxCount = std::max(1, (int)std::ceil(mapSize.x / chunkSizeX));
    int cyCount = std::max(1, (int)std::ceil(mapSize.y / chunkSizeY));
    int czCount = std::max(1, (int)std::ceil(mapSize.z / chunkSizeZ));

    for (int cx = 0; cx < cxCount; cx++)
        for (int cy = 0; cy < cyCount; cy++)
            for (int cz = 0; cz < czCount; cz++)
            {
                KdVector3 chunkMin(
                    minPos.x + cx * chunkSizeX,
                    minPos.y + cy * chunkSizeY,
                    minPos.z + cz * chunkSizeZ);
                KdVector3 chunkMax(
                    std::min(chunkMin.x + chunkSizeX, maxPos.x),
                    std::min(chunkMin.y + chunkSizeY, maxPos.y),
                    std::min(chunkMin.z + chunkSizeZ, maxPos.z));
                KdVector3 chunkCenter = (chunkMin + chunkMax) * 0.5f;

                // ★ activeRangeチェック
                float dist = (chunkCenter - playerPos).Length();
                if (dist > activeRange) continue;

                // ★ このチャンク内のボクセル数を計算
                int vxCount = std::max(1, (int)std::round((chunkMax.x - chunkMin.x) / sizeX));
                int vyCount = std::max(1, (int)std::round((chunkMax.y - chunkMin.y) / sizeY));
                int vzCount = std::max(1, (int)std::round((chunkMax.z - chunkMin.z) / sizeZ));

                for (int vx = 0; vx < vxCount; vx++)
                    for (int vy = 0; vy < vyCount; vy++)
                        for (int vz = 0; vz < vzCount; vz++)
                        {
                            // ★ ボクセルの中心座標（各軸独立のサイズ）
                            KdVector3 center(
                                chunkMin.x + (vx + 0.5f) * sizeX,
                                chunkMin.y + (vy + 0.5f) * sizeY,
                                chunkMin.z + (vz + 0.5f) * sizeZ);

                            // ★ メッシュと交差するかチェック
                            //    各軸独立サイズのAABBで判定
                            KdVector3 half(sizeX * 0.5f, sizeY * 0.5f, sizeZ * 0.5f);
                            bool hit = false;

                            for (const auto& face : md.FaceDatas)
                            {
                                KdVector3 p0 = KdVector3::Transform(
                                    md.Vertex.PosList[face.Idx[0]], nodeWorld);
                                KdVector3 p1 = KdVector3::Transform(
                                    md.Vertex.PosList[face.Idx[1]], nodeWorld);
                                KdVector3 p2 = KdVector3::Transform(
                                    md.Vertex.PosList[face.Idx[2]], nodeWorld);

                                KdVector3 lp0 = p0 - center;
                                KdVector3 lp1 = p1 - center;
                                KdVector3 lp2 = p2 - center;

                                KdVector3 dummy;
                                if (KdMath::CheckTriangleVsBox(lp0, lp1, lp2, half, dummy))
                                {
                                    hit = true;
                                    break;
                                }
                            }

                            if (!hit) continue;

                            Voxel v;
                            v.center = center;
                            v.size = std::max({ sizeX, sizeY, sizeZ }); // ★ 代表サイズは最大辺
                            v.aabbMin = center - half; // ★ 実際のAABBを保持
                            v.aabbMax = center + half;
                            v.color = color;
                            v.materialIndex = materialIndex;
                            v.isDestroyed = false;
                            result.push_back(v);
                        }
            }

    return result;
}

bool RayIntersectTriangle(
    const KdVector3& rayOrigin,
    const KdVector3& rayDir,
    const KdVector3& v0,
    const KdVector3& v1,
    const KdVector3& v2,
    float& outDist)
{
    const float EPSILON = 1e-6f;

    KdVector3 edge1 = v1 - v0;
    KdVector3 edge2 = v2 - v0;

    KdVector3 h = rayDir.Cross(edge2);
    float a = edge1.Dot(h);
    if (fabsf(a) < EPSILON) return false;

    float f = 1.0f / a;
    KdVector3 s = rayOrigin - v0;
    float u = f * s.Dot(h);
    if (u < 0.0f || u > 1.0f) return false;

    KdVector3 q = s.Cross(edge1);
    float v = f * rayDir.Dot(q);
    if (v < 0.0f || u + v > 1.0f) return false;

    float t = f * edge2.Dot(q);
    if (t > EPSILON)
    {
        outDist = t;
        return true;
    }
    return false;
}

bool IsVoxelInsideMesh(
    const KdVector3& centerLocal,
    float voxelSize,
    const KdModelData::MeshData& md)
{
    KdVector3 rayDir = { 1,0,0 };
    float rayRange = voxelSize * 100.0f;

    int hitCount = 0;

    for (const auto& face : md.FaceDatas)
    {
        const KdVector3& v0 = md.Vertex.PosList[face.Idx[0]];
        const KdVector3& v1 = md.Vertex.PosList[face.Idx[1]];
        const KdVector3& v2 = md.Vertex.PosList[face.Idx[2]];

        float dist;
        if (RayIntersectTriangle(centerLocal, rayDir, v0, v1, v2, dist))
        {
            if (dist >= 0 && dist <= rayRange)
                hitCount++;
        }
    }

    return (hitCount % 2) == 1;
}

std::vector<Voxel> VoxelizeMesh(
    const KdModelData::MeshData& md,
    float voxelSize,
    const KdMatrix& world)
{
    std::vector<Voxel> out;

    if (md.Vertex.PosList.empty()) return out;

    KdVector3 min(FLT_MAX, FLT_MAX, FLT_MAX);
    KdVector3 max(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    for (const auto& p : md.Vertex.PosList)
    {
        min = KdVector3::Min(min, p);
        max = KdVector3::Max(max, p);
    }

    for (float x = min.x; x < max.x; x += voxelSize)
        for (float y = min.y; y < max.y; y += voxelSize)
            for (float z = min.z; z < max.z; z += voxelSize)
            {
                KdVector3 centerLocal = {
                    x + voxelSize * 0.5f,
                    y + voxelSize * 0.5f,
                    z + voxelSize * 0.5f
                };

                KdVector3 centerWorld = KdVector3::Transform(centerLocal, world);

                Voxel v;
                v.center = centerWorld;
                v.size = voxelSize;

                out.push_back(v);
            }

    return out;
}

bool IsVoxelHitMesh(
    const KdVector3& center,
    float size,
    const KdModelData::MeshData& md,
    const KdMatrix& world)
{
    KdVector3 ext(size * 0.5f);

    for (const auto& face : md.FaceDatas)
    {
        KdVector3 p0 = KdVector3::Transform(md.Vertex.PosList[face.Idx[0]], world);
        KdVector3 p1 = KdVector3::Transform(md.Vertex.PosList[face.Idx[1]], world);
        KdVector3 p2 = KdVector3::Transform(md.Vertex.PosList[face.Idx[2]], world);

        KdVector3 push;
        if (KdMath::CheckTriangleVsBox(
            p0, p1, p2,
            KdMatrix::CreateTranslation(center),
            KdVector3::Zero,
            ext,
            push))
        {
            return true;
        }
    }
    return false;
}

void AddCubeToMesh(
    KdModelData::MeshData& mesh,
    const KdVector3& center,
    float size,
    const KdVector4& color)
{
    float h = size * 0.5f;

    KdVector3 p[8] =
    {
        {center.x - h, center.y - h, center.z - h},
        {center.x + h, center.y - h, center.z - h},
        {center.x + h, center.y + h, center.z - h},
        {center.x - h, center.y + h, center.z - h},
        {center.x - h, center.y - h, center.z + h},
        {center.x + h, center.y - h, center.z + h},
        {center.x + h, center.y + h, center.z + h},
        {center.x - h, center.y + h, center.z + h},
    };

    int idx[36] =
    {
        0,1,2, 0,2,3,
        1,5,6, 1,6,2,
        5,4,7, 5,7,6,
        4,0,3, 4,3,7,
        3,2,6, 3,6,7,
        4,5,1, 4,1,0
    };

    KdVector3 faceNormals[6] =
    {
        { 0,  0, -1 },
        { 1,  0,  0 },
        { 0,  0,  1 },
        { -1, 0,  0 },
        { 0,  1,  0 },
        { 0, -1,  0 },
    };

    KdVector2 faceUVs[6] =
    {
        {0, 0}, {1, 0}, {1, 1},
        {0, 0}, {1, 1}, {0, 1},
    };

    uint32_t packed = PackColor(color);

    for (int i = 0; i < 36; i++)
    {
        int faceIdx = i / 6;

        mesh.Vertex.PosList.push_back(p[idx[i]]);
        mesh.Vertex.ColorList.push_back(packed);
        mesh.Vertex.NormalList.push_back(faceNormals[faceIdx]);
        mesh.Vertex.UVList.push_back(faceUVs[i % 6]);
    }
}
