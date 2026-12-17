#pragma once
//==========================================================
// KdVoxelDebris
//
// 壊れたセルの「実メッシュ」を、個別の破片オブジェクト用ジオメトリに変換する。
//
//   1. セルの三角形（建物の外壁の一部）をワールド座標で集める
//   2. セル内にランダムな種点を置き、ボロノイ分割（垂直二等分面でのポリゴンクリップ）で
//      表面を数個の破片に割る。UV・法線・頂点カラーは重心座標で補間するので
//      元のテクスチャ・見た目がそのまま残る
//   3. 各破片ポリゴンを内側へ押し出して「厚みのある欠片」にする（裏面＋側面を追加）
//   4. 破片ごとに重心を原点へ移し、マテリアル別の MeshData にまとめる
//
// ※ヘッダオンリー。MeshData と KdVector3 のみに依存する。
// ※処理は重い（三角形数 × 破片数²）ため、呼び出し側で1フレームの生成数を制限すること。
//==========================================================
#include "2_CoreSystem/Utilities/KdVoxelUtility.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <map>
#include <unordered_map>
#include <vector>

namespace KdVoxelDebris
{
	// 1破片あたりの最大破片数（クリップ配列の上限から決まる）
	constexpr int kMaxShards = 12;

	//------------------------------------------------------
	// 入力三角形（ワールド座標）
	//------------------------------------------------------
	struct SrcTri
	{
		KdVector3 p[3];
		KdVector3 n[3];
		KdVector3 t[3];
		KdVector2 uv[3];
		uint32_t  col[3] = { 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu };
		uint32_t  material = 0;
		bool      hasNormal = false;
		bool      hasTangent = false;
	};

	struct Params
	{
		int      shardCount = 6;          // 1セルを何個に割るか（1〜kMaxShards）
		float    thicknessRatio = 0.30f;  // 破片の厚み = セルの大きさ × この値
		float    minAreaRatio = 0.01f;    // これ未満（セル面積比）の極小破片は捨てる
		int      clipBudget = 24000;      // 三角形数×破片数² の上限（超えたら破片数を減らす）
		uint32_t seed = 1;
	};

	//------------------------------------------------------
	// 出力：1個の破片
	//------------------------------------------------------
	struct Shard
	{
		KdVector3 center;   // ワールド座標での重心（オブジェクトの原点にする）
		float     radius = 0.0f;
		float     area = 0.0f; // 表面積（外壁側）
		std::vector<KdModelData::MeshData> meshes; // 頂点は center からの相対座標・ワールド向き
	};

	//------------------------------------------------------
	// 元の MeshData をワールド座標の三角形へ変換して追加する
	//   toWorld : MeshData の座標系 → ワールド（等方スケール前提）
	//------------------------------------------------------
	inline void GatherTriangles(const KdModelData::MeshData& src, const KdMatrix& toWorld, std::vector<SrcTri>& out)
	{
		const auto& v = src.Vertex;
		const bool hasN = v.NormalList.size() == v.PosList.size();
		const bool hasT = v.TangentList.size() == v.PosList.size();

		for (const auto& f : src.FaceDatas)
		{
			if (f.Idx[0] >= v.PosList.size() || f.Idx[1] >= v.PosList.size() || f.Idx[2] >= v.PosList.size()) continue;

			SrcTri t;
			t.material = src.MaterialIndex;
			t.hasNormal = hasN;
			t.hasTangent = hasT;
			for (int i = 0; i < 3; i++)
			{
				const uint32_t idx = f.Idx[i];
				t.p[i] = KdVector3::Transform(v.PosList[idx], toWorld);
				if (hasN)
				{
					KdVector3 n = KdVector3::TransformNormal(v.NormalList[idx], toWorld);
					if (n.LengthSquared() > 1e-12f) n.Normalize();
					t.n[i] = n;
				}
				if (hasT)
				{
					KdVector3 tg = KdVector3::TransformNormal(v.TangentList[idx], toWorld);
					if (tg.LengthSquared() > 1e-12f) tg.Normalize();
					t.t[i] = tg;
				}
				t.uv[i] = idx < v.UVList.size() ? v.UVList[idx] : KdVector2(0, 0);
				t.col[i] = idx < v.ColorList.size() ? v.ColorList[idx] : 0xFFFFFFFFu;
			}
			out.push_back(t);
		}
	}

