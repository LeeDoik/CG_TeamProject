#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "Font.h"
#include <algorithm>
#include <fstream>
#include <vector>
#include <iostream>

Font::Font(const std::string& ttfPath, float pixelHeight, const std::string& characters) : basePixelHeight(pixelHeight) {
	std::string fontFilePath = "Assets/Font/" + ttfPath;
    std::ifstream file(fontFilePath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "폰트 로드 실패: " << fontFilePath << std::endl;
        return;
    }

    size_t fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);
    std::vector<unsigned char> fontBuffer(fileSize);
    if (fileSize < 12 || !file.read(reinterpret_cast<char*>(fontBuffer.data()), fileSize)) return;
    stbtt_fontinfo fontInfo{};
    if (!stbtt_InitFont(&fontInfo, fontBuffer.data(), 0)) return;

    // 아틀라스에는 실제 글리프만 넣는다. 힌트는 이 장에서 쓰는 글자만 준비한다.
    std::vector<int> codes;
    for (int cp = 32; cp <= 126; ++cp) codes.push_back(cp);
    if (characters.empty()) {
        for (int cp = 0xAC00; cp <= 0xD7A3; ++cp) codes.push_back(cp);
    } else {
        for (size_t i = 0; i < characters.size();) codes.push_back(NextUTF8Codepoint(characters, i));
    }
    std::sort(codes.begin(), codes.end());
    codes.erase(std::unique(codes.begin(), codes.end()), codes.end());
    std::erase_if(codes, [&](int cp) { return stbtt_FindGlyphIndex(&fontInfo, cp) == 0; });
    if (codes.empty()) return;

    std::vector<stbtt_packedchar> chars(codes.size());
    stbtt_pack_range range{};
    range.font_size = pixelHeight;
    range.array_of_unicode_codepoints = codes.data();
    range.num_chars = static_cast<int>(codes.size());
    range.chardata_for_range = chars.data();

    GLint maxSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxSize);
    int atlasSize = 512;
    std::vector<unsigned char> atlasBitmap;
    for (; atlasSize <= maxSize; atlasSize *= 2) {
        atlasBitmap.resize(static_cast<size_t>(atlasSize) * atlasSize);
        stbtt_pack_context pack{};
        if (!stbtt_PackBegin(&pack, atlasBitmap.data(), atlasSize, atlasSize, 0, 1, nullptr)) return;
        const bool fits = stbtt_PackFontRanges(&pack, fontBuffer.data(), 0, &range, 1) != 0;
        stbtt_PackEnd(&pack);
        if (fits) break;
    }
    if (atlasSize > maxSize) {
        std::cerr << "Font atlas too large: " << fontFilePath << std::endl;
        return;
    }

    glGenTextures(1, &atlasTextureID);
    glBindTexture(GL_TEXTURE_2D, atlasTextureID);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlasSize, atlasSize, 0, GL_RED, GL_UNSIGNED_BYTE, atlasBitmap.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    for (size_t i = 0; i < codes.size(); ++i) {
        const stbtt_packedchar& pc = chars[i];
        GlyphInfo info;
        float w = static_cast<float>(pc.x1 - pc.x0);
        float h = static_cast<float>(pc.y1 - pc.y0);
        info.size = glm::vec2(w, h);
        info.offset = glm::vec2(pc.xoff, -pc.yoff2);
        info.advance = pc.xadvance;
        info.uvRect = glm::vec4(
            pc.x0 / static_cast<float>(atlasSize),
            pc.y1 / static_cast<float>(atlasSize),
            w / static_cast<float>(atlasSize),
            -h / static_cast<float>(atlasSize)
        );
        glyphs[codes[i]] = info;
    }
}

Font::~Font() {
    if (atlasTextureID != 0) glDeleteTextures(1, &atlasTextureID);
}

uint32_t Font::NextUTF8Codepoint(const std::string& str, size_t& index) {
    unsigned char c = static_cast<unsigned char>(str[index]);
    if (c < 0x80) {
        index += 1;
        return c;
    }
    else if ((c >> 5) == 0x6 && index + 1 < str.size()) {
        uint32_t cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(str[index + 1]) & 0x3F);
        index += 2;
        return cp;
    }
    else if ((c >> 4) == 0xE && index + 2 < str.size()) {
        uint32_t cp = ((c & 0x0F) << 12)
            | ((static_cast<unsigned char>(str[index + 1]) & 0x3F) << 6)
            | (static_cast<unsigned char>(str[index + 2]) & 0x3F);
        index += 3;
        return cp;
    }
    else if ((c >> 3) == 0x1E && index + 3 < str.size()) {
        uint32_t cp = ((c & 0x07) << 18)
            | ((static_cast<unsigned char>(str[index + 1]) & 0x3F) << 12)
            | ((static_cast<unsigned char>(str[index + 2]) & 0x3F) << 6)
            | (static_cast<unsigned char>(str[index + 3]) & 0x3F);
        index += 4;
        return cp;
    }
    index += 1;
    return '?';
}