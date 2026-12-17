#include "KdTexture.h"

#include "KdDirect3D.h"



//===========================================================
// RenderTargetView作成
//===========================================================
static bool CreateRTV(
	ID3D11Texture2D* resource,
	const D3D11_TEXTURE2D_DESC& desc,
	ID3D11RenderTargetView** ppRTV,
	std::vector<ComPtr<ID3D11RenderTargetView>>* rtvAry)
{
	// レンダーターゲットフラグがついてる時のみ
	if (!(desc.BindFlags & D3D11_BIND_RENDER_TARGET)) return true;

	// 単体RTV作成
	if (ppRTV)
	{
		D3D11_RENDER_TARGET_VIEW_DESC rtvDesc = {};
		rtvDesc.Format = desc.Format;

		if (desc.ArraySize == 1) {
			rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
		}
		else {
			rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
			rtvDesc.Texture2DArray.ArraySize = desc.ArraySize;
			rtvDesc.Texture2DArray.FirstArraySlice = 0;
			rtvDesc.Texture2DArray.MipSlice = 0;
		}

		if (FAILED(D3D.GetDev()->CreateRenderTargetView(resource, &rtvDesc, ppRTV)))
		{
			assert(0 && "RenderTargetViewの作成に失敗");
			return false;
		}
	}

	// 配列RTV作成
	if (rtvAry && desc.ArraySize >= 2)
	{
		rtvAry->resize(desc.ArraySize);

		for (uint32_t i = 0; i < desc.ArraySize; i++)
		{
			D3D11_RENDER_TARGET_VIEW_DESC rtvDesc = {};
			rtvDesc.Format = desc.Format;
			rtvDesc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
			rtvDesc.Texture2DArray.ArraySize = 1;
			rtvDesc.Texture2DArray.FirstArraySlice = i;
			rtvDesc.Texture2DArray.MipSlice = 0;

			if (FAILED(D3D.GetDev()->CreateRenderTargetView(resource, &rtvDesc, (*rtvAry)[i].GetAddressOf())))
			{
				assert(0 && "RenderTargetViewの作成に失敗");
				return false;
			}
		}
	}

	return true;
}

//===========================================================
// ShaderResourceView作成
//===========================================================
static bool CreateSRV(
	ID3D11Texture2D* resource,
	const D3D11_TEXTURE2D_DESC& desc,
	ID3D11ShaderResourceView** ppSRV,
	std::vector<ComPtr<ID3D11ShaderResourceView>>* srvAry)
{
	// シェーダリソースビューフラグがついてる時のみ
	if (!(desc.BindFlags & D3D11_BIND_SHADER_RESOURCE)) return true;

	D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};

	// フォーマット設定
	if (desc.BindFlags & D3D11_BIND_DEPTH_STENCIL)
	{
		switch (desc.Format) {
		case DXGI_FORMAT_R16_TYPELESS:		srvDesc.Format = DXGI_FORMAT_R16_UNORM; break;
		case DXGI_FORMAT_R32_TYPELESS:		srvDesc.Format = DXGI_FORMAT_R32_FLOAT; break;
		case DXGI_FORMAT_R24G8_TYPELESS:	srvDesc.Format = DXGI_FORMAT_R24_UNORM_X8_TYPELESS; break;
		default: assert(0 && "[ShaderResource] 対応していないフォーマットです"); break;
		}
	}
	else
	{
		srvDesc.Format = desc.Format;
	}

	// 単体SRV作成
	if (ppSRV)
	{
		if (desc.ArraySize == 1)
		{
			srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
			srvDesc.Texture2D.MostDetailedMip = 0;
			srvDesc.Texture2D.MipLevels = desc.MipLevels;
			if (srvDesc.Texture2D.MipLevels <= 0) srvDesc.Texture2D.MipLevels = -1;
		}
		else {
			if (desc.MiscFlags & D3D11_RESOURCE_MISC_TEXTURECUBE) {
				srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
			}
			else {
				srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
			}
			srvDesc.Texture2DArray.MostDetailedMip = 0;
			srvDesc.Texture2DArray.MipLevels = desc.MipLevels;
			srvDesc.Texture2DArray.ArraySize = desc.ArraySize;
			srvDesc.Texture2DArray.FirstArraySlice = 0;
		}

		if (FAILED(D3D.GetDev()->CreateShaderResourceView(resource, &srvDesc, ppSRV)))
		{
			assert(0 && "ShaderResourceViewの作成に失敗");
			return false;
		}
	}

	// 配列SRV作成
	if (srvAry && desc.ArraySize >= 2)
	{
		srvAry->resize(desc.ArraySize);

		for (uint32_t i = 0; i < desc.ArraySize; i++)
		{
			srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
			srvDesc.Texture2DArray.MostDetailedMip = 0;
			srvDesc.Texture2DArray.MipLevels = desc.MipLevels;
			srvDesc.Texture2DArray.ArraySize = 1;
			srvDesc.Texture2DArray.FirstArraySlice = i;

			if (FAILED(D3D.GetDev()->CreateShaderResourceView(resource, &srvDesc, (*srvAry)[i].GetAddressOf())))
			{
				assert(0 && "ShaderResourceViewの作成に失敗");
				return false;
			}
		}
	}

	return true;
}

