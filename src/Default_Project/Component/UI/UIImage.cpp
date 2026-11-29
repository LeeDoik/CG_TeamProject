#include "UI/UIImage.h"
#include "Object.h"
#include "AppContext.h"
#include <gl/glm/gtc/matrix_transform.hpp>
using namespace std;
using namespace glm;

extern map<string, GLuint> shaders;
extern map<string, Texture*> textureChache;

void  UIImage::Start()
{
	gameObject->ctx.pendingUIComponents.push_back(this);
}

void UIImage::RenderUI(const mat4& orthoProj)
{
    if (!texture) return;

    GLuint shader = shaders["UI"];
    glUseProgram(shader);

    mat4 model = mat4(1.0f);
    model = translate(model, vec3(position.x, position.y, 0.0f));
    model = scale(model, vec3(size.x, size.y, 1.0f));

    glUniformMatrix4fv(glGetUniformLocation(shader, "uProjection"), 1, GL_FALSE, &orthoProj[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(shader, "uModel"), 1, GL_FALSE, &model[0][0]);
    glUniform4f(glGetUniformLocation(shader, "uUVRect"), 0.0f, 0.0f, 1.0f, 1.0f);
    glUniform4fv(glGetUniformLocation(shader, "uColor"), 1, &color[0]);
    glUniform1f(glGetUniformLocation(shader, "uFillAmount"), 1.0f);
    glUniform1i(glGetUniformLocation(shader, "uIsFont"), 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture->id); // 엔진의 Texture 클래스 멤버명(id 또는 textureID)에 맞춰 수정
    glUniform1i(glGetUniformLocation(shader, "uTexture"), 0);

    DrawQuad();
}

Component* UIImage::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects)
{
    UIImage* img = obj->AddComponent<UIImage>();

    if (props.contains("texture")) {
        string texName = props["texture"];
        if (textureChache.count(texName)) img->texture = textureChache[texName];
    }
    if (props.contains("position")) img->position = vec2(props["position"][0], props["position"][1]);
    if (props.contains("size")) img->size = vec2(props["size"][0], props["size"][1]);
    if (props.contains("color")) img->color = vec4(props["color"][0], props["color"][1], props["color"][2], props["color"][3]);
    if (props.contains("layer")) img->layer = props["layer"];

    return img;
}

REGISTER_COMPONENT(UIImage);