	namespace detail
	{
		constexpr int kPolyMax = 24;

		struct CV { KdVector3 p; float b[3]; };
		struct Poly
		{
			std::array<CV, kPolyMax> v;
			int n = 0;
		};

		struct Rng
		{
			uint32_t s;
			explicit Rng(uint32_t seed) : s(seed ? seed : 0x9E3779B9u) {}
			uint32_t Next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
			float F() { return (float)(Next() & 0xFFFFFF) / (float)0x1000000; } // [0,1)
		};

		inline CV LerpCV(const CV& a, const CV& b, float t)
		{
			CV r;
			r.p = a.p + (b.p - a.p) * t;
			for (int i = 0; i < 3; i++) r.b[i] = a.b[i] + (b.b[i] - a.b[i]) * t;
			return r;
		}

		// dot(p - m, d) <= 0 の側を残す
		inline void ClipHalf(const Poly& in, const KdVector3& m, const KdVector3& d, Poly& out)
		{
			out.n = 0;
			for (int i = 0; i < in.n; i++)
			{
				const CV& a = in.v[i];
				const CV& b = in.v[(i + 1) % in.n];
				const float da = (a.p - m).Dot(d);
				const float db = (b.p - m).Dot(d);

				if (da <= 0.0f && out.n < kPolyMax) out.v[out.n++] = a;
				if (((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) && out.n < kPolyMax)
				{
					out.v[out.n++] = LerpCV(a, b, da / (da - db));
				}
			}
		}

		inline KdVector3 PolyCross(const Poly& p)
		{
			KdVector3 sum(0, 0, 0);
			for (int i = 1; i + 1 < p.n; i++) sum = sum + (p.v[i].p - p.v[0].p).Cross(p.v[i + 1].p - p.v[0].p);
			return sum;
		}

		struct Attr
		{
			KdVector3 n, t;
			KdVector2 uv;
			uint32_t  col = 0xFFFFFFFFu;
		};

		inline Attr Interp(const SrcTri& s, const float b[3])
		{
			Attr a;
			a.n = KdVector3(0, 0, 0);
			a.t = KdVector3(0, 0, 0);
			a.uv = KdVector2(0, 0);
			float ch[4] = { 0, 0, 0, 0 };
			for (int i = 0; i < 3; i++)
			{
				a.n = a.n + s.n[i] * b[i];
				a.t = a.t + s.t[i] * b[i];
				a.uv.x += s.uv[i].x * b[i];
				a.uv.y += s.uv[i].y * b[i];
				for (int k = 0; k < 4; k++) ch[k] += (float)((s.col[i] >> (8 * k)) & 0xFF) * b[i];
			}
			if (a.n.LengthSquared() > 1e-12f) a.n.Normalize();
			if (a.t.LengthSquared() > 1e-12f) a.t.Normalize();
			uint32_t packed = 0;
			for (int k = 0; k < 4; k++) packed |= (uint32_t)std::clamp((int)std::lround(ch[k]), 0, 255) << (8 * k);
			a.col = packed;
			return a;
		}

		// 破片1個分のメッシュ組み立て
		struct Builder
		{
			bool useTangent = false;
			std::map<uint32_t, KdModelData::MeshData> byMaterial;

			KdModelData::MeshData& Mesh(uint32_t material)
			{
				auto& m = byMaterial[material];
				m.MaterialIndex = material;
				return m;
			}

			uint32_t Vertex(KdModelData::MeshData& m, const KdVector3& pos, const Attr& a, const KdVector3& normal)
			{
				auto& v = m.Vertex;
				const uint32_t idx = (uint32_t)v.PosList.size();
				v.PosList.push_back(pos);
				v.UVList.push_back(a.uv);
				v.ColorList.push_back(a.col);
				v.NormalList.push_back(normal);
				if (useTangent) v.TangentList.push_back(a.t);
				return idx;
			}

			static void Tri(KdModelData::MeshData& m, uint32_t a, uint32_t b, uint32_t c)
			{
				KdModelData::FaceData f;
				f.Idx[0] = a; f.Idx[1] = b; f.Idx[2] = c;
				m.FaceDatas.push_back(f);
			}
		};

		struct PolyRef
		{
			Poly poly;
			int  tri = 0;
		};

		struct QKey
		{
			int64_t x, y, z;
			bool operator<(const QKey& o) const
			{
				if (x != o.x) return x < o.x;
				if (y != o.y) return y < o.y;
				return z < o.z;
			}
		};
		inline QKey Quant(const KdVector3& p, float q)
		{
			return { (int64_t)std::llround(p.x / q), (int64_t)std::llround(p.y / q), (int64_t)std::llround(p.z / q) };
		}
	}