//===========================================================
// DepthStencilView作成
//===========================================================
static bool CreateDSV(
	ID3D11Texture2D* resource,
	const D3D11_TEXTURE2D_DESC& desc,
	ID3D11DepthStencilView** ppDSV,
	std::vector<ComPtr<ID3D11DepthStencilView>>* dsvAry)
{
	// Zバッファフラグがついてる時のみ
	if (!(desc.BindFlags & D3D11_BIND_DEPTH_STENCIL)) return true;

	D3D11_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};

	switch (desc.Format) {
	case DXGI_FORMAT_R16_TYPELESS:		dsvDesc.Format = DXGI_FORMAT_D16_UNORM; break;
	case DXGI_FORMAT_R32_TYPELESS:		dsvDesc.Format = DXGI_FORMAT_D32_FLOAT; break;
	case DXGI_FORMAT_R24G8_TYPELESS:	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; break;
	default: assert(0 && "[DepthStencil] 対応していないフォーマットです"); break;
	}

	// 単体DSV作成
	if (ppDSV)
	{
		if (desc.ArraySize == 1) {
			dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
			dsvDesc.Texture2D.MipSlice = 0;
		}
		else {
			dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
			dsvDesc.Texture2DArray.ArraySize = desc.ArraySize;
			dsvDesc.Texture2DArray.MipSlice = 0;
			dsvDesc.Texture2DArray.FirstArraySlice = 0;
		}

		if (FAILED(D3D.GetDev()->CreateDepthStencilView(resource, &dsvDesc, ppDSV))) {
			assert(0 && "DepthStencilViewの作成に失敗");
			return false;
		}
	}

	// 配列DSV作成
	if (dsvAry && desc.ArraySize >= 2)
	{
		dsvAry->resize(desc.ArraySize);

		for (uint32_t i = 0; i < desc.ArraySize; i++)
		{
			dsvDesc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
			dsvDesc.Texture2DArray.ArraySize = 1;
			dsvDesc.Texture2DArray.FirstArraySlice = i;
			dsvDesc.Texture2DArray.MipSlice = 0;

			if (FAILED(D3D.GetDev()->CreateDepthStencilView(resource, &dsvDesc, (*dsvAry)[i].GetAddressOf())))
			{
				assert(0 && "DepthStencilViewの作成に失敗");
				return false;
			}
		}
	}

	return true;
}

