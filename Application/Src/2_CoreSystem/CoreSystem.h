#pragma once

// エディターモードか否か
#ifndef _EDITOR_MODE_
#define _EDITOR_MODE_
#endif

// ComPtr短縮名
using Microsoft::WRL::ComPtr;

// 文字コード変換
#include "Utilities/strconv.h"

// GUID
#include "Utilities/KdGuid.h"

#include "KdObject.h"

// JSON(N・ローマン)
#include "nlohmann/KdJsonUtility.h"

// クラスアセンブリ
#include "ClassAssembly/KdClassAssembly.h"

// DirectX
#include "Graphics/KdDirectX.h"

// Audio
#include "Audio/KdAudio.h"

// Math
#include "Math/KdMath.h"
#include "Math/KdEase.h"


// Graphics 
#include "Graphics/KdDirect3D.h"
#include "Graphics/KdBuffer.h"
#include "Graphics/KdTexture.h"
#include "Graphics/KdMesh.h"

#include "Graphics/KdGraphicsData.h"

#include "Graphics/Shader/KdMaterial.h"
#include "Graphics/Shader/KdShaderManager.h"

#include "Graphics/KdPolygon.h"

// Font
#include "Graphics/KdFont.h"


// Asset管理
#include "ResourceManager/KdResourceManager.h"
#include "ResourceManager/KdAssetManager.h"


// 文字列操作
#include "Utilities/KdStringUtility.h"
// 乱数
#include "Utilities/KdRandom.h"
