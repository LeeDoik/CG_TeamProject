#include "SpriteRenderer.h"
#include "Texture.h"
#include "Object.h"
#include "Transform.h"
#include "Camera.h"
#include "BoxCollider.h"
#include "ViewTransition.h"
#include <cmath>
#include <gl/glm/gtc/type_ptr.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>
using namespace std;

extern map<string, GLuint> shaders;
extern map<string, Texture*> textureChache;

GLuint SpriteRenderer::quadVAO = 0;
GLuint SpriteRenderer::quadVBO = 0;
GLuint SpriteRenderer::quadEBO = 0;

void SpriteRenderer::EnsureQuad() {
	if (quadVAO != 0) return;

	const float vertices[] = {
		0.0f, 0.0f, 0.0f,	0.0f, 0.0f,	// 왼쪽 아래
		1.0f, 0.0f, 0.0f,	1.0f, 0.0f,	// 오른쪽 아래
		1.0f, 1.0f, 0.0f,	1.0f, 1.0f,	// 오른쪽 위
		0.0f, 1.0f, 0.0f,	0.0f, 1.0f	// 왼쪽 위
	};
	const GLuint indices[] = { 0, 1, 2, 0, 2, 3 };

	glGenVertexArrays(1, &quadVAO);
	glBindVertexArray(quadVAO);

	glGenBuffers(1, &quadVBO);
	glBindBuffer(GL_ARRAY_BUFFER, quadVBO);
	glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

	glGenBuffers(1, &quadEBO);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, quadEBO);
	glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(indices), indices, GL_STATIC_DRAW);

	// 위치: 속성 0
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);

	// UV: 속성 1
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(1);

	glBindVertexArray(0);
}

vec3 SpriteRenderer::GetAnchor() {
	BoxCollider* box = gameObject->GetComponent<BoxCollider>();
	if (box) {
		return vec3((box->minPos.x + box->maxPos.x) * 0.5f, box->minPos.y, (box->minPos.z + box->maxPos.z) * 0.5f);
	}
	Transform* tr = gameObject->GetComponent<Transform>();
	return tr ? tr->worldPosition : vec3(0.0f);
}

void SpriteRenderer::TurnPaper(bool faceLeft, float deltaTime) {
	flipX = faceLeft;
	if (!paperFlip) paperFlip.emplace();
	paperFlip->Update(faceLeft, deltaTime);
}

mat4 SpriteRenderer::GetModelMatrix(Camera* activeCamera) {
	vec3 anchor = GetAnchor() + offset;
	vec2 p = MirrorUV() ? vec2(1.0f - pivot.x, pivot.y) : pivot;

	// 발 위치를 기준으로 메시와 같은 비율로 깊이를 누른다.
	float halfWidth = 0.5f * worldSize.x;
	mat4 unfold = ViewTransition::UnfoldMatrixFor(activeCamera, gameObject, anchor.x - halfWidth, anchor.x + halfWidth);
	anchor = vec3(unfold * vec4(anchor, 1.0f));

	mat4 model = translate(mat4(1.0f), anchor);
	// 실제 깊이로 그리는 종이는 방향을 틀 때 앞으로 나온 모서리도 지형과 같은 비율로 눌러야 한다.
	if (depthPull2D == 0.0f) model = scale(model, vec3(1.0f, 1.0f, unfold[2][2]));

	if (billboardY && activeCamera) {
		Transform* camTr = activeCamera->gameObject->GetComponent<Transform>();
		if (camTr) {
			vec3 toCam = camTr->worldPosition - anchor;
			if (toCam.x * toCam.x + toCam.z * toCam.z > 1e-6f) {
				model = rotate(model, std::atan2(toCam.x, toCam.z), vec3(0.0f, 1.0f, 0.0f));
			}
		}
	}

	// 발을 원점에 맞춘 뒤 크기를 바꾸고 발을 지나는 세로축으로 돌린다.
	if (paperFlip) model = rotate(model, paperFlip->Angle(), vec3(0.0f, 1.0f, 0.0f));
	model = scale(model, vec3(worldSize, 1.0f));
	model = translate(model, vec3(-p, 0.0f));
	return model;
}

