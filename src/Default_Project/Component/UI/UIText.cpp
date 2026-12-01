#include "UI/UIText.h"
#include "Object.h"
#include "AppContext.h"
#include <gl/glm/gtc/matrix_transform.hpp>
#include <sstream>

using namespace std;
using namespace glm;

extern map<string, GLuint> shaders;
extern map<string, Font*> fontChache;

void UIText::Start()
{
    gameObject->ctx.pendingUIComponents.push_back(this);
}

float UIText::MeasureLine(const string& line) const
{
    if (!font) return 0.0f;

    const float scale = fontSize / font->basePixelHeight;
    float width = 0.0f;
    size_t idx = 0;
    while (idx < line.size()) {
        uint32_t cp = Font::NextUTF8Codepoint(line, idx);
        auto it = font->glyphs.find(cp);
        if (it == font->glyphs.end()) it = font->glyphs.find('?');
        if (it != font->glyphs.end()) {
            width += it->second.advance * scale;
        }
    }
    return width;
}

void UIText::RenderUI(const mat4& orthoProj)
{
    if (!font || font->atlasTextureID == 0 || text.empty()) return;

    GLuint shader = shaders["UI"];
    glUseProgram(shader);

    glUniformMatrix4fv(glGetUniformLocation(shader, "uProjection"), 1, GL_FALSE, &orthoProj[0][0]);
    glUniform4fv(glGetUniformLocation(shader, "uColor"), 1, &color[0]);
    glUniform1f(glGetUniformLocation(shader, "uFillAmount"), 1.0f);
    glUniform1i(glGetUniformLocation(shader, "uIsFont"), 1);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, font->atlasTextureID);
    glUniform1i(glGetUniformLocation(shader, "uTexture"), 0);

    float scaleFactor = fontSize / font->basePixelHeight;
    float lineHeight = fontSize * 1.25f;
    float cursorY = position.y;

    // 줄바꿈('\n') 단위로 분리해 각 줄마다 정렬 적용
    stringstream ss(text);
    string line;
    while (getline(ss, line, '\n')) {
        float lineWidth = MeasureLine(line);
        float cursorX = position.x;

        if (alignment == TextAlignment::Center) {
            cursorX = position.x - (lineWidth * 0.5f);
        }
        else if (alignment == TextAlignment::Right) {
            cursorX = position.x - lineWidth;
        }

        size_t idx = 0;
        while (idx < line.size()) {
            uint32_t cp = Font::NextUTF8Codepoint(line, idx);
            auto it = font->glyphs.find(cp);
            if (it == font->glyphs.end()) it = font->glyphs.find('?');
            if (it == font->glyphs.end()) continue;

            const GlyphInfo& g = it->second;

            if (g.size.x > 0.0f && g.size.y > 0.0f) {
                float xpos = cursorX + g.offset.x * scaleFactor;
                float ypos = cursorY + g.offset.y * scaleFactor;
                float w = g.size.x * scaleFactor;
                float h = g.size.y * scaleFactor;

                mat4 model = mat4(1.0f);
                model = translate(model, vec3(xpos, ypos, 0.0f));
                model = scale(model, vec3(w, h, 1.0f));

                glUniformMatrix4fv(glGetUniformLocation(shader, "uModel"), 1, GL_FALSE, &model[0][0]);
                glUniform4fv(glGetUniformLocation(shader, "uUVRect"), 1, &g.uvRect[0]);

                DrawQuad();
            }

            cursorX += g.advance * scaleFactor;
        }

        cursorY -= lineHeight;
    }
}

Component* UIText::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
    UIText* uiText = obj->AddComponent<UIText>();

    string fontName = props.contains("font") ? props["font"].get<string>() : "Default";
    if (fontChache.count(fontName)) {
        uiText->font = fontChache[fontName];
    }

    if (props.contains("text")) uiText->text = props["text"];
    if (props.contains("fontSize")) uiText->fontSize = props["fontSize"];
    if (props.contains("position")) uiText->position = vec2(props["position"][0], props["position"][1]);
    if (props.contains("color")) uiText->color = vec4(props["color"][0], props["color"][1], props["color"][2], props["color"][3]);
    if (props.contains("layer")) uiText->layer = props["layer"];

    if (props.contains("alignment")) {
        string alignStr = props["alignment"];
        if (alignStr == "Center") uiText->alignment = TextAlignment::Center;
        else if (alignStr == "Right") uiText->alignment = TextAlignment::Right;
        else uiText->alignment = TextAlignment::Left;
    }

    return uiText;
}

REGISTER_COMPONENT(UIText);