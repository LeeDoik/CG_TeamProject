#pragma once
#include "UIComponent.h"
#include "Font.h"
#include "json.hpp"
#include <string>
#include <map>

using json = nlohmann::json;

enum class TextAlignment {
    Left,
    Center,
    Right
};

class UIText : public UIComponent {
private:
    float CalcLineWidth(const std::string& line, float scale) const;

public:
    Font* font = nullptr;
    std::string text = "";
    float fontSize = 32.0f;
    TextAlignment alignment = TextAlignment::Left;
    glm::vec4 color = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);

    UIText() = default;
    UIText(Font* fnt, const std::string& txt, glm::vec2 pos, float sz = 32.0f,
        TextAlignment align = TextAlignment::Left, glm::vec4 col = glm::vec4(1.0f))
        : font(fnt), text(txt), fontSize(sz), alignment(align), color(col) {
        position = pos;
    }

    // 외부에서 쉽게 제어할 수 있는 함수들
    void SetText(const std::string& newText) { text = newText; }
    void SetFontSize(float newSize) { fontSize = newSize; }
    void SetAlignment(TextAlignment newAlign) { alignment = newAlign; }
    void SetColor(const glm::vec4& newColor) { color = newColor; }

    void Start() override;
    void RenderUI(const glm::mat4& orthoProj) override;
    static Component* CreateFromJson(Object* obj, const json& props, const std::map<std::string, Object*>& spawnedObjects);
};