#pragma once
#include "1_Framework/KdGameObject.h"
#include "2_CoreSystem/Math/KdMath.h"
#include "2_CoreSystem/Graphics/KdMesh.h"
#include "2_CoreSystem/Graphics/KdMeshLoader.h"

class KdModelData;
struct Voxel {
    KdVector3 center;
    KdVector3 localCenter;
    float     size;
    bool      isDestroyed = false;
    int       counter = 1;

    int       nodeIndex = -1;
    int       groupIndex = -1;
    int       gx = 0, gy = 0, gz = 0;  
    KdVector4 color = { 1,1,0,0.5f };
    int       materialIndex = -1;
    KdVector3 aabbMin = { 0,0,0 };
    KdVector3 aabbMax = { FLT_MAX,FLT_MAX,FLT_MAX };
    bool      isAttracted = false;
    KdRefGameObject pieceObj;
    std::string nodeName;
};

static bool TriangleIntersectsVoxel(
    const KdVector3& center,
    float size,
    const KdVector3& p0,
    const KdVector3& p1,
    const KdVector3& p2)
{
    KdVector3 ext(size * 0.5f);

    KdVector3 dummyPush;
    return KdMath::CheckTriangleVsBox(
        p0, p1, p2,
        KdMatrix::CreateTranslation(center), // Åö ÉèÅ[ÉãÉhç¿ïWÇ…çáÇÌÇπÇÈ
        KdVector3::Zero,
        ext,
        dummyPush);
}

inline uint32_t PackColor(const KdVector4& c)
{
    uint8_t r = (uint8_t)(c.x * 255.0f);
    uint8_t g = (uint8_t)(c.y * 255.0f);
    uint8_t b = (uint8_t)(c.z * 255.0f);
    uint8_t a = (uint8_t)(c.w * 255.0f);

    return (a << 24) | (r << 16) | (g << 8) | b;
}

bool MeshIntersectsVoxel(
    const KdVector3& center,
    float size,
    const KdModelData::MeshData& md,
    const KdMatrix& nodeWorld);

std::vector<Voxel> VoxelizeMesh_AABB(
    const KdVector3& minPos,
    const KdVector3& maxPos,
    float voxelSize,
    const KdMatrix& world);

std::vector<Voxel> VoxelizeMesh_ChunkedAABB(
    const KdVector3& minPos,
    const KdVector3& maxPos,
    float voxelSize,
    float chunkSize,
    const KdMatrix& world);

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
    const KdModelData::MeshData& md);

bool RayIntersectTriangle(
    const KdVector3& rayOrigin,
    const KdVector3& rayDir,
    const KdVector3& v0,
    const KdVector3& v1,
    const KdVector3& v2,
    float& outDist);

bool IsVoxelInsideMesh(
    const KdVector3& centerLocal,
    float voxelSize,
    const KdModelData::MeshData& md);

std::vector<Voxel> VoxelizeMesh(
    const KdModelData::MeshData& md,
    float voxelSize,
    const KdMatrix& world);

bool IsVoxelHitMesh(
    const KdVector3& center,
    float size,
    const KdModelData::MeshData& md,
    const KdMatrix& world);

void AddCubeToMesh(
    KdModelData::MeshData& mesh,
    const KdVector3& center,
    float size,
    const KdVector4& color);
