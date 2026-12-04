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

	// 책 펼침 연출(ViewTransition::GetUnfoldMatrix): 메시와 같은 규칙으로 서 있는 자리(anchor)의 깊이를 누른다.
	//  플레이어가 선 깊이가 기준면이므로 플레이어의 발은 같은 자리에 남는다.
	//  그리는 위치만 바뀌고 GetAnchor(충돌 상자 바닥)는 그대로다.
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

	// 정점에는 오른쪽부터 적용된다. 발 기준으로 옮기고 크기를 맞춘 뒤 그 발을 지나는 y축으로 돌린다.
	if (paperFlip) model = rotate(model, paperFlip->Angle(), vec3(0.0f, 1.0f, 0.0f));
	model = scale(model, vec3(worldSize, 1.0f));
	model = translate(model, vec3(-p, 0.0f));
	return model;
}

// 2D에서는 그림이 앞쪽 물체(계단 앞면 z=+1, 땅·벽 앞면 z=+3)에 가려지지 않게,
// 깊이 테스트에서만 카메라까지 거리를 줄인 것처럼 계산한다 (Sprite_vertex.glsl의 depthScale).
//  - 그림의 화면 위치·크기, 충돌 상자, Transform은 그대로다. 깊이 값만 바뀐다.
//  - 0.9: 2D 카메라는 바라보는 점에서 50칸 떨어져 있으므로 깊이로는 카메라 앞 5칸, 즉 45칸 당긴다.
//    장면 앞뒤 폭은 6칸(z -3 ~ +3)이고 3D에서 안쪽(z -2.75)으로 갔다가 2D로 돌아와도
//    앞쪽 물체보다 확실히 앞이다. 1(카메라 바로 앞)까지 당기지 않는 것은
//    스프라이트끼리의 앞뒤 순서를 남기고, near 평면(0.1칸) 밖으로 나가 잘리지 않게 하기 위해서다.
//  - E 전환 중에는 카메라가 얼마나 3D인지(ViewTransition::GetCameraBlend, 카메라 각도·거리와 같은 값)에 맞춰 줄어,
//    3D에 가까워질수록 실제 깊이로 돌아온다. 3D(1)에서는 당기지 않아 전과 똑같이 그린다.
//    "화면이 정면에 가까운 동안은 종이 인형을 앞에 보인다"는 규칙이라 물체별 펼침 배율 s가 아니라 카메라 값을 따른다.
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
	glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);	// additive: 빛무리처럼 밝게 더한다 (manifest: SRC_ALPHA / ONE)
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
		// 정면 그림이 선으로 줄어드는 순간에는 중앙을 가로지르는 얇은 종이 단면도 보인다.
		// 같은 사각형을 발의 세로축에 세워 깊이 방향 두께 0.025칸을 준다.
		mat4 edge = translate(model, vec3(pivot.x, 0.0f, 0.0f));
		edge = rotate(edge, radians(90.0f), vec3(0.0f, 1.0f, 0.0f));
		edge = scale(edge, vec3(0.025f, 1.0f, 1.0f));
		edge = translate(edge, vec3(-0.5f, 0.0f, 0.0f));
		glUniformMatrix4fv(modelLoc, 1, GL_FALSE, value_ptr(edge));
		glUniform1i(paperEdgeLoc, GL_TRUE);
		glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, 0);
		glUniform1i(paperEdgeLoc, GL_FALSE);	// 같은 셰이더를 쓰는 다음 그림은 원래 색으로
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

			// 감싸기(CLAMP_TO_EDGE)와 밉맵 없는 GL_LINEAR는 Texture::Sprite가 로드할 때 정한다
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
