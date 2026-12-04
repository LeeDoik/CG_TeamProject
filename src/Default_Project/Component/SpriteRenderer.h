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

// 종이 스프라이트(텍스처를 입힌 사각형 한 장)를 그리는 컴포넌트
//  - 사각형은 XY 평면에 세로로 선 종이 한 장이다 (앞면이 +z, 2D 카메라 쪽).
//    2D 화면에서는 그림이 그대로 보이고, 3D 화면에서는 그 자리에 선 종이 인형처럼 보인다.
//    billboardY를 켜면 세로축으로만 돌아 카메라 쪽을 본다 (지금 카메라는 좌우로 돌지 않아 결과가 같다).
//  - 그림 안의 기준점(pivot)이 월드 기준점(anchor)에 오도록 놓는다.
//    anchor: 같은 오브젝트에 BoxCollider가 있으면 충돌 상자 바닥 가운데, 없으면 Transform 위치
//  - Transform의 회전·크기는 쓰지 않는다 (플레이어 Transform의 크기는 충돌 상자 크기다)
//  - 앞·뒷면을 모두 그린다 (그리는 동안 면 컬링을 끈다)
//  - 반투명 그림이라 불투명 물체를 다 그린 뒤에 그린다 (main.cpp DrawScene이 순서를 맞춘다)
//  - 2D에서는 기본적으로 깊이 테스트에서만 카메라 쪽으로 당긴다 (GetDepthScale).
//    depthPull2D가 0인 책벌레는 접힌 책의 실제 깊이에서 벽에 가려진다.
//    그림 위치·크기와 충돌 상자는 그대로다. 3D에서는 실제 깊이대로 가려진다.
//  - 책 펼침 연출: 서 있는 자리(anchor)의 깊이를 메시와 같은 눌림 행렬로 누른다 (ViewTransition::GetUnfoldMatrix).
//    실제 깊이로 그릴 때는 회전한 그림의 앞뒤 폭에도 같은 배율을 적용한다.
class SpriteRenderer : public Component {
public:
	Texture* texture = nullptr;
	vec2 pivot = vec2(0.5f, 0.0f);		// 그림 안 기준점, UV 좌표 ((0,0) = 그림 왼쪽 아래)
	vec2 worldSize = vec2(0.75f, 1.0f);	// 그림(캔버스) 전체의 월드 크기 (가로, 세로)
	bool flipX = false;					// 왼쪽을 봄. 보통은 UV를 뒤집고, TurnPaper를 쓰면 그림판이 돈다
	bool billboardY = false;			// true면 세로축으로 돌아 카메라를 본다
	vec4 tint = vec4(1.0f);				// 그림 색에 곱하는 색
	float alphaCutoff = 0.1f;			// 이보다 투명한 픽셀은 버린다 (깊이도 안 씀)
	float depthPull2D = 0.9f;			// 2D에서 깊이 테스트할 때 카메라까지 거리를 줄이는 비율 (0 = 당기지 않음, 1보다 작게)

	// [아트 연결] 소품·배경판용. 기본값이면 전과 똑같이 그린다
	vec3 offset = vec3(0.0f);				// anchor에서 더 옮길 위치(월드 칸). 한 오브젝트에 그림을 여러 장 붙일 때(가시 여러 줄, 조각 + 반짝이)
	vec2 uvScale = vec2(1.0f);				// 사각형 안에 그림을 몇 번 되풀이할지 (가로, 세로). 1이면 한 장
	vec2 uvOffset = vec2(0.0f);				// 그림을 밀어 읽는 양 (배경판 가로 스크롤)
	vec4 uvRect = vec4(0.0f, 0.0f, 1.0f, 1.0f);	// 되풀이할 그림 안 영역 (u, v, 폭, 높이). 가로는 이 영역만 되풀이, 세로는 한 번. 기본은 그림 전체
	bool additive = false;					// true면 더해서 섞는다 (GL_SRC_ALPHA, GL_ONE). 등불 빛무리
	bool depthWrite = true;					// false면 깊이를 쓰지 않는다 (빛무리, 배경판)

	float paperRim = 0.0f; // 그림 높이에 대한 종이 테두리 폭. 켠 그림만 2D 실루엣 그림자도 그린다.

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
