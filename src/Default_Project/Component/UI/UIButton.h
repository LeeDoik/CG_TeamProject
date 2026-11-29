#pragma once
#include "UIComponent.h"
#include "Texture.h"
#include "json.hpp"
#include <string>
#include <map>
#include <functional>

class Object;
class InputManager;
class UIImage;

class UIButton : public UIComponent {
private:
    InputManager* inputManager = nullptr;
    UIImage* targetImage = nullptr;

    bool isHovered = false;
    bool isPressed = false;
    bool wasMouseDown = false;
    bool hasCustomRect = false;

    glm::vec4 currentColor = glm::vec4(1.0f);
    Texture* currentTexture = nullptr;

    static GLuint fallbackWhiteTex;
    static GLuint GetFallbackWhiteTexture();

    // 일반/정적 함수 포인터 + 파라미터 1개 이상 바인딩 (0개일 때는 std::function<void()>가 처리하여 모호성 방지)
    template <typename Func, typename Arg1, typename... Args>
    static std::function<void()> BindFunc(Func func, Arg1 arg1, Args... args) {
        return [func, arg1, args...]() {
            func(arg1, args...);
            };
    }

    // 클래스 멤버 함수 포인터 + 파라미터 0개 이상 바인딩
    template <typename T, typename Ret, typename... FuncArgs, typename... CallArgs>
    static std::function<void()> BindMember(T* instance, Ret(T::* memberFunc)(FuncArgs...), CallArgs... args) {
        if (instance && memberFunc) {
            return [instance, memberFunc, args...]() {
                (instance->*memberFunc)(args...);
                };
        }
        return nullptr;
    }

public:
    bool interactable = true;

    // 상태별 텍스처 (생략 시 기본 texture 유지)
    Texture* normalTexture = nullptr;
    Texture* hoverTexture = nullptr;
    Texture* pressedTexture = nullptr;

    // 상태별 색상 틴트
    glm::vec4 normalColor = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    glm::vec4 hoverColor = glm::vec4(0.85f, 0.85f, 0.85f, 1.0f);
    glm::vec4 pressedColor = glm::vec4(0.65f, 0.65f, 0.65f, 1.0f);
    glm::vec4 disabledColor = glm::vec4(0.5f, 0.5f, 0.5f, 0.7f);

    // 단계별 이벤트 콜백
    std::function<void()> onPress = nullptr;    // 버튼 위에서 처음 눌렀을 때 (1회)
    std::function<void()> onHold = nullptr;     // 누르고 있는 동안 (매 프레임)
    std::function<void()> onClick = nullptr;    // 버튼 위에서 눌렀다가 버튼 안에서 뗐을 때 (1회)
    std::function<void()> onRelease = nullptr;  // 누른 상태에서 마우스를 뗐을 때 (커서 위치 무관, 1회)

    UIButton() = default;
    UIButton(glm::vec2 pos, glm::vec2 sz, Texture* tex = nullptr, std::function<void()> callback = nullptr)
        : normalTexture(tex), currentTexture(tex), onClick(callback) {
        position = pos;
        size = sz;
        hasCustomRect = true;
    }

    // 1) 처음 눌렀을 때
    void SetOnPress(std::function<void()> callback) { onPress = callback; }
    template <typename Func, typename Arg1, typename... Args>
    void SetOnPress(Func func, Arg1 arg1, Args... args) { onPress = BindFunc(func, arg1, args...); }
    template <typename T, typename Ret, typename... FuncArgs, typename... CallArgs>
    void SetOnPress(T* instance, Ret(T::* memberFunc)(FuncArgs...), CallArgs... args) { onPress = BindMember(instance, memberFunc, args...); }

    // 2) 누르고 있을 때
    void SetOnHold(std::function<void()> callback) { onHold = callback; }
    template <typename Func, typename Arg1, typename... Args>
    void SetOnHold(Func func, Arg1 arg1, Args... args) { onHold = BindFunc(func, arg1, args...); }
    template <typename T, typename Ret, typename... FuncArgs, typename... CallArgs>
    void SetOnHold(T* instance, Ret(T::* memberFunc)(FuncArgs...), CallArgs... args) { onHold = BindMember(instance, memberFunc, args...); }

    // 3) 눌렀다가 버튼 안에서 뗐을 때 (일반 클릭)
    void SetOnClick(std::function<void()> callback) { onClick = callback; }
    template <typename Func, typename Arg1, typename... Args>
    void SetOnClick(Func func, Arg1 arg1, Args... args) { onClick = BindFunc(func, arg1, args...); }
    template <typename T, typename Ret, typename... FuncArgs, typename... CallArgs>
    void SetOnClick(T* instance, Ret(T::* memberFunc)(FuncArgs...), CallArgs... args) { onClick = BindMember(instance, memberFunc, args...); }

    // 4) 누른 후 마우스를 뗐을 때 (커서 위치 무관)
    void SetOnRelease(std::function<void()> callback) { onRelease = callback; }
    template <typename Func, typename Arg1, typename... Args>
    void SetOnRelease(Func func, Arg1 arg1, Args... args) { onRelease = BindFunc(func, arg1, args...); }
    template <typename T, typename Ret, typename... FuncArgs, typename... CallArgs>
    void SetOnRelease(T* instance, Ret(T::* memberFunc)(FuncArgs...), CallArgs... args) { onRelease = BindMember(instance, memberFunc, args...); }

    void Start() override;
    void Update(float deltaTime) override;
    void RenderUI(const glm::mat4& orthoProj) override;

    static Component* CreateFromJson(
        Object* obj,
        const nlohmann::json& props,
        const std::map<std::string, Object*>& spawnedObjects
    );
};