	//------------------------------------------------------
	// 本体：三角形群を破片に割る
	//   cellMin/cellMax : セルのワールドAABB（種点の範囲と厚みの基準）
	//------------------------------------------------------
	inline std::vector<Shard> Fracture(const std::vector<SrcTri>& tris, const KdVector3& cellMin, const KdVector3& cellMax, const Params& prm)
	{
		using namespace detail;

		std::vector<Shard> shards;
		if (tris.empty()) return shards;

		const KdVector3 ext = cellMax - cellMin;
		const float cellSize = std::max({ ext.x, ext.y, ext.z });
		if (cellSize <= 0.0f) return shards;

		const float thickness = cellSize * std::max(prm.thicknessRatio, 0.0f);
		const float minArea = cellSize * cellSize * std::max(prm.minAreaRatio, 0.0f);
		const float epsArea = cellSize * cellSize * 1e-7f;
		const float quant = cellSize * 1e-3f;

		// 法線は常に出力する（元に無ければ面法線）。接線は全三角形が持つときだけ出力する
		bool useTangent = true;
		for (const auto& t : tris) useTangent &= t.hasTangent;

		// 破片数（計算量の上限で減らす）
		int K = std::clamp(prm.shardCount, 1, kMaxShards);
		while (K > 1 && (long long)tris.size() * K * K > prm.clipBudget) K--;

		// 種点：best-candidate サンプリングでばらつきを均す
		Rng rng(prm.seed);
		std::vector<KdVector3> seeds;
		for (int i = 0; i < K; i++)
		{
			KdVector3 best = cellMin;
			float bestD = -1.0f;
			const int cand = i == 0 ? 1 : 8;
			for (int c = 0; c < cand; c++)
			{
				const KdVector3 p(cellMin.x + ext.x * rng.F(), cellMin.y + ext.y * rng.F(), cellMin.z + ext.z * rng.F());
				float d = FLT_MAX;
				for (const auto& s : seeds) d = std::min(d, (p - s).LengthSquared());
				if (seeds.empty()) d = 0.0f;
				if (d > bestD) { bestD = d; best = p; }
			}
			seeds.push_back(best);
		}

		// 破片ごとのポリゴン集合
		std::vector<std::vector<PolyRef>> shardPolys(K);
		for (int ti = 0; ti < (int)tris.size(); ti++)
		{
			const SrcTri& s = tris[ti];
			Poly base;
			base.n = 3;
			for (int i = 0; i < 3; i++)
			{
				base.v[i].p = s.p[i];
				base.v[i].b[0] = base.v[i].b[1] = base.v[i].b[2] = 0.0f;
				base.v[i].b[i] = 1.0f;
			}

			for (int k = 0; k < K; k++)
			{
				Poly cur = base, nxt;
				bool ok = true;
				for (int j = 0; j < K && ok; j++)
				{
					if (j == k) continue;
					const KdVector3 m = (seeds[k] + seeds[j]) * 0.5f;
					const KdVector3 d = seeds[j] - seeds[k];
					ClipHalf(cur, m, d, nxt);
					cur = nxt;
					ok = cur.n >= 3;
				}
				if (!ok) continue;
				if (PolyCross(cur).Length() * 0.5f < epsArea) continue;
				shardPolys[k].push_back({ cur, ti });
			}
		}

		// 破片ごとにメッシュを組み立てる
		for (int k = 0; k < K; k++)
		{
			auto& polys = shardPolys[k];
			if (polys.empty()) continue;

			// 面の向き（真の外向き法線）と面積
			struct Face { KdVector3 N; float s; float area; };
			std::vector<Face> faces(polys.size());
			float totalArea = 0.0f;
			KdVector3 centerAcc(0, 0, 0);
			for (size_t i = 0; i < polys.size(); i++)
			{
				const Poly& P = polys[i].poly;
				const SrcTri& s = tris[polys[i].tri];
				const KdVector3 cr = PolyCross(P);
				const float len = cr.Length();
				Face f;
				f.area = len * 0.5f;
				KdVector3 Ng = len > 1e-20f ? cr / len : KdVector3(0, 1, 0);
				f.s = 1.0f;
				if (s.hasNormal)
				{
					const KdVector3 avg = s.n[0] + s.n[1] + s.n[2];
					if (Ng.Dot(avg) < 0.0f) f.s = -1.0f;
				}
				f.N = Ng * f.s;
				faces[i] = f;

				KdVector3 c(0, 0, 0);
				for (int v = 0; v < P.n; v++) c = c + P.v[v].p;
				c = c / (float)P.n;
				centerAcc = centerAcc + (c - f.N * (thickness * 0.5f)) * f.area;
				totalArea += f.area;
			}
			if (totalArea < minArea && K > 1) continue;
			if (totalArea <= 0.0f) continue;

			Shard shard;
			shard.center = centerAcc / totalArea;
			shard.area = totalArea;

			Builder bld;
			bld.useTangent = useTangent;

			// 隣の同一平面ポリゴンと共有する辺には側面を作らない
			std::map<std::pair<QKey, QKey>, std::vector<int>> edgeUsers;
			auto edgeKey = [&](const KdVector3& a, const KdVector3& b)
				{
					QKey qa = Quant(a, quant), qb = Quant(b, quant);
					return qb < qa ? std::make_pair(qb, qa) : std::make_pair(qa, qb);
				};
			for (size_t i = 0; i < polys.size(); i++)
			{
				const Poly& P = polys[i].poly;
				for (int v = 0; v < P.n; v++)
				{
					edgeUsers[edgeKey(P.v[v].p, P.v[(v + 1) % P.n].p)].push_back((int)i);
				}
			}

			for (size_t i = 0; i < polys.size(); i++)
			{
				const Poly& P = polys[i].poly;
				const SrcTri& s = tris[polys[i].tri];
				const Face& F = faces[i];
				const KdVector3 inward = F.N * -thickness;

				auto& mesh = bld.Mesh(s.material);

				// 属性を頂点ごとに補間
				std::vector<Attr> at(P.n);
				for (int v = 0; v < P.n; v++) at[v] = Interp(s, P.v[v].b);

				// 表面（元の巻き順）
				std::vector<uint32_t> fi(P.n), bi(P.n);
				for (int v = 0; v < P.n; v++)
				{
					fi[v] = bld.Vertex(mesh, P.v[v].p, at[v], s.hasNormal ? at[v].n : F.N);
					bi[v] = bld.Vertex(mesh, P.v[v].p + inward, at[v], F.N * -1.0f);
				}
				for (int v = 1; v + 1 < P.n; v++)
				{
					Builder::Tri(mesh, fi[0], fi[v], fi[v + 1]); // 表
					Builder::Tri(mesh, bi[0], bi[v + 1], bi[v]); // 裏（逆巻き）
				}

				// 側面
				for (int v = 0; v < P.n; v++)
				{
					const int w = (v + 1) % P.n;
					const KdVector3& a = P.v[v].p;
					const KdVector3& b = P.v[w].p;

					bool shared = false;
					for (int other : edgeUsers[edgeKey(a, b)])
					{
						if (other != (int)i && faces[other].N.Dot(F.N) > 0.95f) { shared = true; break; }
					}
					if (shared) continue;

					KdVector3 wn = (b - a).Cross(F.N) * F.s; // 面内で外向き
					if (wn.LengthSquared() < 1e-20f) continue;
					wn.Normalize();

					const uint32_t qa = bld.Vertex(mesh, a, at[v], wn);
					const uint32_t qa2 = bld.Vertex(mesh, a + inward, at[v], wn);
					const uint32_t qb2 = bld.Vertex(mesh, b + inward, at[w], wn);
					const uint32_t qb = bld.Vertex(mesh, b, at[w], wn);
					Builder::Tri(mesh, qa, qa2, qb2);
					Builder::Tri(mesh, qa, qb2, qb);
				}
			}

			// 重心を原点へ
			float r2 = 0.0f;
			for (auto& [mat, mesh] : bld.byMaterial)
			{
				for (auto& p : mesh.Vertex.PosList)
				{
					p = p - shard.center;
					r2 = std::max(r2, p.LengthSquared());
				}
				shard.meshes.push_back(std::move(mesh));
			}
			shard.radius = std::sqrt(r2);
			shards.push_back(std::move(shard));
		}

		return shards;
	}
}
