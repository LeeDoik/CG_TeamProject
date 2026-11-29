#include "UI/UIProgressBar.h"
#include "Object.h"
#include "AppContext.h"
#include <gl/glm/gtc/matrix_transform.hpp>

using namespace std;
using namespace glm;
using json = nlohmann::json;

extern map<string, GLuint> shaders;
extern map<string, Texture*> textureChache;

GLuint UIProgressBar::fallbackWhiteTex = 0;

GLuint UIProgressBar::GetFallbackWhiteTexture()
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

void UIProgressBar::Start()
{
    gameObject->ctx.pendingUIComponents.push_back(this);
}

void UIProgressBar::RenderUI(const mat4& orthoProj)
{
    GLuint shader = shaders["UI"];
    glUseProgram(shader);

    glUniformMatrix4fv(glGetUniformLocation(shader, "uProjection"), 1, GL_FALSE, &orthoProj[0][0]);
    glUniform4f(glGetUniformLocation(shader, "uUVRect"), 0.0f, 0.0f, 1.0f, 1.0f);
    glUniform1i(glGetUniformLocation(shader, "uIsFont"), 0);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(glGetUniformLocation(shader, "uTexture"), 0);

    // 1. 배경 바 렌더링 (항상 100% 채움)
    if (showBackground) {
        mat4 bgModel = mat4(1.0f);
        bgModel = translate(bgModel, vec3(position.x, position.y, 0.0f));
        bgModel = scale(bgModel, vec3(size.x, size.y, 1.0f));

        glUniformMatrix4fv(glGetUniformLocation(shader, "uModel"), 1, GL_FALSE, &bgModel[0][0]);
        glUniform4fv(glGetUniformLocation(shader, "uColor"), 1, &backgroundColor[0]);
        glUniform1f(glGetUniformLocation(shader, "uFillAmount"), 1.0f);

        GLuint bgTexID = backgroundTexture ? backgroundTexture->id : GetFallbackWhiteTexture();
        glBindTexture(GL_TEXTURE_2D, bgTexID);

        DrawQuad();
    }

    // 2. 전경(Fill) 게이지 렌더링 (progress 비율만큼 X축 클리핑)
    if (progress > 0.0f) {
        vec2 fillPos = position + padding;
        vec2 fillSize = max(vec2(0.0f), size - padding * 2.0f);

        mat4 fillModel = mat4(1.0f);
        fillModel = translate(fillModel, vec3(fillPos.x, fillPos.y, 0.0f));
        fillModel = scale(fillModel, vec3(fillSize.x, fillSize.y, 1.0f));

        glUniformMatrix4fv(glGetUniformLocation(shader, "uModel"), 1, GL_FALSE, &fillModel[0][0]);
        glUniform4fv(glGetUniformLocation(shader, "uColor"), 1, &fillColor[0]);
        glUniform1f(glGetUniformLocation(shader, "uFillAmount"), progress);

        GLuint fillTexID = fillTexture ? fillTexture->id : GetFallbackWhiteTexture();
        glBindTexture(GL_TEXTURE_2D, fillTexID);

        DrawQuad();
    }
}

Component* UIProgressBar::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
    UIProgressBar* bar = obj->AddComponent<UIProgressBar>();

    if (props.contains("backgroundTexture")) {
        string texName = props["backgroundTexture"];
        if (textureChache.count(texName)) bar->backgroundTexture = textureChache[texName];
    }
    if (props.contains("fillTexture")) {
        string texName = props["fillTexture"];
        if (textureChache.count(texName)) bar->fillTexture = textureChache[texName];
    }

    if (props.contains("position")) bar->position = vec2(props["position"][0], props["position"][1]);
    if (props.contains("size")) bar->size = vec2(props["size"][0], props["size"][1]);
    if (props.contains("padding")) bar->padding = vec2(props["padding"][0], props["padding"][1]);

    if (props.contains("backgroundColor")) {
        bar->backgroundColor = vec4(props["backgroundColor"][0], props["backgroundColor"][1], props["backgroundColor"][2], props["backgroundColor"][3]);
    }
    if (props.contains("fillColor")) {
        bar->fillColor = vec4(props["fillColor"][0], props["fillColor"][1], props["fillColor"][2], props["fillColor"][3]);
    }

    if (props.contains("progress")) bar->SetProgress(props["progress"]);
    if (props.contains("showBackground")) bar->showBackground = props["showBackground"];
    if (props.contains("layer")) bar->layer = props["layer"];

    return bar;
}

REGISTER_COMPONENT(UIProgressBar);