#pragma once
#include "SpriteRenderer.h"
#include <string>
using namespace std;

class BookWorm;
class Texture;

// 소품 그림은 각 소품에, 배경판과 밟힌 책벌레 그림은 Level에 붙인다.

// 배경판은 하늘부터 앞쪽 순서로 그린다. UV를 밀어 층마다 스크롤 속도를 달리한다.
class BackdropLayer : public SpriteRenderer {
public:
	string layer;						// "sky", "far", "near"
	float depth = -20.0f;				// 배경판의 월드 z
	float scroll = 0.3f;				// 가로 패럴럭스: 0 = 카메라에 붙음, 1 = 월드에 고정
	float followY = 0.0f;				// 카메라 높이를 따라가는 비율
										// 아랫변은 책장 높이에 고정한다.
	float cameraRefY = 1.0f;			// 플레이어가 바닥에 섰을 때 2D 카메라 높이
	float cameraRefY3D = 9.1f;			// 3D 기준 높이. 목표점 높이 + 12.6 × sin 40°
	float coverWidth = 200.0f;			// 원근 투영에서 양옆을 덮을 판의 폭(칸)

	// 2D 배치 (직교, 정면)
	vec2 imageSize = vec2(16.0f, 8.0f);	// 그림 한 장의 월드 크기(칸)
	float imageBottom = 0.0f;			// 그림 아랫변의 월드 y
	float clipBottom = -1.6f;			// 클리핑할 아랫변의 월드 y
	float clipTop = 20.0f;				// 윗변 밖으로는 텍스처 가장자리 색이 이어진다.

	// 3D 배치 (viewT = 1)
	float imageScale3D = 1.0f;			// 그림 크기 배율
	float imageBottom3D = 0.0f;
	float clipBottom3D = -1.6f;
	float clipTop3D = 20.0f;

	void Render(Camera* activeCamera) override;
};

// 책벌레가 움직인 프레임에만 걷기 동작의 시간을 더한다.
class BookWormArt : public Component {
public:
	float fps = 8.0f;	// 걷기 프레임 수(장/초)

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

// 밟히면 책벌레 오브젝트가 꺼지므로 Level에서 마지막 위치에 납작한 그림을 그린다.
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

// 고정된 충돌 상자 위에서 조각과 반짝이 그림만 흔들린다.
class FragmentArt : public Component {
public:
	float centerHeight = 0.2f;		// 충돌 상자 바닥에서 그림 가운데까지의 거리
	float bobHeight = 0.06f;		// 위아래로 흔들리는 폭(칸)
	float bobPeriod = 1.6f;			// 흔들림 주기(초)
	float sparkleFps = 10.0f;		// 반짝이 프레임 수(장/초)
	vec3 sparkleOffset = vec3(0.2f, 0.14f, 0.02f);	// 조각 앞에 반짝이를 겹칠 때 쓸 위치 차이

	void Start() override;
	void Update(float deltaTime) override;

private:
	SpriteRenderer* page = nullptr;
	SpriteRenderer* sparkle = nullptr;
	Texture* frames[4] = { nullptr, nullptr, nullptr, nullptr };
	float time = 0.0f;
};
