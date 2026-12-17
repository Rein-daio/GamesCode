#pragma once

#include "KdTexture.h"
#include <string>
#include <vector>
#include <map>

// フォントの1文字（グリフ）情報を表す構造体
struct KdGlyphData
{
	uint32_t	CodePoint = 0;

	// テクスチャ上の位置とサイズ (UV計算に使用)
	float		x = 0;
	float		y = 0;
	float		width = 0;
	float		height = 0;

	// 描画ベースラインに対するオフセット
	float		xoffset = 0;
	float		yoffset = 0;

	// 次の文字へのカーニング幅
	float		xadvance = 0;
};

//====================================================
//
// フォントアセットクラス
// (BMFont形式ベースのJSONファイルとSDFテクスチャを管理)
//
//====================================================
class KdFont : public KdObject
{
public:
	// フォントデータをロードする (.kdfont 形式のJSONファイル)
	bool Load(const std::string& jsonFilePath);

	// 特定の文字コード(Unicode)のグリフ情報を得る
	const KdGlyphData* GetGlyph(uint32_t codePoint) const
	{
		auto it = m_glyphs.find(codePoint);
		if (it != m_glyphs.end())
		{
			return &it->second;
		}
		// 見つからない場合は最初の文字（通常は未定義記号）を返すなどの代替処理も可能
		return nullptr;
	}

	// 使用するSDFテクスチャ
	const std::shared_ptr<KdTexture>& GetTexture() const { return m_texture; }

	// 基本的なフォントメトリクス
	float GetLineHeight() const { return m_lineHeight; }
	float GetBase() const { return m_base; }
	float GetScaleW() const { return m_scaleW; }
	float GetScaleH() const { return m_scaleH; }

	// 文字列(UTF-8)からUnicodeのコードポイント配列へ変換するユーティリティ
	static std::vector<uint32_t> ConvertUTF8ToCodePoints(const std::string& utf8Str);

	const std::string& GetFilepath() const { return m_filepath; }

private:

	std::shared_ptr<KdTexture>			m_texture;
	std::map<uint32_t, KdGlyphData>		m_glyphs;

	float								m_lineHeight = 0;
	float								m_base = 0;
	float								m_scaleW = 0;
	float								m_scaleH = 0;

	std::string							m_filepath;
};
