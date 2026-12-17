#pragma once

#include "KdDirectX.h"

// DirectX Tex
#pragma comment(lib, "DirectXTex.lib")
#include <DirectXTex.h>

//====================================================
//
// 繝・け繧ｹ繝√Ε繧ｯ繝ｩ繧ｹ
//
// 逕ｻ蜒上ョ繝ｼ繧ｿ繧堤ｮ｡逅・＠縲∵緒逕ｻ縺ｫ菴ｿ逕ｨ縺吶ｋ縺溘ａ縺ｮ繧ｯ繝ｩ繧ｹ縺ｧ縺吶・
// 繝輔ぃ繧､繝ｫ縺九ｉ縺ｮ隱ｭ縺ｿ霎ｼ縺ｿ繧・√Γ繝｢繝ｪ縺九ｉ縺ｮ菴懈・繧偵し繝昴・繝医＠縺ｾ縺吶・
//
//====================================================
class KdTexture : public KdObject
{
public:

	//====================================================
	//
	// 蜿門ｾ・
	//
	//====================================================

	// 譛牙柑縺ｪ繝・け繧ｹ繝√Ε縺具ｼ・
	bool								IsValid() const { return m_srv != nullptr; }

	// 逕ｻ蜒上・繧｢繧ｹ繝壹け繝域ｯ泌叙蠕・
	float								GetAspectRatio() const { return (float)m_desc.Width / m_desc.Height; }
	// 逕ｻ蜒上・蟷・ｒ蜿門ｾ・
	UINT								GetWidth() const { return m_desc.Width; }
	// 逕ｻ蜒上・鬮倥＆繧貞叙蠕・
	UINT								GetHeight() const { return m_desc.Height; }

	// 逕ｻ蜒上・蜈ｨ諠・ｱ繧貞叙蠕・
	const D3D11_TEXTURE2D_DESC&			GetInfo() const { return m_desc; }
	// 繝輔ぃ繧､繝ｫ繝代せ蜿門ｾ・Load譎ゅ・縺ｿ)
	const std::string&					GetFilepath() const { return m_filepath; }
	// RECT蜿門ｾ・
	Math::Rectangle						GetRect() const { return {0, 0, (long)m_desc.Width, (long)m_desc.Height}; }

	// 逕ｻ蜒上Μ繧ｽ繝ｼ繧ｹ繧貞叙蠕・
	ComPtr<ID3D11Texture2D>				GetResource() const { return m_resource; }

	// 繧ｷ繧ｧ繝ｼ繝繝ｪ繧ｽ繝ｼ繧ｹ繝薙Η繝ｼ蜿門ｾ・
	ComPtr<ID3D11ShaderResourceView>	GetSRView() const { return m_srv; }

	// 繧ｷ繧ｧ繝ｼ繝繝ｪ繧ｽ繝ｼ繧ｹ繝薙Η繝ｼ驟榊・蜿門ｾ・窶ｻ繝・け繧ｹ繝√Ε驟榊・蟆ら畑)
	const std::vector<ComPtr<ID3D11ShaderResourceView>>&
										GetSRViewArray() const { return m_srvArray; }

	// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ繝薙Η繝ｼ蜿門ｾ・
	ComPtr<ID3D11RenderTargetView>		GetRTView() const { return m_rtv; }

	// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ繝薙Η繝ｼ驟榊・蜿門ｾ・窶ｻ繝・け繧ｹ繝√Ε驟榊・蟆ら畑)
	const std::vector<ComPtr<ID3D11RenderTargetView>>&
										GetRTViewArray() const { return m_rtvArray; }

	// 豺ｱ蠎ｦ繧ｹ繝・Φ繧ｷ繝ｫ繝薙Η繝ｼ蜿門ｾ・
	ComPtr<ID3D11DepthStencilView>		GetDSView() const { return m_dsv; }

	// 豺ｱ蠎ｦ繧ｹ繝・Φ繧ｷ繝ｫ繝薙Η繝ｼ驟榊・蜿門ｾ・窶ｻ繝・け繧ｹ繝√Ε驟榊・蟆ら畑)
	const std::vector<ComPtr<ID3D11DepthStencilView>>&
										GetDSViewArray() const { return m_dsvArray; }

