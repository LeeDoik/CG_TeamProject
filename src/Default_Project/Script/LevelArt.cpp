#include "LevelArt.h"
#include "ArtAssets.h"
#include "Object.h"
#include "Transform.h"
#include "Camera.h"
#include "Texture.h"
#include "BookWorm.h"
#include "ViewTransition.h"
#include "TitleBook.h"
#include <gl/glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <algorithm>
#include <string>


void BackdropLayer::Render(Camera* activeCamera) {
	if (!activeCamera || !texture) return;
	Transform* camTr = activeCamera->gameObject->GetComponent<Transform>();
	if (!camTr) return;

	// 카메라 각도에 맞춰 배경판 위치와 크기를 보간한다.
	float s = 0.0f;
	ViewTransition* view = activeCamera->gameObject->GetComponent<ViewTransition>();
	if (view) s = view->GetCameraBlend();
	else if (!activeCamera->isOrthographic) s = 1.0f;

	float camX = camTr->worldPosition.x;
	float follow = followY * (camTr->worldPosition.y - mix(cameraRefY, cameraRefY3D, s));	// 카메라가 바닥 높이보다 올라간 만큼
	vec2 size = imageSize * mix(1.0f, imageScale3D, s);
	float imgBottom = mix(imageBottom, imageBottom3D, s) + follow;
	float bottom = mix(clipBottom, clipBottom3D, s);
	float top = mix(clipTop, clipTop3D, s) + follow;
	float x0 = camX - 0.5f * coverWidth;

	// 피벗은 왼쪽 아래이고 판의 중심은 카메라 x를 따른다.
	pivot = vec2(0.0f, 0.0f);
	worldSize = vec2(coverWidth, top - bottom);
	offset = vec3(x0, bottom, depth) - GetAnchor();

	// 화면 가운데를 기준으로 UV를 잡아 전환 중 그림이 옆으로 밀리지 않게 한다.
	float uCenter = camX * scroll / imageSize.x;
	uvScale = vec2(coverWidth / size.x, (top - bottom) / size.y);
	uvOffset = vec2(uCenter - 0.5f * coverWidth / size.x, (bottom - imgBottom) / size.y);

	const float miniature = view ? view->TitleTableau() : 0.0f;
	if (miniature > 0.0f) {
		// 타이틀 연출의 세 종이는 다 펴지면 원래 배경판과 이어진다.
		const int index = layer == "sky" ? 0 : (layer == "far" ? 1 : 2);
		const float order = index*0.38f;
		const float rise = view->TitleRise(order);
		const mat4 normal = GetModelMatrix(activeCamera);
		const vec3 printedCenter(0.0f,TitleBook::pageY+0.05f,-4.8f+1.65f*index);
		vec3 foot = mix(vec3(normal*vec4(0.5f,0,0,1)), printedCenter, miniature);
		const float w = mix(coverWidth,17.5f-0.7f*index,miniature);
		const float h = mix(top-bottom,6.8f-1.15f*index,miniature);
		uvScale = vec2(w/mix(size.x,18.5f,miniature), h/mix(size.y,8.0f,miniature));
		uvOffset = vec2(mix(uCenter,0.50f,miniature)-0.5f*uvScale.x,
			mix((bottom-imgBottom)/size.y,0.03f,miniature));
		mat4 panel = translate(mat4(1),foot);
		panel = rotate(panel,radians(88.0f)*(1.0f-rise)*miniature,vec3(1,0,0));
		panel = translate(panel,vec3(-w*0.5f,0,0));
		DrawSprite(activeCamera,scale(panel,vec3(w,h,1)));
		return;
	}
	SpriteRenderer::Render(activeCamera);
}


void BookWormArt::Start() {
	worm = gameObject->GetComponent<BookWorm>();
	sprite = gameObject->GetComponent<SpriteRenderer>();
	for (int i = 0; i < 4; ++i) frames[i] = ArtAssets::Sprite("bookworm_walk_0" + to_string(i + 1) + ".png");
	if (sprite && frames[0]) sprite->texture = frames[0];
}

void BookWormArt::Update(float deltaTime) {
	if (!worm || !sprite) return;
	Transform* tr = gameObject->GetComponent<Transform>();
	if (!tr) return;

	// BookWorm이 움직인 프레임에만 걷기 그림을 넘긴다.
	float x = tr->worldPosition.x;
	bool moved = hasLastX && std::abs(x - lastX) > 1e-5f;
	lastX = x;
	hasLastX = true;

	if (moved) timer += deltaTime;
	int frame = static_cast<int>(timer * fps) % 4;
	if (frames[frame]) sprite->texture = frames[frame];
	sprite->TurnPaper(worm->GetDirection() < 0.0f, deltaTime);
}

void WormSquashFx::Update(float deltaTime) {
	if (!worm || !wormSprite) return;

	bool alive = worm->IsAlive();
	if (alive) {
		// 밟힌 그림에 쓸 마지막 위치와 방향을 기억한다.
		lastFoot = wormSprite->GetAnchor() + wormSprite->offset;
		flipX = wormSprite->flipX;
		worldSize = wormSprite->worldSize;
		pivot = wormSprite->pivot;
		timer = 0.0f;
		tint.a = 1.0f;
		texture = nullptr;	// 텍스처가 없으면 그리지 않는다.
	}
	else if (wasAlive) {
		timer = showTime;	// 방금 밟혔다
		texture = ArtAssets::Sprite("bookworm_squashed.png");
	}
	wasAlive = alive;

	if (!alive && timer > 0.0f) {
		timer -= deltaTime;
		tint.a = std::clamp(timer / fadeTime, 0.0f, 1.0f);
		if (timer <= 0.0f) texture = nullptr;
	}
	offset = lastFoot - GetAnchor();
}


void FragmentArt::Start() {
	// 조각 그림 다음에 반짝이 스프라이트가 붙는다.
	for (auto& comp : gameObject->components) {
		SpriteRenderer* sr = dynamic_cast<SpriteRenderer*>(comp.get());
		if (!sr) continue;
		if (!page) page = sr;
		else if (!sparkle) sparkle = sr;
	}
	for (int i = 0; i < 4; ++i) frames[i] = ArtAssets::Sprite("fragment_sparkle_0" + to_string(i + 1) + ".png");
	Update(0.0f);
}

void FragmentArt::Update(float deltaTime) {
	time += deltaTime;
	float bob = bobHeight * std::sin(6.2831853f * time / bobPeriod);
	if (page) page->offset = vec3(0.0f, centerHeight + bob, 0.0f);
	if (sparkle) {
		sparkle->offset = vec3(0.0f, centerHeight + bob, 0.0f) + sparkleOffset;
		int frame = static_cast<int>(time * sparkleFps) % 4;
		if (frames[frame]) sparkle->texture = frames[frame];
	}
}