// 정면에서 인형이 계단에 가리지 않도록 깊이 검사에 쓰는 값만 당긴다.
// 책을 펼칠 때는 카메라 각도에 맞춰 원래 깊이로 돌아간다.
float SpriteRenderer::GetDepthScale(Camera* activeCamera) {
	float flat = 0.0f;

	ViewTransition* view = activeCamera->gameObject->GetComponent<ViewTransition>();
	if (view) flat = 1.0f - view->GetCameraBlend();
	else if (activeCamera->isOrthographic) flat = 1.0f;

	return 1.0f - depthPull2D * flat;
}

void SpriteRenderer::Render(Camera* activeCamera) {
	if (!texture || texture->id == 0 || !activeCamera) return;

	DrawSprite(activeCamera, GetModelMatrix(activeCamera));
}

void SpriteRenderer::DrawSprite(Camera* activeCamera, const mat4& model) {
	auto it = shaders.find("Sprite");
	if (it == shaders.end()) return;
	GLuint program = it->second;

	EnsureQuad();
	glUseProgram(program);

	static GLuint cachedProgram = 0;
	static GLint modelLoc = -1, viewLoc = -1, projLoc = -1;
	static GLint flipXLoc = -1, tintLoc = -1, alphaCutoffLoc = -1, depthScaleLoc = -1, spriteTexLoc = -1;
	static GLint uvScaleLoc = -1, uvOffsetLoc = -1, uvRectLoc = -1, useRectLoc = -1;
	static GLint paperEdgeLoc = -1, paperCutLoc = -1;

	if (cachedProgram != program) {
		cachedProgram = program;
		modelLoc = glGetUniformLocation(program, "model");
		viewLoc = glGetUniformLocation(program, "view");
		projLoc = glGetUniformLocation(program, "proj");
		flipXLoc = glGetUniformLocation(program, "flipX");
		tintLoc = glGetUniformLocation(program, "tint");
		alphaCutoffLoc = glGetUniformLocation(program, "alphaCutoff");
		depthScaleLoc = glGetUniformLocation(program, "depthScale");
		spriteTexLoc = glGetUniformLocation(program, "spriteTex");
		uvScaleLoc = glGetUniformLocation(program, "uvScale");
		uvOffsetLoc = glGetUniformLocation(program, "uvOffset");
		uvRectLoc = glGetUniformLocation(program, "uvRect");
		useRectLoc = glGetUniformLocation(program, "useRect");
		paperEdgeLoc = glGetUniformLocation(program, "paperEdge");
		paperCutLoc = glGetUniformLocation(program, "paperCut");
	}

	if (modelLoc != -1) glUniformMatrix4fv(modelLoc, 1, GL_FALSE, value_ptr(model));
	if (viewLoc != -1) glUniformMatrix4fv(viewLoc, 1, GL_FALSE, value_ptr(activeCamera->GetViewMatrix()));
	if (projLoc != -1) glUniformMatrix4fv(projLoc, 1, GL_FALSE, value_ptr(activeCamera->GetProjectionMatrix()));
	if (flipXLoc != -1) glUniform1i(flipXLoc, MirrorUV() ? 1 : 0);
	if (tintLoc != -1) glUniform4fv(tintLoc, 1, value_ptr(tint));
	if (alphaCutoffLoc != -1) glUniform1f(alphaCutoffLoc, alphaCutoff);
	if (depthScaleLoc != -1) glUniform1f(depthScaleLoc, GetDepthScale(activeCamera));
	if (spriteTexLoc != -1) glUniform1i(spriteTexLoc, 0);
	if (uvScaleLoc != -1) glUniform2fv(uvScaleLoc, 1, value_ptr(uvScale));
	if (uvOffsetLoc != -1) glUniform2fv(uvOffsetLoc, 1, value_ptr(uvOffset));
	if (uvRectLoc != -1) glUniform4fv(uvRectLoc, 1, value_ptr(uvRect));
	if (useRectLoc != -1) glUniform1i(useRectLoc, (uvRect != vec4(0.0f, 0.0f, 1.0f, 1.0f)) ? 1 : 0);

	texture->Bind(0);

	GLboolean cullWasOn = glIsEnabled(GL_CULL_FACE);
	GLboolean blendWasOn = glIsEnabled(GL_BLEND);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);	// 빛무리는 가산 블렌딩을 쓴다.
	if (!depthWrite) glDepthMask(GL_FALSE);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

	glBindVertexArray(quadVAO);
	if (paperRim > 0.0f) {
		ViewTransition* view = activeCamera->gameObject->GetComponent<ViewTransition>();
		float flat = view ? 1.0f - view->GetCameraBlend() : (activeCamera->isOrthographic ? 1.0f : 0.0f);
		if (flat > 0.01f) {
			glDepthMask(GL_FALSE);
			glUniform2f(paperCutLoc, 0.0f, 0.32f * flat);
			glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
			glDepthMask(depthWrite ? GL_TRUE : GL_FALSE);
		}
		glUniform2f(paperCutLoc, paperRim, 0.0f);
	}
	glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
	if (paperRim > 0.0f) glUniform2f(paperCutLoc, 0.0f, 0.0f);
	if (paperFlip && std::abs(paperFlip->Angle() - radians(90.0f)) < radians(12.0f)) {
		// 정면 그림과 직각으로 폭 0.025칸의 종이 단면을 그린다.
		mat4 edge = translate(model, vec3(pivot.x, 0.0f, 0.0f));
		edge = rotate(edge, radians(90.0f), vec3(0.0f, 1.0f, 0.0f));
		edge = scale(edge, vec3(0.025f, 1.0f, 1.0f));
		edge = translate(edge, vec3(-0.5f, 0.0f, 0.0f));
		glUniformMatrix4fv(modelLoc, 1, GL_FALSE, value_ptr(edge));
		glUniform1i(paperEdgeLoc, GL_TRUE);
		glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
		glUniform1i(paperEdgeLoc, GL_FALSE);	// 다음 스프라이트는 일반 색으로 그린다.
	}
	glBindVertexArray(0);

	if (!depthWrite) glDepthMask(GL_TRUE);
	if (additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	if (cullWasOn) glEnable(GL_CULL_FACE);
	if (!blendWasOn) glDisable(GL_BLEND);
	glBindTexture(GL_TEXTURE_2D, 0);
}