	//====================================================
	//
	// 逕ｻ蜒上ヵ繧｡繧､繝ｫ縺九ｉ繝・け繧ｹ繝√Ε菴懈・
	//
	//====================================================

	// 逕ｻ蜒上ヵ繧｡繧､繝ｫ繧定ｪｭ縺ｿ霎ｼ繧
	// 繝ｻfilename		窶ｦ 逕ｻ蜒上ヵ繧｡繧､繝ｫ蜷・
	// 繝ｻrenderTarget	窶ｦ 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ繝薙Η繝ｼ繧堤函謌舌☆繧・繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ縺ｫ縺吶ｋ)
	// 繝ｻdepthStencil	窶ｦ 豺ｱ蠎ｦ繧ｹ繝・Φ繧ｷ繝ｫ繝薙Η繝ｼ繧堤函謌舌☆繧・Zバッファ縺ｫ縺吶ｋ)
	// 繝ｻgenerateMipmap	窶ｦ 繝溘ャ繝励・繝・・逕滓・縺吶ｋ・・
	bool Load(const std::string& filename, bool renderTarget = false, bool depthStencil = false, bool generateMipmap = true);

	//====================================================
	//
	// 繝・け繧ｹ繝√Ε菴懈・
	//
	//====================================================

	// 繝ｪ繧ｽ繝ｼ繧ｹ縺九ｉ菴懈・
	// 繝ｻpTexture2D	窶ｦ 逕ｻ蜒上Μ繧ｽ繝ｼ繧ｹ
	// 謌ｻ繧雁､・嗾rue 窶ｦ 謌仙粥
	bool Create(ID3D11Texture2D* pTexture2D);

	// desc諠・ｱ縺九ｉ繝・け繧ｹ繝√Ε繝ｪ繧ｽ繝ｼ繧ｹ繧剃ｽ懈・縺吶ｋ
	// 繝ｻdesc		窶ｦ 菴懈・縺吶ｋ繝・け繧ｹ繝√Ε繝ｪ繧ｽ繝ｼ繧ｹ縺ｮ諠・ｱ
	// 繝ｻfillData	窶ｦ 繝舌ャ繝輔ぃ縺ｫ譖ｸ縺崎ｾｼ繧繝・・繧ｿ縲nullptr縺縺ｨ譖ｸ縺崎ｾｼ縺ｿ縺ｪ縺・
	// 謌ｻ繧雁､・嗾rue 窶ｦ 謌仙粥
	bool Create(const D3D11_TEXTURE2D_DESC& desc, const D3D11_SUBRESOURCE_DATA* fillData = nullptr);

	// 騾壼ｸｸ繝・け繧ｹ繝√Ε縺ｨ縺励※菴懈・
	// 窶ｻ繝・け繧ｹ繝√Ε繝ｪ繧ｽ繝ｼ繧ｹ繧剃ｽ懈・縺励ヾhaderResourceView縺ｮ縺ｿ繧剃ｽ懈・縺励∪縺・
	// 繝ｻw			窶ｦ 逕ｻ蜒上・蟷・繝斐け繧ｻ繝ｫ)
	// 繝ｻh			窶ｦ 逕ｻ蜒上・鬮倥＆(繝斐け繧ｻ繝ｫ)
	// 繝ｻformat		窶ｦ 逕ｻ蜒上・蠖｢蠑上DXGI_FORMAT繧剃ｽｿ逕ｨ
	// 繝ｻarrayCnt	窶ｦ 縲後ユ繧ｯ繧ｹ繝√Ε驟榊・縲阪ｒ菴ｿ逕ｨ縺吶ｋ蝣ｴ蜷医√◎縺ｮ謨ｰ縲・縺ｧ騾壼ｸｸ縺ｮ1譫壹ユ繧ｯ繧ｹ繝√Ε
	// 繝ｻfillData	窶ｦ 繝舌ャ繝輔ぃ縺ｫ譖ｸ縺崎ｾｼ繧繝・・繧ｿ縲nullptr縺縺ｨ譖ｸ縺崎ｾｼ縺ｿ縺ｪ縺・
	// 謌ｻ繧雁､・嗾rue 窶ｦ 謌仙粥
	bool Create(uint32_t w, uint32_t h, DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM, uint32_t arrayCnt = 1, const D3D11_SUBRESOURCE_DATA* fillData = nullptr);