bool KdTexture::Load(const std::string& filename, bool renderTarget, bool depthStencil, bool generateMipmap)
{
	Release();
	if (filename.empty()) {
		OutputDebugStringA("KdTexture::Load Error: Filename is empty.\n");
		return false;
	}

	// ファイル名をWideCharへ変換
	std::wstring wFilename = sjis_to_wide(filename);

	//------------------------------------
	// 画像読み込み
	//------------------------------------

	// Bind Flags
	UINT bindFlags = 0;
	bindFlags |= D3D11_BIND_SHADER_RESOURCE;
	if (renderTarget)bindFlags |= D3D11_BIND_RENDER_TARGET;
	if (depthStencil)bindFlags |= D3D11_BIND_DEPTH_STENCIL;


	// ※DirectX Texライブラリを使用して画像を読み込む

	DirectX::TexMetadata meta;
	DirectX::ScratchImage image;

	bool bLoaded = false;

	// WIC画像読み込み
	//  WIC_FLAGS_ALL_FRAMES … gifアニメなどの複数フレームを読み込んでくれる
	if (SUCCEEDED(DirectX::LoadFromWICFile(wFilename.c_str(), DirectX::WIC_FLAGS_ALL_FRAMES, &meta, image)))
	{
		bLoaded = true;
	}

	// DDS画像読み込み
	if (bLoaded == false) {
		if (SUCCEEDED(DirectX::LoadFromDDSFile(wFilename.c_str(), DirectX::DDS_FLAGS_NONE, &meta, image)))
		{
			bLoaded = true;
		}
	}

	// TGA画像読み込み
	if (bLoaded == false) {
		if (SUCCEEDED(DirectX::LoadFromTGAFile(wFilename.c_str(), &meta, image)))
		{
			bLoaded = true;
		}
	}

	// HDR画像読み込み
	if (bLoaded == false) {
		if (SUCCEEDED(DirectX::LoadFromHDRFile(wFilename.c_str(), &meta, image)))
		{
			bLoaded = true;
		}
	}

	// 読み込み失敗
	if (bLoaded == false)
	{
		std::string errorMsg = "KdTexture::Load Error: Failed to load file: " + filename + "\n";
		OutputDebugStringA(errorMsg.c_str());
		return false;
	}

	// ミップマップ生成
	if (meta.mipLevels == 1 && generateMipmap)
	{
		DirectX::ScratchImage mipChain;
		if (SUCCEEDED(DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), image.GetMetadata(), DirectX::TEX_FILTER_DEFAULT, 0, mipChain)))
		{
			image.Release();
			image = std::move(mipChain);
		}
	}

	//------------------------------------
	// テクスチャリソース作成
	//------------------------------------
	if (FAILED(DirectX::CreateTextureEx(
		D3D.GetDev().Get(),									// Direct3D Device
		image.GetImages(),
		image.GetImageCount(),
		image.GetMetadata(),
		D3D11_USAGE_DEFAULT,								// Usage
		bindFlags,											// Bind Flags
		0,													// CPU Access Flags
		0,													// MiscFlags
		DirectX::CREATETEX_FLAGS::CREATETEX_DEFAULT,		// Flags
		(ID3D11Resource**)m_resource.GetAddressOf())
	)) {

		return false;
	}

	// 画像情報取得
	m_resource->GetDesc(&m_desc);

	//------------------------------------
	// テクスチャリソース(m_resource)から、各ビューを作成する
	//------------------------------------
	if (CreateRTV(m_resource.Get(), m_desc, &m_rtv, &m_rtvArray) == false) { Release(); return false; }
	if (CreateSRV(m_resource.Get(), m_desc, &m_srv, &m_srvArray) == false) { Release(); return false; }
	if (CreateDSV(m_resource.Get(), m_desc, &m_dsv, &m_dsvArray) == false) { Release(); return false; }

	m_filepath = filename;

	return true;
}

bool KdTexture::Create(ID3D11Texture2D* pTexture2D)
{
	Release();
	if (pTexture2D == nullptr)return false;

	// アドレスコピーと参照カウンター増加
	m_resource.Attach(pTexture2D);

	// 画像情報取得
	m_resource->GetDesc(&m_desc);

	//---------------------------------------------
	// 画像リソースから、各ビューを作成する
	//---------------------------------------------
	if (CreateRTV(m_resource.Get(), m_desc, &m_rtv, &m_rtvArray) == false) { Release(); return false; }
	if (CreateSRV(m_resource.Get(), m_desc, &m_srv, &m_srvArray) == false) { Release(); return false; }
	if (CreateDSV(m_resource.Get(), m_desc, &m_dsv, &m_dsvArray) == false) { Release(); return false; }

	// ファイル名記憶
	m_filepath = "";

	return true;

}

