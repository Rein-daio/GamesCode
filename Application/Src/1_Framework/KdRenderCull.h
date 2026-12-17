#pragma once

#include <DirectXCollision.h>

//==========================================================
// KdRenderCull : 描画パスごとの簡易カリング
//
//   KdScreenData が描画パス（影カスケード / カメラ）の前に範囲をセットし、
//   KdModelRendererComponent::Draw がノードごとに「範囲外なら描かない」判定に使う。
//
//   ・カメラ: 視錐台（ビュー空間で判定）
//   ・影    : ライト空間の箱（ビュー空間で判定）
//   ・判定は保守的（AABBを変換した外接AABBで判定し、余白も足す）なので、見えているものを消すことはない
//==========================================================
namespace KdRenderCull
{
	struct State
	{
		bool enabled = false;
		bool useBox = false;
		DirectX::XMFLOAT4X4 view;      // ワールド → パスのビュー空間
		DirectX::BoundingFrustum frustum;
		DirectX::BoundingBox box;
	};

	inline State& Get()
	{
		static State s;
		return s;
	}

	inline void Disable() { Get().enabled = false; }

	// カメラ用：視錐台
	inline void SetFrustum(const KdMatrix& view, const KdMatrix& proj)
	{
		State& s = Get();
		DirectX::XMStoreFloat4x4(&s.view, view);
		DirectX::BoundingFrustum::CreateFromMatrix(s.frustum, proj);
		s.useBox = false;
		s.enabled = true;
	}

	// 影用：ライトのビュー空間での箱（min/max）
	inline void SetBox(const KdMatrix& view, const KdVector3& vmin, const KdVector3& vmax)
	{
		State& s = Get();
		DirectX::XMStoreFloat4x4(&s.view, view);
		const KdVector3 c = (vmin + vmax) * 0.5f;
		const KdVector3 e = (vmax - vmin) * 0.5f;
		s.box = DirectX::BoundingBox(DirectX::XMFLOAT3(c.x, c.y, c.z), DirectX::XMFLOAT3(e.x, e.y, e.z));
		s.useBox = true;
		s.enabled = true;
	}

	inline bool IsEnabled() { return Get().enabled; }

	// localBox（メッシュのローカルAABB）を world で動かしたものが、範囲に入るか
	inline bool IsVisible(const DirectX::BoundingBox& localBox, const KdMatrix& world, float margin = 1.0f)
	{
		const State& s = Get();
		if (!s.enabled) return true;

		DirectX::BoundingBox b;
		localBox.Transform(b, world);
		b.Transform(b, DirectX::XMLoadFloat4x4(&s.view));
		b.Extents.x += margin;
		b.Extents.y += margin;
		b.Extents.z += margin;

		return s.useBox ? s.box.Intersects(b) : s.frustum.Intersects(b);
	}
}
