#include "UI/UIButton.h"
#include "Audio.h"
#include "UI/UIImage.h"
#include "Object.h"
#include "AppContext.h"
#include "ScreenSize.h"
#include "InputManager.h"
#include <gl/glm/gtc/matrix_transform.hpp>

using namespace std;
using namespace glm;
using json = nlohmann::json;

extern map<string, GLuint> shaders;
extern map<string, Texture*> textureChache;
extern ScreenSize screenSize;

GLuint UIButton::fallbackWhiteTex = 0;

GLuint UIButton::GetFallbackWhiteTexture()
{
    if (fallbackWhiteTex != 0) return fallbackWhiteTex;

    unsigned char whitePixel[4] = { 255, 255, 255, 255 };
    glGenTextures(1, &fallbackWhiteTex);
    glBindTexture(GL_TEXTURE_2D, fallbackWhiteTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, whitePixel);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);

    return fallbackWhiteTex;
}

void UIButton::Start()
{
    gameObject->ctx.pendingUIComponents.push_back(this);
    inputManager = &gameObject->ctx.inputManager;
    targetImage = gameObject->GetComponent<UIImage>();

    if (targetImage) {
        if (!hasCustomRect) {
            position = targetImage->position;
            size = targetImage->size;
        }
        if (!normalTexture) normalTexture = targetImage->texture;
    }

    currentTexture = normalTexture;
    currentColor = normalColor;
}

void UIButton::Update(float deltaTime)
{
    if (!inputManager) return;

    if (targetImage && !hasCustomRect) {
        position = targetImage->position;
        size = targetImage->size;
    }

    if (!interactable) {
        isHovered = false;
        isPressed = false;
        currentColor = disabledColor;
        if (targetImage) targetImage->color = currentColor;
        return;
    }

    // 1. [-1, 1] NDC 마우스 좌표를 (0 ~ width, 0 ~ height) 스크린 픽셀 좌표로 변환
    vec2 ndcMouse = vec2{ inputManager->GetMouseX(), inputManager->GetMouseY() };
    float mouseX = (ndcMouse.x + 1.0f) * 0.5f * static_cast<float>(screenSize.width);
    float mouseY = (ndcMouse.y + 1.0f) * 0.5f * static_cast<float>(screenSize.height);

    // 2. 좌하단 기준 AABB 영역 판정
    isHovered = (mouseX >= position.x && mouseX <= position.x + size.x &&
        mouseY >= position.y && mouseY <= position.y + size.y);

    // 3. 마우스 좌클릭 상태 전이 및 이벤트 호출
    bool isMouseDown = inputManager->GetKeyPressed(GLFW_MOUSE_BUTTON_LEFT);
    bool justPressed = isMouseDown && !wasMouseDown;
    bool justReleased = !isMouseDown && wasMouseDown;
    wasMouseDown = isMouseDown;

    // 처음 눌렀을 때
    if (isHovered && justPressed) {
        isPressed = true;
        if (onPress) onPress();
    }

    // 누르고 있을 때
    if (isPressed && isMouseDown) {
        if (onHold) onHold();
    }

    // 눌렀다가 뗐을 때
    if (justReleased) {
        if (isPressed) {
            if (onRelease) onRelease();
            if (isHovered && onClick) {
                Audio::Play(Audio::Select);
                onClick();
            }
        }
        isPressed = false;
    }

    // 4. 상태별 색상/텍스처 갱신
    if (isPressed) {
        currentColor = pressedColor;
        currentTexture = pressedTexture ? pressedTexture : normalTexture;
    }
    else if (isHovered) {
        currentColor = hoverColor;
        currentTexture = hoverTexture ? hoverTexture : normalTexture;
    }
    else {
        currentColor = normalColor;
        currentTexture = normalTexture;
    }

    if (targetImage) {
        targetImage->color = currentColor;
        if (currentTexture) targetImage->texture = currentTexture;
    }
}

void UIButton::RenderUI(const mat4& orthoProj)
{
    if (targetImage) return;

    GLuint shader = shaders["UI"];
    glUseProgram(shader);

    mat4 model = mat4(1.0f);
    model = translate(model, vec3(position.x, position.y, 0.0f));
    model = scale(model, vec3(size.x, size.y, 1.0f));

    glUniformMatrix4fv(glGetUniformLocation(shader, "uProjection"), 1, GL_FALSE, &orthoProj[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(shader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniform4f(glGetUniformLocation(shader, "uUVRect"), 0.0f, 0.0f, 1.0f, 1.0f);
    glUniform4fv(glGetUniformLocation(shader, "uColor"), 1, &currentColor[0]);
    glUniform1f(glGetUniformLocation(shader, "uFillAmount"), 1.0f);
    glUniform1i(glGetUniformLocation(shader, "uIsFont"), 0);

    glActiveTexture(GL_TEXTURE0);
    GLuint texID = currentTexture ? currentTexture->id : GetFallbackWhiteTexture();
    glBindTexture(GL_TEXTURE_2D, texID);
    glUniform1i(glGetUniformLocation(shader, "uTexture"), 0);

    DrawQuad();
}

Component* UIButton::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
    UIButton* btn = obj->AddComponent<UIButton>();

    if (props.contains("texture")) {
        string texName = props["texture"];
        if (textureChache.count(texName)) btn->normalTexture = textureChache[texName];
    }
    if (props.contains("hoverTexture")) {
        string texName = props["hoverTexture"];
        if (textureChache.count(texName)) btn->hoverTexture = textureChache[texName];
    }
    if (props.contains("pressedTexture")) {
        string texName = props["pressedTexture"];
        if (textureChache.count(texName)) btn->pressedTexture = textureChache[texName];
    }

    if (props.contains("position")) {
        btn->position = vec2(props["position"][0], props["position"][1]);
        btn->hasCustomRect = true;
    }
    if (props.contains("size")) {
        btn->size = vec2(props["size"][0], props["size"][1]);
        btn->hasCustomRect = true;
    }

    if (props.contains("normalColor")) {
        btn->normalColor = vec4(props["normalColor"][0], props["normalColor"][1], props["normalColor"][2], props["normalColor"][3]);
    }
    if (props.contains("hoverColor")) {
        btn->hoverColor = vec4(props["hoverColor"][0], props["hoverColor"][1], props["hoverColor"][2], props["hoverColor"][3]);
    }
    if (props.contains("pressedColor")) {
        btn->pressedColor = vec4(props["pressedColor"][0], props["pressedColor"][1], props["pressedColor"][2], props["pressedColor"][3]);
    }
    if (props.contains("interactable")) btn->interactable = props["interactable"];
    if (props.contains("layer")) btn->layer = props["layer"];

    return btn;
}

REGISTER_COMPONENT(UIButton);