#pragma once
#include "SpriteRenderer.h"
#include <string>
using namespace std;

class BookWorm;
class Texture;

// ======================================================================
//  레벨 소품·배경판 그림 (PR #11 그림 연결)
//
//  [AI 작성, 담당자 검토·설명] 2026-11-30  기록: docs/AI_활용_기록.md
//
//  그림만 움직인다. 위치·충돌·게임 규칙은 읽기만 하고 바꾸지 않는다.
//  LevelLoader가 붙인다. 레벨 오브젝트 수를 늘리지 않으려고(자동 검사가 장면 오브젝트 수를 센다)
//  소품 그림은 그 소품 오브젝트에, 배경판과 밟힌 책벌레 그림은 "Level" 오브젝트에 컴포넌트로 붙인다.
// ======================================================================

// 배경판 한 겹 (sky → far → near 순서로 Level 오브젝트에 붙는다)
//  - 장면 뒤쪽 깊이(depth)에 선 큰 종이 판. 조명을 받지 않고 그림 색 그대로 그린다(Sprite 셰이더)
//  - 가로는 카메라를 따라 가운데에 놓고 그림만 밀어서(uvOffset) 되풀이한다 → 레벨 길이와 상관없이 끝이 보이지 않는다.
//    scroll이 작을수록 멀리 있는 것처럼 천천히 지나간다(패럴럭스). 세로는 월드에 고정하고 clip 높이에서 자른다.
//  - 배치는 2D용과 3D용 두 벌이다. 3D(40° 내려다보는 원근)는 화면 위 끝이 바닥 높이 근처를 보고, 판이 멀어 작게 보이므로
//    그림을 키우고(imageScale3D) 내려서(imageBottom3D) 화면 위쪽에 하늘·언덕, 바닥 뒤에 덤불이 오게 한다.
//    전환 중에는 ViewTransition의 viewT(smoothstep)로 두 배치를 섞는다.
//  - [책 펼침 연출] 그릴 자리는 SpriteRenderer처럼 눌림 행렬(ViewTransition::GetUnfoldMatrix)을 거친다.
//    2D에서는 판도 플레이어 깊이 쪽으로 납작하게 눌리고(그래도 발판보다 뒤), 3D 전환 때 depth까지 깊이 방향으로 벌어진다.
//    펼침 순서·배율은 Level 오브젝트의 UnfoldLayer가 정한다(LevelLoader AddLevelArt). 판 깊이를 바꾸려면 depth 값만 바꾸면 된다
class BackdropLayer : public SpriteRenderer {
public:
	string layer;						// "sky", "far", "near"
	float depth = -20.0f;				// 판의 z(월드). 장면(z -9 ~ 3)보다 뒤
	float scroll = 0.3f;				// 가로 패럴럭스: 0 = 카메라에 붙음, 1 = 월드에 고정
	float followY = 0.0f;				// 세로로 카메라를 따라가는 정도: 0 = 월드에 고정, 1 = 카메라에 붙음(아주 먼 하늘판).
										//  그림 높이(image…)와 윗변(clipTop)만 따라간다. 아랫변(clipBottom)은 월드에 고정(바닥 아래 책장 높이)
	float cameraRefY = 1.0f;			// followY 기준: 바닥(y 0)에 서 있을 때 2D 카메라 y (바라보는 점 = 발 + 1)
	float cameraRefY3D = 9.1f;			// 같은 때 3D 카메라 y (바라보는 점 + 12.6 × sin 40°)
	float coverWidth = 200.0f;			// 사각형 가로(칸). 3D 원근에서도 화면 양옆이 비지 않게 넉넉히

	// 2D 배치 (직교, 정면)
	vec2 imageSize = vec2(16.0f, 8.0f);	// 그림 한 장의 월드 크기(칸)
	float imageBottom = 0.0f;			// 그림 아랫변의 월드 y
	float clipBottom = -1.6f;			// 이보다 아래는 그리지 않는다(그 아래는 카메라 배경색 = 책장 크림색)
	float clipTop = 20.0f;				// 사각형 윗변. 그림 위로는 그림 맨 윗줄이 이어진다(세로 CLAMP_TO_EDGE)

	// 3D 배치 (viewT = 1)
	float imageScale3D = 1.0f;			// 그림 크기 배율
	float imageBottom3D = 0.0f;
	float clipBottom3D = -1.6f;
	float clipTop3D = 20.0f;

	void Render(Camera* activeCamera) override;
};

// 책벌레 걷기 그림 (책벌레 오브젝트에 BookWorm 뒤로 붙는다)
//  움직인 프레임에만 걷기 4장을 fps로 넘긴다(전환·클리어 대기로 멈추면 그림도 멈춘다). 가는 쪽을 보게 좌우 반전
class BookWormArt : public Component {
public:
	float fps = 8.0f;	// manifest animations.bookworm_walk.fps

	void Start() override;
	void Update(float deltaTime) override;

private:
	BookWorm* worm = nullptr;
	SpriteRenderer* sprite = nullptr;
	Texture* frames[4] = { nullptr, nullptr, nullptr, nullptr };
	float timer = 0.0f;
	float lastX = 0.0f;
	bool hasLastX = false;
};

// 밟힌 책벌레 그림 (Level 오브젝트에 책벌레마다 하나)
//  BookWorm::Kill은 책벌레 오브젝트를 끈다(isValid = false) → 그 오브젝트는 더 그려지지 않으므로,
//  늘 켜져 있는 Level 오브젝트에서 마지막 자리에 납작한 그림을 잠깐 보여 주고 흐리게 지운다.
//  되살아나면(Revive) 다시 숨는다.
class WormSquashFx : public SpriteRenderer {
public:
	float showTime = 0.5f;	// 보이는 시간(초)
	float fadeTime = 0.25f;	// 그중 마지막에 흐려지는 시간(초)

	WormSquashFx(BookWorm* worm, SpriteRenderer* wormSprite) : worm(worm), wormSprite(wormSprite) {}

	void Update(float deltaTime) override;

private:
	BookWorm* worm;
	SpriteRenderer* wormSprite;		// 살아 있을 때 자리·크기·방향을 읽는다
	bool wasAlive = true;
	float timer = 0.0f;
	vec3 lastFoot = vec3(0.0f);
};

// 페이지 조각 그림 (조각 오브젝트에 붙는다)
//  같은 오브젝트의 SpriteRenderer 두 장(조각, 반짝이)을 움직인다. 충돌 상자는 그대로 두고 그림만 살짝 떠서 흔들린다
class FragmentArt : public Component {
public:
	float centerHeight = 0.2f;		// 충돌 상자 바닥에서 그림 가운데까지(상자 높이 0.4의 절반)
	float bobHeight = 0.06f;		// 위아래로 흔들리는 폭(칸)
	float bobPeriod = 1.6f;			// 흔들림 주기(초)
	float sparkleFps = 10.0f;		// manifest animations.fragment_sparkle.fps
	vec3 sparkleOffset = vec3(0.2f, 0.14f, 0.02f);	// 조각 가운데에서 반짝이까지 (z: 같은 깊이에서 겹쳐 지워지지 않게)

	void Start() override;
	void Update(float deltaTime) override;

private:
	SpriteRenderer* page = nullptr;
	SpriteRenderer* sparkle = nullptr;
	Texture* frames[4] = { nullptr, nullptr, nullptr, nullptr };
	float time = 0.0f;
};
