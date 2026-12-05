#pragma once
#include "Component.h"
#include "PaperFlip.h"
#include "json.hpp"
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
#include <string>
#include <map>
#include <optional>

using namespace glm;
using json = nlohmann::json;

class Texture;
class Object;
class Camera;

// XY 평면에 종이를 세운다. 앞면은 +z이고 피벗은 충돌 상자 바닥 가운데에 맞춘다.
// 충돌 상자가 없으면 오브젝트의 위치가 기준이다.
class SpriteRenderer : public Component {
public:
	Texture* texture = nullptr;
	vec2 pivot = vec2(0.5f, 0.0f);		// 그림의 기준점. UV 원점은 왼쪽 아래
	vec2 worldSize = vec2(0.75f, 1.0f);	// 그림 전체의 월드 크기
	bool flipX = false;					// 왼쪽을 볼 때 UV를 뒤집는다. TurnPaper에서는 그림판이 돈다.
	bool billboardY = false;			// 세로축 기준 빌보드
	vec4 tint = vec4(1.0f);				// 그림 색에 곱하는 색
	float alphaCutoff = 0.1f;			// 이 알파값보다 투명한 픽셀은 깊이도 쓰지 않는다.
	float depthPull2D = 0.9f;			// 2D 깊이 당김 비율. 0이면 실제 깊이로 그린다.

	vec3 offset = vec3(0.0f);				// 기준점에서 그림까지의 거리(월드 좌표)
	vec2 uvScale = vec2(1.0f);				// UV 반복 횟수
	vec2 uvOffset = vec2(0.0f);				// 스크롤할 UV 거리
	vec4 uvRect = vec4(0.0f, 0.0f, 1.0f, 1.0f);	// 가로로 반복할 UV 영역 (u, v, 폭, 높이)
	bool additive = false;					// 등불 빛무리용 가산 블렌딩
	bool depthWrite = true;					// 빛무리와 배경판은 깊이 쓰기를 끈다.

	float paperRim = 0.0f; // 그림 높이에 대한 테두리 폭. 테두리가 있으면 2D 그림자도 그린다.

	void Render(Camera* activeCamera) override;
	void TurnPaper(bool faceLeft, float deltaTime);

	vec3 GetAnchor();
	mat4 GetModelMatrix(Camera* activeCamera);
	float GetDepthScale(Camera* activeCamera);

	static Component* CreateFromJson(Object* obj, const json& props, const std::map<std::string, Object*>& spawnedObjects);

protected:
	void DrawSprite(Camera* activeCamera, const mat4& model);

private:
	std::optional<PaperFlip> paperFlip;	// 방향을 바꾸며 도는 캐릭터만 사용한다
	bool MirrorUV() const { return flipX && !paperFlip; }

	static GLuint quadVAO;
	static GLuint quadVBO;
	static GLuint quadEBO;
	static void EnsureQuad();
};