Component* SpriteRenderer::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	SpriteRenderer* sr = obj->AddComponent<SpriteRenderer>();

	if (props.contains("texture")) {
		string texKey = props["texture"].get<string>();

		// 1. main.cpp의 textureChache에 이미 등록된 키가 있으면 재사용
		auto cacheIt = textureChache.find(texKey);
		if (cacheIt != textureChache.end()) {
			sr->texture = cacheIt->second;
		}
		else {
			// 2. 없으면 파일 경로로 로드 (Texture 생성자가 "Assets/"를 붙이므로 중복 제거)
			string filePath = texKey;
			if (filePath.rfind("Assets/", 0) == 0 || filePath.rfind("Assets\\", 0) == 0) {
				filePath = filePath.substr(7);
			}

			// 필터와 가장자리 처리는 Texture::Sprite에서 정한다.
			Texture* loadedTex = new Texture(filePath, Texture::Sprite);
			if (loadedTex->id != 0) {
				textureChache[texKey] = loadedTex;
				sr->texture = loadedTex;
			}
			else {
				delete loadedTex;
			}
		}
	}

	if (props.contains("pivot")) sr->pivot = vec2(props["pivot"][0], props["pivot"][1]);
	if (props.contains("worldSize")) sr->worldSize = vec2(props["worldSize"][0], props["worldSize"][1]);
	else if (props.contains("height") && sr->texture && sr->texture->height > 0) {
		float h = props["height"];
		sr->worldSize = vec2(h * sr->texture->width / sr->texture->height, h);
	}
	if (props.contains("flipX")) sr->flipX = props["flipX"];
	if (props.contains("billboardY")) sr->billboardY = props["billboardY"];
	if (props.contains("alphaCutoff")) sr->alphaCutoff = props["alphaCutoff"];
	if (props.contains("depthPull2D")) sr->depthPull2D = props["depthPull2D"];
	if (props.contains("paperRim")) sr->paperRim = props["paperRim"];
	if (props.contains("tint")) sr->tint = vec4(props["tint"][0], props["tint"][1], props["tint"][2], props["tint"][3]);

	return sr;
}

REGISTER_COMPONENT(SpriteRenderer)
