#pragma once
#include "Component.h"
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <gl/glm/glm.hpp>

using namespace glm;

class UIComponent : public Component {
protected:
    static GLuint quadVAO;
    static GLuint quadVBO;
    static void InitQuad();
    static void DrawQuad();

public:
    vec2 position = vec2(0.0f, 0.0f); // 스크린 좌하단 기준 픽셀 좌표
    vec2 size = vec2(100.0f, 100.0f); // 픽셀 크기 (width, height)
    int layer = 0;                    // 값이 클수록 나중에 그려져 맨 앞에 표시

    virtual ~UIComponent() = default;
    virtual void RenderUI(const mat4& orthoProj) = 0;
};