bool KdTexture::Create(const D3D11_TEXTURE2D_DESC & desc, const D3D11_SUBRESOURCE_DATA * fillData)
{
	Release();

	//--------------------------------------------
	// 2Dテクスチャの生成
	//--------------------------------------------
	HRESULT hr = D3D.GetDev()->CreateTexture2D(&desc, fillData, &m_resource);
	if (FAILED(hr)) {
		Release();
		return false;
	}

	// 画像情報取得
	m_resource->GetDesc(&m_desc);

	//--------------------------------------------
	// m_pTexture2Dから、各ビューを作成する
	//--------------------------------------------
	if (CreateRTV(m_resource.Get(), m_desc, &m_rtv, &m_rtvArray) == false) { Release(); return false; }
	if (CreateSRV(m_resource.Get(), m_desc, &m_srv, &m_srvArray) == false) { Release(); return false; }
	if (CreateDSV(m_resource.Get(), m_desc, &m_dsv, &m_dsvArray) == false) { Release(); return false; }

	return true;
}

bool KdTexture::Create(uint32_t w, uint32_t h, DXGI_FORMAT format, uint32_t arrayCnt, const D3D11_SUBRESOURCE_DATA * fillData)
{
	Release();

	// 作成する2Dテクスチャ設定
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.Format = format;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
	desc.Width = (UINT)w;
	desc.Height = (UINT)h;
	desc.CPUAccessFlags = 0;
	desc.MipLevels = 1;
	desc.ArraySize = arrayCnt;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;

	// 作成
	if (Create(desc, fillData) == false)return false;

	return true;
}

bool KdTexture::CreateRenderTarget(uint32_t w, uint32_t h, DXGI_FORMAT format, uint32_t arrayCnt, const D3D11_SUBRESOURCE_DATA* fillData, UINT mipLevels, UINT miscFlags)
{
	Release();

	// 作成する2Dテクスチャ設定
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.Format = format;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
	desc.Width = (UINT)w;
	desc.Height = (UINT)h;
	desc.CPUAccessFlags = 0;
	desc.MipLevels = mipLevels;
	desc.ArraySize = arrayCnt;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;
	desc.MiscFlags = miscFlags;

	// 作成
	if (Create(desc, fillData) == false)return false;

	return true;
}

bool KdTexture::CreateDepthStencil(uint32_t w, uint32_t h, DXGI_FORMAT format, uint32_t arrayCnt, const D3D11_SUBRESOURCE_DATA* fillData)
{
	Release();

	// 作成する2Dテクスチャ設定
	D3D11_TEXTURE2D_DESC desc = {};
	desc.Usage = D3D11_USAGE_DEFAULT;
	desc.Format = format;
	desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_DEPTH_STENCIL;
	desc.Width = (UINT)w;
	desc.Height = (UINT)h;
	desc.CPUAccessFlags = 0;
	desc.MipLevels = 1;
	desc.ArraySize = arrayCnt;
	desc.SampleDesc.Count = 1;
	desc.SampleDesc.Quality = 0;

	// 作成
	if (Create(desc, fillData) == false)return false;

	return true;
}

void KdTexture::SetSRView(ID3D11ShaderResourceView* srv)
{
	if (srv == nullptr)return;

	Release();

	m_srv = srv;	// セット
	m_srv->AddRef();// 参照カウンタを増やしておく

	// リソース取得
	{
		ID3D11Resource* res;
		m_srv->GetResource(&res);
		if (SUCCEEDED(res->QueryInterface<ID3D11Texture2D>(&m_resource)))
		{
			res->Release();
			return;
		}
		res->Release();
	}

	// 画像情報取得
	m_resource->GetDesc(&m_desc);
}

void KdTexture::Release()
{
	m_resource.Reset();
	m_srv.Reset();
	m_rtv.Reset();
	m_dsv.Reset();

	m_srvArray.clear();
	m_rtvArray.clear();
	m_dsvArray.clear();

	m_filepath = "";
}





