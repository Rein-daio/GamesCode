#pragma once
//==========================================================
// KdVoxelGroup
//
// ボクセルの「グループ割り当て」と「グループ別メッシュ生成」。
//
//   グループ == ボクセルグリッドの1セル
//   三角形はセル境界で正確に切断し、各断片を属するセルのグループへ入れる。
//
// 旧方式（重心で1ボクセルへ割り当て）で起きていた
//   ・ボクセルをまたぐ三角形が丸ごと消える／残る
//   ・大きい三角形が最初の破壊以降に消える
//   ・非立方体グリッドで複数ボクセルが同じグループになる
// をすべて解消する。
//
// ※ヘッダオンリー。Voxel / KdModelData::MeshData のみに依存する。
//==========================================================
#include "2_CoreSystem/Utilities/KdVoxelUtility.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace KdVoxelGroup
{
	// メッシュのキー = group * kKeyStride + materialIndex
	constexpr int kKeyStride = 1000;
	// どのボクセルにも属さない面（範囲外のチャンクなど）を入れる常時表示グループ
	constexpr int kStaticGroup = 1000000;

	inline int MakeKey(int group, int materialIndex)
	{
		const int m = std::clamp(materialIndex, 0, kKeyStride - 1);
		return group * kKeyStride + m;
	}

	//------------------------------------------------------
	// ボクセルの実AABB（aabbMin/Max 未設定なら center ± size/2）
	//------------------------------------------------------
	inline void GetVoxelBounds(const Voxel& v, KdVector3& outMin, KdVector3& outMax)
	{
		const bool valid =
			v.aabbMax.x < FLT_MAX * 0.5f && v.aabbMax.y < FLT_MAX * 0.5f && v.aabbMax.z < FLT_MAX * 0.5f &&
			v.aabbMax.x > v.aabbMin.x && v.aabbMax.y > v.aabbMin.y && v.aabbMax.z > v.aabbMin.z;
		if (valid)
		{
			outMin = v.aabbMin;
			outMax = v.aabbMax;
			return;
		}
		const float h = v.size * 0.5f;
		outMin = v.center - KdVector3(h, h, h);
		outMax = v.center + KdVector3(h, h, h);
	}

	// 整数セル座標 → 64bitキー（各軸21bit）
	inline uint64_t PackCell(int x, int y, int z)
	{
		constexpr int64_t kOffset = 1 << 20;
		constexpr uint64_t kMask = (1ull << 21) - 1;
		return ((uint64_t)((int64_t)x + kOffset) & kMask) << 42
			| ((uint64_t)((int64_t)y + kOffset) & kMask) << 21
			| ((uint64_t)((int64_t)z + kOffset) & kMask);
	}

	//------------------------------------------------------
	// グループ割り当て
	//   ・ノードごとに、そのノードのボクセル最小角を原点にして整数セル座標(gx,gy,gz)を決める
	//   ・同じセルのボクセル（マテリアル違いで重複する）は同じグループにする
	//   ・groupIndex はノード内で 0 から連番
	//------------------------------------------------------
	inline void AssignGroups(std::vector<Voxel>& voxels)
	{
		std::unordered_map<int, KdVector3> nodeOrigin;
		for (const auto& v : voxels)
		{
			KdVector3 mn, mx;
			GetVoxelBounds(v, mn, mx);
			auto it = nodeOrigin.find(v.nodeIndex);
			if (it == nodeOrigin.end()) nodeOrigin.emplace(v.nodeIndex, mn);
			else it->second = KdVector3(std::min(it->second.x, mn.x), std::min(it->second.y, mn.y), std::min(it->second.z, mn.z));
		}

		std::unordered_map<int, std::unordered_map<uint64_t, int>> cellToGroup;
		std::unordered_map<int, int> nextGroup;

		for (auto& v : voxels)
		{
			KdVector3 mn, mx;
			GetVoxelBounds(v, mn, mx);
			const KdVector3 o = nodeOrigin[v.nodeIndex];

			v.gx = (int)std::lround((mn.x - o.x) / (mx.x - mn.x));
			v.gy = (int)std::lround((mn.y - o.y) / (mx.y - mn.y));
			v.gz = (int)std::lround((mn.z - o.z) / (mx.z - mn.z));

			auto& map = cellToGroup[v.nodeIndex];
			const uint64_t key = PackCell(v.gx, v.gy, v.gz);
			auto it = map.find(key);
			if (it == map.end())
			{
				const int g = nextGroup[v.nodeIndex]++;
				map.emplace(key, g);
				v.groupIndex = g;
			}
			else
			{
				v.groupIndex = it->second;
			}
		}
	}

	namespace detail
	{
		// クリップ中の頂点：ワールド座標 + 元三角形に対する重心座標
		struct ClipVert
		{
			KdVector3 p;
			float     b[3];
		};

		// 凸多角形（三角形を6平面で切っても最大9頂点）
		struct Poly
		{
			std::array<ClipVert, 12> v;
			int n = 0;
		};

		inline float Axis(const KdVector3& p, int axis) { return axis == 0 ? p.x : (axis == 1 ? p.y : p.z); }

		inline ClipVert Lerp(const ClipVert& a, const ClipVert& b, float t)
		{
			ClipVert r;
			r.p = a.p + (b.p - a.p) * t;
			for (int i = 0; i < 3; i++) r.b[i] = a.b[i] + (b.b[i] - a.b[i]) * t;
			return r;
		}

		// 平面 axis = c で lo(<=c) と hi(>=c) に分割する
		inline void Split(const Poly& in, int axis, float c, Poly& lo, Poly& hi)
		{
			lo.n = hi.n = 0;
			for (int i = 0; i < in.n; i++)
			{
				const ClipVert& a = in.v[i];
				const ClipVert& b = in.v[(i + 1) % in.n];
				const float da = Axis(a.p, axis) - c;
				const float db = Axis(b.p, axis) - c;

				if (da <= 0.0f) lo.v[lo.n++] = a;
				if (da >= 0.0f) hi.v[hi.n++] = a;

				if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f))
				{
					ClipVert m = Lerp(a, b, da / (da - db));
					// 平面上に正確に載せる（隣のセルと割れ目ができないように）
					if (axis == 0) m.p.x = c; else if (axis == 1) m.p.y = c; else m.p.z = c;
					lo.v[lo.n++] = m;
					hi.v[hi.n++] = m;
				}
			}
		}

		inline float PolyAreaSq(const Poly& p)
		{
			if (p.n < 3) return 0.0f;
			KdVector3 sum(0, 0, 0);
			for (int i = 1; i + 1 < p.n; i++)
			{
				sum = sum + (p.v[i].p - p.v[0].p).Cross(p.v[i + 1].p - p.v[0].p);
			}
			return sum.LengthSquared();
		}

		struct Grid
		{
			KdVector3 origin;   // セル(0,0,0)の最小角
			KdVector3 cell;     // 各軸のセル幅
			std::unordered_map<uint64_t, int> cellToGroup;
		};

		// 1頂点（重心座標から補間）を出力メッシュへ追加
		inline void EmitVertex(KdModelData::MeshData& dst, const KdModelData::MeshData& src,
			const KdModelData::FaceData& face, const float b[3])
		{
			const auto& sv = src.Vertex;
			auto& dv = dst.Vertex;

			KdVector3 pos(0, 0, 0);
			for (int i = 0; i < 3; i++) pos = pos + sv.PosList[face.Idx[i]] * b[i];
			dv.PosList.push_back(pos);

			if (!sv.NormalList.empty())
			{
				KdVector3 n(0, 0, 0);
				for (int i = 0; i < 3; i++) n = n + sv.NormalList[face.Idx[i]] * b[i];
				if (n.LengthSquared() > 1e-12f) n.Normalize();
				dv.NormalList.push_back(n);
			}
			if (!sv.TangentList.empty())
			{
				KdVector3 t(0, 0, 0);
				for (int i = 0; i < 3; i++) t = t + sv.TangentList[face.Idx[i]] * b[i];
				if (t.LengthSquared() > 1e-12f) t.Normalize();
				dv.TangentList.push_back(t);
			}

			KdVector2 uv(0, 0);
			for (int i = 0; i < 3; i++)
			{
				const uint32_t idx = face.Idx[i];
				const KdVector2 u = idx < sv.UVList.size() ? sv.UVList[idx] : KdVector2(0, 0);
				uv.x += u.x * b[i];
				uv.y += u.y * b[i];
			}
			dv.UVList.push_back(uv);

			// 頂点カラーはチャンネルごとに補間
			float ch[4] = { 0, 0, 0, 0 };
			for (int i = 0; i < 3; i++)
			{
				const uint32_t idx = face.Idx[i];
				const uint32_t c = idx < sv.ColorList.size() ? sv.ColorList[idx] : 0xFFFFFFFFu;
				for (int k = 0; k < 4; k++) ch[k] += (float)((c >> (8 * k)) & 0xFF) * b[i];
			}
			uint32_t packed = 0;
			for (int k = 0; k < 4; k++)
			{
				const uint32_t q = (uint32_t)std::clamp((int)std::lround(ch[k]), 0, 255);
				packed |= q << (8 * k);
			}
			dv.ColorList.push_back(packed);
		}

		inline int EmitPoly(KdModelData::MeshData& dst, const KdModelData::MeshData& src,
			const KdModelData::FaceData& face, const Poly& poly)
		{
			for (int i = 1; i + 1 < poly.n; i++)
			{
				const uint32_t base = (uint32_t)dst.Vertex.PosList.size();
				EmitVertex(dst, src, face, poly.v[0].b);
				EmitVertex(dst, src, face, poly.v[i].b);
				EmitVertex(dst, src, face, poly.v[i + 1].b);

				KdModelData::FaceData f;
				f.Idx[0] = base;
				f.Idx[1] = base + 1;
				f.Idx[2] = base + 2;
				dst.FaceDatas.push_back(f);
			}
			return poly.n >= 3 ? poly.n - 2 : 0;
		}

		inline KdModelData::MeshData& GetGroupMesh(
			std::unordered_map<int, KdModelData::MeshData>& out, int group, const KdModelData::MeshData& src)
		{
			auto& gm = out[MakeKey(group, src.MaterialIndex)];
			gm.MaterialIndex = src.MaterialIndex;
			return gm;
		}
	}

	//------------------------------------------------------
	// 1ノード分のグループ別メッシュを作る
	//   voxels    : そのノードのボクセル（AssignGroups 済み）
	//   srcMeshes : ノードの元メッシュ（ノードローカル座標）
	//   nodeWorld : ノードローカル → ワールド（ボクセルはワールド座標）
	//   out       : key(group*kKeyStride+material) → MeshData（頂点はノードローカル座標のまま）
	//   戻り値    : 生成した面数
	//------------------------------------------------------
	inline int BuildGroupMeshes(
		const std::vector<Voxel>& voxels,
		const std::vector<KdModelData::MeshData>& srcMeshes,
		const KdMatrix& nodeWorld,
		std::unordered_map<int, KdModelData::MeshData>& out)
	{
		using namespace detail;

		out.clear();
		if (voxels.empty() || srcMeshes.empty()) return 0;

		// セル格子を復元（gx,gy,gz と実AABBから原点・セル幅を逆算）
		Grid grid;
		{
			const Voxel& v0 = voxels.front();
			KdVector3 mn, mx;
			GetVoxelBounds(v0, mn, mx);
			grid.cell = mx - mn;
			grid.origin = KdVector3(mn.x - v0.gx * grid.cell.x, mn.y - v0.gy * grid.cell.y, mn.z - v0.gz * grid.cell.z);
		}
		for (const auto& v : voxels)
		{
			grid.cellToGroup.emplace(PackCell(v.gx, v.gy, v.gz), v.groupIndex);
		}

		auto findGroup = [&](int x, int y, int z) -> int
			{
				auto it = grid.cellToGroup.find(PackCell(x, y, z));
				return it == grid.cellToGroup.end() ? -1 : it->second;
			};

		// [Fix] ノードAABBの外周ぴったりにある面（例：一番高い屋根の上面）は、
		// セル番号がグリッドの1つ外側（floor(div) == div）になり、そこにはボクセルが無い。
		// 以前はそれらが kStaticGroup に入って永遠に壊せなかった。
		// ちょうどのセルにボクセルが無いときは、1セル以内で一番近いボクセルのセルを使う。
		auto findGroupNear = [&](int x, int y, int z) -> int
			{
				int g = findGroup(x, y, z);
				if (g >= 0) return g;
				for (int dz = -1; dz <= 1; dz++)
					for (int dy = -1; dy <= 1; dy++)
						for (int dx = -1; dx <= 1; dx++)
						{
							if (dx == 0 && dy == 0 && dz == 0) continue;
							g = findGroup(x + dx, y + dy, z + dz);
							if (g >= 0) return g;
						}
				return -1;
			};

		const float minAreaSq = [&]
			{
				const float c = std::max({ grid.cell.x, grid.cell.y, grid.cell.z });
				const float a = c * c * 1e-7f;
				return a * a * 4.0f; // 外積長の2乗 = (2*面積)^2
			}();

		int faceCount = 0;

		for (const auto& src : srcMeshes)
		{
			const auto& verts = src.Vertex.PosList;

			for (const auto& face : src.FaceDatas)
			{
				if (face.Idx[0] >= verts.size() || face.Idx[1] >= verts.size() || face.Idx[2] >= verts.size()) continue;

				Poly tri;
				tri.n = 3;
				for (int i = 0; i < 3; i++)
				{
					tri.v[i].p = KdVector3::Transform(verts[face.Idx[i]], nodeWorld);
					tri.v[i].b[0] = tri.v[i].b[1] = tri.v[i].b[2] = 0.0f;
					tri.v[i].b[i] = 1.0f;
				}

				// 三角形が跨ぐセル範囲
				const KdVector3 tmin = KdVector3::Min(tri.v[0].p, KdVector3::Min(tri.v[1].p, tri.v[2].p));
				const KdVector3 tmax = KdVector3::Max(tri.v[0].p, KdVector3::Max(tri.v[1].p, tri.v[2].p));
				const int lo[3] = {
					(int)std::floor((tmin.x - grid.origin.x) / grid.cell.x),
					(int)std::floor((tmin.y - grid.origin.y) / grid.cell.y),
					(int)std::floor((tmin.z - grid.origin.z) / grid.cell.z) };
				const int hi[3] = {
					(int)std::floor((tmax.x - grid.origin.x) / grid.cell.x),
					(int)std::floor((tmax.y - grid.origin.y) / grid.cell.y),
					(int)std::floor((tmax.z - grid.origin.z) / grid.cell.z) };

				// 範囲内にボクセルがあるか
				bool anyVoxel = false;
				for (int z = lo[2]; z <= hi[2] && !anyVoxel; z++)
					for (int y = lo[1]; y <= hi[1] && !anyVoxel; y++)
						for (int x = lo[0]; x <= hi[0] && !anyVoxel; x++)
							anyVoxel = findGroup(x, y, z) >= 0;

				if (!anyVoxel)
				{
					// [Fix] 外周の面：一番近いボクセルのセルへ入れる（近くに無いときだけ常時表示）
					int ng = findGroupNear(lo[0], lo[1], lo[2]);
					if (ng < 0) ng = findGroupNear(hi[0], hi[1], hi[2]);
					faceCount += EmitPoly(GetGroupMesh(out, ng >= 0 ? ng : kStaticGroup, src), src, face, tri);
					continue;
				}

				// 1セルに収まるなら切断不要
				if (lo[0] == hi[0] && lo[1] == hi[1] && lo[2] == hi[2])
				{
					faceCount += EmitPoly(GetGroupMesh(out, findGroup(lo[0], lo[1], lo[2]), src), src, face, tri);
					continue;
				}

				// X → Y → Z の順にスラブへ切り分ける
				auto cut = [&](const Poly& in, int axis, int from, int to, auto&& sink)
					{
						Poly rest = in;
						for (int i = from; i < to; i++)
						{
							const float plane = Axis(grid.origin, axis) + (float)(i + 1) * Axis(grid.cell, axis);
							Poly a, b;
							Split(rest, axis, plane, a, b);
							sink(i, a);
							rest = b;
						}
						sink(to, rest);
					};

				cut(tri, 0, lo[0], hi[0], [&](int ix, const Poly& px)
					{
						if (px.n < 3) return;
						cut(px, 1, lo[1], hi[1], [&](int iy, const Poly& py)
							{
								if (py.n < 3) return;
								cut(py, 2, lo[2], hi[2], [&](int iz, const Poly& pz)
									{
										if (pz.n < 3 || PolyAreaSq(pz) < minAreaSq) return;

										int g = findGroup(ix, iy, iz);
										if (g < 0) g = findGroupNear(ix, iy, iz); // [Fix] 外周の断片
										if (g < 0) g = kStaticGroup;
										faceCount += EmitPoly(GetGroupMesh(out, g, src), src, face, pz);
									});
							});
					});
			}
		}

		return faceCount;
	}
}