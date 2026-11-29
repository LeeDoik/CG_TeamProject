#pragma once
#include "UIComponent.h"
#include "Texture.h"
#include "json.hpp"
#include <string>
#include <map>

class Object;

class UIProgressBar : public UIComponent {
private:
    float progress = 1.0f; // 0.0f ~ 1.0f

    static GLuint fallbackWhiteTex;
    static GLuint GetFallbackWhiteTexture();

public:
    bool showBackground = true;

    Texture* backgroundTexture = nullptr;
    Texture* fillTexture = nullptr;

    glm::vec4 backgroundColor = glm::vec4(0.15f, 0.15f, 0.15f, 0.85f);
    glm::vec4 fillColor = glm::vec4(0.2f, 0.85f, 0.35f, 1.0f);
    glm::vec2 padding = glm::vec2(0.0f, 0.0f); // 배경 테두리 안쪽 여백 (픽셀)

    UIProgressBar() = default;
    UIProgressBar(glm::vec2 pos, glm::vec2 sz, float initialProgress = 1.0f) {
        position = pos;
        size = sz;
        SetProgress(initialProgress);
    }

    // 0.0 ~ 1.0 비율로 직접 설정
    void SetProgress(float value) {
        progress = glm::clamp(value, 0.0f, 1.0f);
    }

    // 현재값 / 최대값 형태로 설정 (HP, 게이지 등에 유용)
    void SetValue(float current, float max) {
        if (max <= 0.0f) {
            progress = 0.0f;
            return;
        }
        progress = glm::clamp(current / max, 0.0f, 1.0f);
    }

    float GetProgress() const { return progress; }
    void SetFillColor(const glm::vec4& col) { fillColor = col; }
    void SetBackgroundColor(const glm::vec4& col) { backgroundColor = col; }

    void Start() override;
    void RenderUI(const glm::mat4& orthoProj) override;

    static Component* CreateFromJson(
        Object* obj,
        const nlohmann::json& props,
        const std::map<std::string, Object*>& spawnedObjects
    );
};