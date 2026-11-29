#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "Font.h"
#include <fstream>
#include <vector>
#include <iostream>

Font::Font(const std::string& ttfPath, float pixelHeight) : basePixelHeight(pixelHeight) {
	std::string fontFilePath = "Assets/Font/" + ttfPath;
    std::ifstream file(fontFilePath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "폰트 로드 실패: " << fontFilePath << std::endl;
        return;
    }

    size_t fileSize = static_cast<size_t>(file.tellg());
    file.seekg(0, std::ios::beg);
    std::vector<unsigned char> fontBuffer(fileSize);
    file.read(reinterpret_cast<char*>(fontBuffer.data()), fileSize);

    const int atlasW = 4096;
    const int atlasH = 4096;
    std::vector<unsigned char> atlasBitmap(atlasW * atlasH, 0);

    stbtt_pack_context spc;
    stbtt_PackBegin(&spc, atlasBitmap.data(), atlasW, atlasH, 0, 1, nullptr);
    stbtt_PackSetOversampling(&spc, 1, 1);

    std::vector<stbtt_packedchar> asciiChars(95);       // 0x0020 ~ 0x007E
    std::vector<stbtt_packedchar> hangulChars(11172);   // 0xAC00 ~ 0xD7A3

    stbtt_pack_range ranges[2] = {};
    ranges[0].font_size = pixelHeight;
    ranges[0].first_unicode_codepoint_in_range = 32;
    ranges[0].num_chars = 95;
    ranges[0].chardata_for_range = asciiChars.data();

    ranges[1].font_size = pixelHeight;
    ranges[1].first_unicode_codepoint_in_range = 0xAC00;
    ranges[1].num_chars = 11172;
    ranges[1].chardata_for_range = hangulChars.data();

    stbtt_PackFontRanges(&spc, fontBuffer.data(), 0, ranges, 2);
    stbtt_PackEnd(&spc);

    glGenTextures(1, &atlasTextureID);
    glBindTexture(GL_TEXTURE_2D, atlasTextureID);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlasW, atlasH, 0, GL_RED, GL_UNSIGNED_BYTE, atlasBitmap.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, 0);

    auto registerGlyph = [&](uint32_t codepoint, const stbtt_packedchar& pc) {
        GlyphInfo info;
        float w = static_cast<float>(pc.x1 - pc.x0);
        float h = static_cast<float>(pc.y1 - pc.y0);
        info.size = glm::vec2(w, h);
        info.offset = glm::vec2(pc.xoff, -pc.yoff2);
        info.advance = pc.xadvance;
        info.uvRect = glm::vec4(
            pc.x0 / static_cast<float>(atlasW),
            pc.y1 / static_cast<float>(atlasH),
            w / static_cast<float>(atlasW),
            -h / static_cast<float>(atlasH)
        );
        glyphs[codepoint] = info;
        };

    for (int i = 0; i < 95; ++i) registerGlyph(32 + i, asciiChars[i]);
    for (int i = 0; i < 11172; ++i) registerGlyph(0xAC00 + i, hangulChars[i]);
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