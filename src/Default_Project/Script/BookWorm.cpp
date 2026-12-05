#include "BookWorm.h"
#include "Object.h"
#include "Transform.h"
#include "ViewTransition.h"
#include "StageFlow.h"

void BookWorm::Start() {
	tr = gameObject->GetComponent<Transform>();
	if (tr) startPos = tr->position;	// 순찰의 중심은 레벨에 지정한 시작 위치다.

	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!view) view = obj->GetComponent<ViewTransition>();
		if (!stage) stage = obj->GetComponent<StageFlow>();
	}
}

// 책벌레는 순찰 끝에서도 감속하지 않고 방향을 바꾼다.
void BookWorm::Update(float deltaTime) {
	if (!tr || speed <= 0.0f || range <= 0.0f) return;

	// 전환이나 클리어 연출 중에는 순찰을 멈춘다.
	if (view && view->IsTransitioning()) return;
	if (stage && stage->IsStopped()) return;

	vec3 pos = tr->position;
	pos.x += dir * speed * deltaTime;

	float left = startPos.x - range;
	float right = startPos.x + range;
	if (pos.x >= right) {
		pos.x = right;
		dir = -1.0f;
	}
	else if (pos.x <= left) {
		pos.x = left;
		dir = 1.0f;
	}

	// 위치를 옮기면 충돌 상자도 갱신된다.
	tr->SetLocalPosition(pos);
}

// 재시작할 때 되살릴 수 있도록 처치한 책벌레는 비활성 상태로 남겨 둔다.
bool BookWorm::IsAlive() const {
	return gameObject->isValid;
}

void BookWorm::Kill() {
	gameObject->isValid = false;
}

void BookWorm::Revive() {
	gameObject->isValid = true;
	dir = 1.0f;
	if (tr) tr->SetLocalPosition(startPos);
}
