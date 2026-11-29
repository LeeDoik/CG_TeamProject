#pragma once
#include "UIComponent.h"
#include "Texture.h"
#include "json.hpp"
#include <string>
#include <map>
using json = nlohmann::json;

class UIImage : public UIComponent {
public:
    Texture* texture = nullptr;
    vec4 color = vec4(1.0f, 1.0f, 1.0f, 1.0f);

    UIImage() = default;
    UIImage(Texture* tex, vec2 pos, vec2 sz, vec4 col = vec4(1.0f)) : texture(tex), color(col) {
        position = pos;
        size = sz;
    }

    void Start() override;

    void RenderUI(const mat4& orthoProj) override;
    static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};