	// 繝ｬ繝ｳ繝繝ｼ繝・け繧ｹ繝√Ε縺ｨ縺励※菴懈・
	// 窶ｻ繝・け繧ｹ繝√Ε繝ｪ繧ｽ繝ｼ繧ｹ繧剃ｽ懈・縺励ヾhaderResourceView縺ｮ縺ｿ繧剃ｽ懈・縺励∪縺・
	// 繝ｻw			窶ｦ 逕ｻ蜒上・蟷・繝斐け繧ｻ繝ｫ)
	// 繝ｻh			窶ｦ 逕ｻ蜒上・鬮倥＆(繝斐け繧ｻ繝ｫ)
	// 繝ｻformat		窶ｦ 逕ｻ蜒上・蠖｢蠑上DXGI_FORMAT繧剃ｽｿ逕ｨ
	// 繝ｻarrayCnt	窶ｦ 縲後ユ繧ｯ繧ｹ繝√Ε驟榊・縲阪ｒ菴ｿ逕ｨ縺吶ｋ蝣ｴ蜷医√◎縺ｮ謨ｰ縲・縺ｧ騾壼ｸｸ縺ｮ1譫壹ユ繧ｯ繧ｹ繝√Ε
	// 繝ｻfillData	窶ｦ 繝舌ャ繝輔ぃ縺ｫ譖ｸ縺崎ｾｼ繧繝・・繧ｿ縲nullptr縺縺ｨ譖ｸ縺崎ｾｼ縺ｿ縺ｪ縺・
	// 繝ｻmipLevels	窶ｦ 繝溘ャ繝励・繝・・繝ｬ繝吶Ν謨ｰ
	// 繝ｻmiscFlags	窶ｦ 縺昴・莉悶・繝輔Λ繧ｰ
	// 謌ｻ繧雁､・嗾rue 窶ｦ 謌仙粥
	bool CreateRenderTarget(uint32_t w, uint32_t h, DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM, uint32_t arrayCnt = 1, const D3D11_SUBRESOURCE_DATA* fillData = nullptr, UINT mipLevels = 1, UINT miscFlags = 0);

	// 豺ｱ蠎ｦ繧ｹ繝・Φ繧ｷ繝ｫ繝・け繧ｹ繝√Ε(Zバッファ)縺ｨ縺励※菴懈・
	// 繝ｻw			窶ｦ 逕ｻ蜒上・蟷・繝斐け繧ｻ繝ｫ)
	// 繝ｻh			窶ｦ 逕ｻ蜒上・鬮倥＆(繝斐け繧ｻ繝ｫ)
	// 繝ｻformat		窶ｦ 逕ｻ蜒上・蠖｢蠑上DXGI_FORMAT繧剃ｽｿ逕ｨ
	// 繝ｻarrayCnt	窶ｦ 縲後ユ繧ｯ繧ｹ繝√Ε驟榊・縲阪ｒ菴ｿ逕ｨ縺吶ｋ蝣ｴ蜷医√◎縺ｮ謨ｰ縲・縺ｧ騾壼ｸｸ縺ｮ1譫壹ユ繧ｯ繧ｹ繝√Ε
	// 繝ｻfillData	窶ｦ 繝舌ャ繝輔ぃ縺ｫ譖ｸ縺崎ｾｼ繧繝・・繧ｿ縲nullptr縺縺ｨ譖ｸ縺崎ｾｼ縺ｿ縺ｪ縺・
	// 謌ｻ繧雁､・嗾rue 窶ｦ 謌仙粥
	bool CreateDepthStencil(uint32_t w, uint32_t h, DXGI_FORMAT format = DXGI_FORMAT_R24G8_TYPELESS, uint32_t arrayCnt = 1, const D3D11_SUBRESOURCE_DATA* fillData = nullptr);

	// 繝薙Η繝ｼ縺九ｉ菴懈・
	void SetSRView(ID3D11ShaderResourceView* srv);

