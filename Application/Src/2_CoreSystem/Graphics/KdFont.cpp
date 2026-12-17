#include "KdFont.h"
#include "../ResourceManager/KdResourceManager.h"
#include <fstream>

bool KdFont::Load(const std::string &jsonFilePath) {
  m_filepath = jsonFilePath;
  m_glyphs.clear();

  std::ifstream file(jsonFilePath);
  if (!file.is_open())
    return false;

  nlohmann::json jsonObj;
  try {
    file >> jsonObj;
  } catch (...) {
    return false; // JSONパースエラー
  }

  // \common セクション処理
  if (jsonObj.contains("common")) {
    auto &common = jsonObj["common"];
    m_lineHeight = common.value("lineHeight", 0.0f);
    m_base = common.value("base", 0.0f);
    m_scaleW = common.value("scaleW", 0.0f);
    m_scaleH = common.value("scaleH", 0.0f);
  }

  // \pages または \common からテクスチャファイル名を取得してロード
  std::string texName;
  if (jsonObj.contains("pages") && jsonObj["pages"].is_array() &&
      jsonObj["pages"].size() > 0) {
    texName = jsonObj["pages"][0].get<std::string>();
  }

  std::filesystem::path fontPath(jsonFilePath);

  if (!texName.empty()) {
    // JSONファイルと同じディレクトリのテクスチャを探す
    std::filesystem::path texPath = fontPath.parent_path() / texName;
    m_texture =
        KdResourceManager::GetInstance().LoadAsset<KdTexture>(texPath.string());
  } else {
    // 見つからない場合は拡張子を png に変えたものをテクスチャとみなす
    auto texPath = fontPath;
    texPath.replace_extension(".png");
    m_texture =
        KdResourceManager::GetInstance().LoadAsset<KdTexture>(texPath.string());
  }

  // \chars から全グリフを登録
  if (jsonObj.contains("chars") && jsonObj["chars"].is_array()) {
    for (auto &charObj : jsonObj["chars"]) {
      KdGlyphData glyph;
      glyph.CodePoint = charObj.value("id", 0);
      glyph.x = charObj.value("x", 0.0f);
      glyph.y = charObj.value("y", 0.0f);
      glyph.width = charObj.value("width", 0.0f);
      glyph.height = charObj.value("height", 0.0f);
      glyph.xoffset = charObj.value("xoffset", 0.0f);
      glyph.yoffset = charObj.value("yoffset", 0.0f);
      glyph.xadvance = charObj.value("xadvance", 0.0f);

      m_glyphs[glyph.CodePoint] = glyph;
    }
  }

  return true;
}

std::vector<uint32_t>
KdFont::ConvertUTF8ToCodePoints(const std::string &utf8Str) {
  std::vector<uint32_t> result;
  int i = 0;
  int len = (int)utf8Str.length();

  while (i < len) {
    unsigned char c = utf8Str[i];
    int bytes = 1;
    uint32_t codepoint = 0;

    if (c <= 0x7F) {
      bytes = 1;
      codepoint = c;
    } else if ((c & 0xE0) == 0xC0) {
      bytes = 2;
      codepoint = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
      bytes = 3;
      codepoint = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
      bytes = 4;
      codepoint = c & 0x07;
    } else {
      i++;
      continue;
    } // 無効なバイト列をスキップ

    if (i + bytes > len)
      break;

    for (int j = 1; j < bytes; ++j) {
      codepoint = (codepoint << 6) | (utf8Str[i + j] & 0x3F);
    }
    result.push_back(codepoint);
    i += bytes;
  }
  return result;
}
