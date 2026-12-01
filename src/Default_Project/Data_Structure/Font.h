#pragma once
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <cstdint>

struct GlyphInfo {
    glm::vec2 size;     // 글자 비트맵 크기 (w, h)
    glm::vec2 offset;   // 베이스라인 기준 오프셋 (xoff, yoff)
    float advance;      // 다음 글자까지 X 이동량
    glm::vec4 uvRect;   // 아틀라스 내 UV 영역 (u, v, uScale, vScale)
};

class Font {
public:
    GLuint atlasTextureID = 0;
    float basePixelHeight = 48.0f;
    std::unordered_map<uint32_t, GlyphInfo> glyphs;

    Font(const std::string& ttfPath, float pixelHeight = 48.0f, const std::string& characters = {});
    ~Font();

    static uint32_t NextUTF8Codepoint(const std::string& str, size_t& index);
};