	// RenderTexture縺ｮ蜀・ｮｹ繧偵け繝ｪ繧｢
	void ClearRT(const Math::Color& color = {0,0,0,1})
	{
		if (m_rtv == nullptr)return;

		D3D.GetDevContext()->ClearRenderTargetView(m_rtv.Get(), color);
	}
	// DepthStencil縺ｮ蜀・ｮｹ繧偵け繝ｪ繧｢
	void ClearDepth(float depth = 1.0f, uint8_t stencil = 0)
	{
		if (m_dsv == nullptr)return;

		D3D.GetDevContext()->ClearDepthStencilView(m_dsv .Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, depth, stencil);
	}

	// 逕ｻ蜒上ｒ繧ｳ繝斐・縺吶ｋ(譚｡莉ｶ縺ゅｊ CopyResource髢｢謨ｰ繧貞盾辣ｧ)
	// 繝ｻ逡ｰ縺ｪ繧九Μ繧ｽ繝ｼ繧ｹ縺ｧ縺ゅｋ蠢・ｦ√′縺ゅｊ縺ｾ縺吶・
	// 繝ｻ蜷後§蝙九〒縺ゅｋ蠢・ｦ√′縺ゅｊ縺ｾ縺吶・
	// 繝ｻ蜷後§蟇ｸ豕・蠢・ｦ√↓蠢懊§縺ｦ蟷・・ｫ倥＆縲∵ｷｱ縺輔√し繧､繧ｺ繧貞性繧) 繧呈戟縺､蠢・ｦ√′縺ゅｊ縺ｾ縺吶・
	// 繝ｻ莠呈鋤諤ｧ縺ｮ縺ゅｋ DXGI 蠖｢蠑上′蠢・ｦ√〒縺吶・
	void CopyTo(const KdTexture& dest)
	{
		// 繝溘ャ繝励Ξ繝吶Ν縺碁＆縺・ｴ蜷医・縲｀ip0縺縺代さ繝斐・縺吶ｋ
		if (m_desc.MipLevels != dest.GetInfo().MipLevels)
		{
			D3D.GetDevContext()->CopySubresourceRegion(dest.GetResource().Get(), 0, 0, 0, 0, m_resource.Get(), 0, nullptr);
		}
		else
		{
			D3D.GetDevContext()->CopyResource(dest.GetResource().Get(), m_resource.Get());
		}
	}

	// 
	KdTexture() {}

	KdTexture(const std::string& filepath)
	{
		Load(filepath);
	}

	//====================================================
	// 隗｣謾ｾ
	//====================================================
	void Release();

	// 
	~KdTexture()
	{
		Release();
	}

protected:

	// 逕ｻ蜒冗畑
	ComPtr<ID3D11Texture2D>				m_resource = nullptr;

	// 逕ｻ蜒乗ュ蝣ｱ
	D3D11_TEXTURE2D_DESC				m_desc = {};

	// 繧ｷ繧ｧ繝ｼ繝繝ｪ繧ｽ繝ｼ繧ｹ繝薙Η繝ｼ(隱ｭ縺ｿ蜿悶ｊ逕ｨ)
	ComPtr<ID3D11ShaderResourceView>	m_srv = nullptr;
	// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ繝薙Η繝ｼ(譖ｸ縺崎ｾｼ縺ｿ逕ｨ)
	ComPtr<ID3D11RenderTargetView>		m_rtv = nullptr;
	// 豺ｱ蠎ｦ繧ｹ繝・Φ繧ｷ繝ｫ繝薙Η繝ｼ(Zバッファ逕ｨ)
	ComPtr<ID3D11DepthStencilView>		m_dsv = nullptr;
	// 繧｢繝ｳ繧ｪ繝ｼ繝繝ｼ繝峨い繧ｯ繧ｻ繧ｹ繝薙Η繝ｼ
	//窶ｻ譛ｪ螳溯｣・ｻ

	// 繝・け繧ｹ繝√Ε驟榊・譎ょｰら畑
	std::vector<ComPtr<ID3D11ShaderResourceView>>	m_srvArray;
	std::vector<ComPtr<ID3D11RenderTargetView>>		m_rtvArray;
	std::vector<ComPtr<ID3D11DepthStencilView>>		m_dsvArray;


	// 逕ｻ蜒上ヵ繧｡繧､繝ｫ蜷・Load譎ょｰら畑)
	std::string							m_filepath;

private:
	// 繧ｳ繝斐・遖∵ｭ｢逕ｨ
	KdTexture(const KdTexture& src) = delete;
	void operator=(const KdTexture& src) = delete;
};


