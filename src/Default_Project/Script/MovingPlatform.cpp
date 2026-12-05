#include "MovingPlatform.h"
#include "Object.h"
#include "Transform.h"
#include "BoxCollider.h"
#include "ViewTransition.h"
#include "PlayerController.h"
#include "StageFlow.h"
#include <cmath>
#include <numbers>

MovingPlatform::MovingPlatform(vec3 center, vec3 amplitude, float period)
	: center(center), amplitude(amplitude), period(period) {}

void MovingPlatform::Start() {
	tr = gameObject->GetComponent<Transform>();
	box = gameObject->GetComponent<BoxCollider>();

	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!view) view = obj->GetComponent<ViewTransition>();
		if (!player) player = obj->GetComponent<PlayerController>();
		if (!stage) stage = obj->GetComponent<StageFlow>();
	}
}

void MovingPlatform::Update(float deltaTime) {
	if (!tr || period <= 0.0f) return;

	// 시점 전환 중에는 발판의 왕복 시간도 멈춘다.
	if (view && view->IsTransitioning()) return;
	if (stage && stage->IsStopped()) return;

	elapsed += deltaTime;
	float wave = std::sin(2.0f * std::numbers::pi_v<float> * elapsed / period);

	// 위치를 갱신하면 충돌 상자도 따라간다.
	vec3 before = tr->position;
	tr->SetLocalPosition(center + amplitude * wave);

	// 발판 위에 선 플레이어에게 같은 변위를 더한다.
	if (player && box && player->GetGround() == box) player->RideAlong(tr->position - before, box);
}