//====================================================
// 
// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ繝・け繧ｹ繝√Ε
// 
// 描画邨先棡繧呈嶌縺崎ｾｼ繧縺薙→縺後〒縺阪ｋ繝・け繧ｹ繝√Ε縺ｧ縺吶・
// 繝昴せ繝医・繝ｭ繧ｻ繧ｹ繧・∝虚逧・↑繝・け繧ｹ繝√Ε逕滓・縺ｫ菴ｿ逕ｨ縺励∪縺吶・
// 
//====================================================
class KdRenderTexture : public KdTexture
{
public:

	const std::shared_ptr<KdTexture>& GetDepth() const { return m_depth; }

	// 蝓ｺ蠎輔け繝ｩ繧ｹ(KdTexture)縺ｮCreate髢｢謨ｰ繧剃ｽｿ逕ｨ縺ｧ縺阪ｋ繧医≧縺ｫ縺吶ｋ
	using KdTexture::Create;

	// 繝溘ャ繝励・繝・・逕滓・
	void GenerateMips()
	{
		if (m_srv && m_desc.MipLevels > 1)
		{
			D3D.GetDevContext()->GenerateMips(m_srv.Get());
		}
	}

	// 菴懈・
	// 繝ｻformat : 繧ｫ繝ｩ繝ｼ繝舌ャ繝輔ぃ縺ｮ繝輔か繝ｼ繝槭ャ繝・
	// 繝ｻdepthFormat : 豺ｱ蠎ｦ繝舌ャ繝輔ぃ縺ｮ繝輔か繝ｼ繝槭ャ繝・(UNKNOWN縺ｧ菴懈・縺励↑縺・
	bool Create(uint32_t w, uint32_t h, DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT depthFormat = DXGI_FORMAT_R24G8_TYPELESS)
	{
		return CreateRenderTexture(w, h, format, 1, nullptr, depthFormat);
	}

	// 菴懈・・亥､夜Κ豺ｱ蠎ｦ繝舌ャ繝輔ぃ菴ｿ逕ｨ・・
	bool Create(uint32_t w, uint32_t h, const std::shared_ptr<KdTexture>& depthBuffer, DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM)
	{
		Release();

		// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ菴懈・
		// 繝溘ャ繝励・繝・・縺ｪ縺励・・蛻励し繧､繧ｺ1
		if (CreateRenderTarget(w, h, format, 1, nullptr, 1, 0) == false)
		{
			return false;
		}

		// 豺ｱ蠎ｦ繝舌ャ繝輔ぃ縺ｯ螟夜Κ縺ｮ繧ゅ・繧剃ｽｿ逕ｨ
		m_depth = depthBuffer;

		return true;
	}

	// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ縺ｨZバッファ繧剃ｽ懈・縺吶ｋ
	// 繝ｻw			窶ｦ 逕ｻ蜒上・蟷・繝斐け繧ｻ繝ｫ)
	// 繝ｻh			窶ｦ 逕ｻ蜒上・鬮倥＆(繝斐け繧ｻ繝ｫ)
	// 繝ｻformat		窶ｦ 逕ｻ蜒上・蠖｢蠑上DXGI_FORMAT繧剃ｽｿ逕ｨ
	// 繝ｻarrayCnt	窶ｦ 縲後ユ繧ｯ繧ｹ繝√Ε驟榊・縲阪ｒ菴ｿ逕ｨ縺吶ｋ蝣ｴ蜷医√◎縺ｮ謨ｰ縲・縺ｧ騾壼ｸｸ縺ｮ1譫壹ユ繧ｯ繧ｹ繝√Ε
	// 繝ｻfillData	窶ｦ 繝舌ャ繝輔ぃ縺ｫ譖ｸ縺崎ｾｼ繧繝・・繧ｿ縲nullptr縺縺ｨ譖ｸ縺崎ｾｼ縺ｿ縺ｪ縺・
	// 繝ｻdepthFormat窶ｦ Zバッファ縺ｮ繝輔か繝ｼ繝槭ャ繝・DXGI_FORMAT_UNKNOWN縺ｧ菴懈・縺励↑縺・
	// 繝ｻmipLevels	窶ｦ 繝溘ャ繝励・繝・・繝ｬ繝吶Ν謨ｰ (0縺ｧ螳悟・縺ｪ繝√ぉ繝ｼ繝ｳ)
	// 繝ｻmiscFlags	窶ｦ 縺昴・莉悶・繝輔Λ繧ｰ (D3D11_RESOURCE_MISC_GENERATE_MIPS縺ｪ縺ｩ)
	// 謌ｻ繧雁､・嗾rue 窶ｦ 謌仙粥
	bool CreateRenderTexture(uint32_t w, uint32_t h, DXGI_FORMAT format = DXGI_FORMAT_R8G8B8A8_UNORM, uint32_t arrayCnt = 1, const D3D11_SUBRESOURCE_DATA* fillData = nullptr, DXGI_FORMAT depthFormat = DXGI_FORMAT_R24G8_TYPELESS, UINT mipLevels = 1, UINT miscFlags = 0)
	{
		Release();

		// 繝ｬ繝ｳ繝繝ｼ繧ｿ繝ｼ繧ｲ繝・ヨ
		if (format != DXGI_FORMAT_UNKNOWN)
		{
			if (CreateRenderTarget(w, h, format, arrayCnt, fillData, mipLevels, miscFlags) == false)
			{
				Release();
				return false;
			}
		}

		// 豺ｱ蠎ｦ繝舌ャ繝輔ぃ
		if (depthFormat != DXGI_FORMAT_UNKNOWN)
		{
			m_depth = std::make_shared<KdTexture>();
			if (m_depth->CreateDepthStencil(w, h, depthFormat, arrayCnt, nullptr) == false)
			{
				return false;
			}
		}
		return true;
	}

	// 蜀・ｮｹ繧偵け繝ｪ繧｢
	void Clear(const Math::Color& color = { 0,0,0,1 }, float depth = 1.0f, uint8_t stencil = 0)
	{
		ClearRT(color);

		if (m_depth != nullptr)
		{
			m_depth->ClearDepth(depth, stencil);
		}
	}

	void CopyTo(const KdRenderTexture& dest)
	{
		// 繧ｫ繝ｩ繝ｼ繝舌ャ繝輔ぃ 繧ｳ繝斐・
		// 繝溘ャ繝励Ξ繝吶Ν縺碁＆縺・ｴ蜷医・縲｀ip0縺縺代さ繝斐・縺吶ｋ
		if (m_desc.MipLevels != dest.GetInfo().MipLevels)
		{
			D3D.GetDevContext()->CopySubresourceRegion(dest.GetResource().Get(), 0, 0, 0, 0, m_resource.Get(), 0, nullptr);
		}
		else
		{
			D3D.GetDevContext()->CopyResource(dest.GetResource().Get(), GetResource().Get());
		}
		// Zバッファ 繧ｳ繝斐・
		if (dest.GetDepth() != nullptr && dest.GetDepth()->IsValid())
		{
			D3D.GetDevContext()->CopyResource(dest.GetDepth()->GetResource().Get(), m_depth->GetResource().Get());
		}
	}

	KdRenderTexture() {}

	void Release()
	{
		KdTexture::Release();

		m_depth = nullptr;
	}


private:

	// 豺ｱ蠎ｦ繝舌ャ繝輔ぃ
	std::shared_ptr<KdTexture> m_depth;

private:
	// 繧ｳ繝斐・遖∵ｭ｢逕ｨ
	KdRenderTexture(const KdRenderTexture& src) = delete;
	void operator=(const KdRenderTexture& src) = delete;
};

// view縺九ｉ逕ｻ蜒乗ュ蝣ｱ繧貞叙蠕励☆繧・
inline void KdGetTextureInfo(ID3D11View* view, D3D11_TEXTURE2D_DESC& outDesc)
{
	outDesc = {};

	ID3D11Resource* res;
	view->GetResource(&res);

	ID3D11Texture2D* tex2D;
	if (SUCCEEDED(res->QueryInterface<ID3D11Texture2D>(&tex2D)))
	{
		tex2D->GetDesc(&outDesc);
		tex2D->Release();
	}
	res->Release();
}
