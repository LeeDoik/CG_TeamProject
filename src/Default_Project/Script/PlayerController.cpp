#include "PlayerController.h"
#include "Audio.h"
#include "Object.h"
#include "Transform.h"
#include "BoxCollider.h"
#include "RigidBody.h"
#include "ColliderManager.h"
#include "ViewTransition.h"
#include "Spike.h"
#include "StageFlow.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {
	vec3 Center(BoxCollider* b) {
		return (b->minPos + b->maxPos) * 0.5f;
	}

	// 2D에서 발판이 겹치면 현재 z를 포함한 발판을 우선하고, 나머지는 중심 깊이까지의 거리로 고른다.
	float DepthDistance(BoxCollider* b, float z) {
		if (z >= b->minPos.z && z <= b->maxPos.z) return 0.0f;
		return std::abs(Center(b).z - z);
	}
}

void PlayerController::Start() {
	tr = gameObject->GetComponent<Transform>();
	box = gameObject->GetComponent<BoxCollider>();

	if (!box) cout << "[PlayerController] " << gameObject->name << " 오브젝트에 BoxCollider가 없습니다." << endl;
	if (gameObject->GetComponent<RigidBody>()) {
		cout << "[PlayerController] RigidBody가 있으면 엔진이 플레이어를 밀어내서 축별 이동과 부딪힙니다. Game_Scene.json에서 빼 주세요." << endl;
	}

	// 시점 전환 컴포넌트: JSON의 "view" 오브젝트, 없으면 씬에서 찾는다
	if (viewObj) view = viewObj->GetComponent<ViewTransition>();
	if (!view) {
		for (auto& obj : gameObject->ctx.Hierarchy) {
			view = obj->GetComponent<ViewTransition>();
			if (view) break;
		}
	}

	// 클리어와 엔딩 중에는 이동을 멈춘다.
	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!stage) stage = obj->GetComponent<StageFlow>();
	}

	// 2D에서 z로 늘렸다가 3D에서 되돌릴 원래 크기
	if (box) {
		box->RecalculateCollision();
		baseSizeZ = box->size.z;
		baseDepth = box->maxPos.z - box->minPos.z;
	}
}

// 좌우와 깊이 이동을 먼저 풀고 마지막에 바닥을 판정한다.
void PlayerController::Update(float deltaTime) {
	if (!tr || !box) return;

	// 시점 전환 동안에는 속도를 보존한다.
	if (view && view->IsTransitioning()) return;

	if (stage && stage->IsStopped()) return;

	// 책벌레를 밟았는지 비교할 이동 전 발 높이
	footYBeforeMove = GetFootPosition().y;

	// 2D에서는 플레이어 상자의 z만 늘린다.
	bool is3D = view && view->GetMode() == ViewMode::View3D;
	SetDepthIgnored(!is3D);

	// 상승 발판에 발이 묻힌 경우 축별 이동 전에 바로잡는다.
	HandleStartOverlaps();

	UpdateVelocity(deltaTime, is3D);

	// y를 마지막에 처리해야 옆으로 걷다가 바닥 모서리에 걸리지 않는다.
	if (MoveAxis(0, velocity.x * deltaTime)) velocity.x = 0.0f;
	if (is3D && MoveAxis(2, velocity.z * deltaTime)) velocity.z = 0.0f;
	const bool fallingFast = !ground && velocity.y < -4.0f;
	if (MoveAxis(1, velocity.y * deltaTime)) velocity.y = 0.0f;

	// 다음 점프와 발판 이동에 쓸 지지면을 기억한다.
	ground = FindGround();
	if (fallingFast && ground) Audio::Play(Audio::Land);
}

// BoxCollider의 크기는 메시 크기에 대한 배수다. 2D에서는 z 배수만 늘려 깊이를 무시한다.
void PlayerController::SetDepthIgnored(bool ignore) {
	if (ignore == depthIgnored) return;
	depthIgnored = ignore;
	box->size.z = ignore ? baseSizeZ * (depth2D / baseDepth) : baseSizeZ;
	box->RecalculateCollision();
}

// 자신과 트리거를 제외한 상자만 이동을 막는다.
vector<BoxCollider*> PlayerController::GetSolids() {
	vector<BoxCollider*> solids;
	for (Collider* col : gameObject->ctx.CollisionObjects) {
		if (col == box || col->isTrigger || col->type != ColliderType::Box) continue;
		if (!col->gameObject->isValid) continue;
		solids.push_back(static_cast<BoxCollider*>(col));
	}
	return solids;
}

// 엔진의 OBB 분리축 검사로 겹침을 판정한다.
bool PlayerController::Overlaps(BoxCollider* other) {
	ColliderManager checker{ gameObject->ctx };
	return checker.CheckBoxBox(box, other);
}

bool PlayerController::IsIgnored(BoxCollider* other) const {
	return std::find(ignored.begin(), ignored.end(), other) != ignored.end();
}

// 이미 겹친 상자는 진입 면을 알 수 없다. 상승 발판만 밟고 나머지는 빠져나올 때까지 무시한다.
void PlayerController::HandleStartOverlaps() {
	vector<BoxCollider*> stillIgnored;
	for (BoxCollider* other : GetSolids()) {
		if (!Overlaps(other)) continue;
		if (IsIgnored(other) || !StepUpOnto(other)) stillIgnored.push_back(other);
	}
	ignored = stillIgnored;
}

// 윗면으로 올린 위치가 다른 상자에 걸리면 밀어 올리지 않는다.
bool PlayerController::StepUpOnto(BoxCollider* other) {
	float sink = other->maxPos.y - box->minPos.y;	// 발이 윗면보다 얼마나 아래에 있나
	if (sink > stepUpLimit) return false;			// 머리 위나 옆에서 들어온 상자는 밟지 않는다.

	vec3 before = tr->position;
	tr->SetLocalPosition(before + vec3(0.0f, sink + skin, 0.0f));
	for (BoxCollider* o : GetSolids()) {
		if (!IsIgnored(o) && Overlaps(o)) {
			tr->SetLocalPosition(before);
			return false;
		}
	}
	if (velocity.y < 0.0f) velocity.y = 0.0f;
	return true;
}

// 이동 입력과 중력을 속도에 반영한다.
void PlayerController::UpdateVelocity(float deltaTime, bool is3D) {
	InputManager& input = gameObject->ctx.inputManager;
	bool grounded = (ground != nullptr);

	// 넉백 중에는 수평 속도를 유지하고 기본 중력만 적용한다.
	if (controlLockTimer > 0.0f) {
		controlLockTimer = std::max(0.0f, controlLockTimer - deltaTime);
		velocity.y = std::max(velocity.y - gravity * deltaTime, -maxFallSpeed);
		return;
	}

	// 화면 오른쪽은 +x
	float dx = 0.0f;
	if (input.GetKeyPressed(GLFW_KEY_A)) dx -= 1.0f;
	if (input.GetKeyPressed(GLFW_KEY_D)) dx += 1.0f;
	velocity.x = dx * moveSpeed;

	// 3D에서 W는 안쪽(-z), S는 앞쪽(+z)이다.
	float dz = 0.0f;
	if (is3D) {
		if (input.GetKeyPressed(GLFW_KEY_W)) dz -= 1.0f;
		if (input.GetKeyPressed(GLFW_KEY_S)) dz += 1.0f;
	}
	velocity.z = dz * depthSpeed;

	// 착지 직전과 발판을 막 벗어난 순간의 점프 입력도 받는다.
	if (grounded) {
		coyoteTimer = coyoteTime;
		if (velocity.y < 0.0f) velocity.y = 0.0f;
	}
	else coyoteTimer = std::max(0.0f, coyoteTimer - deltaTime);

	if (input.GetKeyDown(GLFW_KEY_SPACE)) jumpBufferTimer = jumpBufferTime;
	else jumpBufferTimer = std::max(0.0f, jumpBufferTimer - deltaTime);

	if (jumpBufferTimer > 0.0f && coyoteTimer > 0.0f) {
		velocity.y = jumpSpeed;
		Audio::Play(Audio::Jump);
		jumpBufferTimer = 0.0f;
		coyoteTimer = 0.0f;
	}

	// 상승 중 Space를 떼면 중력이 커져 낮게 뛴다.
	float g = gravity;
	if (velocity.y > 0.0f && !input.GetKeyPressed(GLFW_KEY_SPACE)) g *= lowJumpGravityScale;
	velocity.y -= g * deltaTime;
	velocity.y = std::max(velocity.y, -maxFallSpeed);
}

// 얇은 발판을 관통하지 않도록 한 축씩 maxStep 단위로 이동한다.
// 맞닿은 상자도 OBB 검사에서 겹치므로 충돌 면과 skin만큼 간격을 둔다.
bool PlayerController::MoveAxis(int axis, float amount, BoxCollider* skip) {
	if (amount == 0.0f) return false;

	int steps = static_cast<int>(std::ceil(std::abs(amount) / maxStep));
	float step = amount / static_cast<float>(steps);
	vector<BoxCollider*> solids = GetSolids();

	for (int i = 0; i < steps; ++i) {
		vec3 pos = tr->position;
		pos[axis] += step;
		tr->SetLocalPosition(pos);	// 위치 변경 시 충돌 상자도 갱신된다.

		bool hit = false;
		for (BoxCollider* other : solids) {
			if (other == skip || IsIgnored(other) || !Overlaps(other)) continue;

			// 레벨 블록은 회전하지 않으므로 월드 AABB에서 진입 면을 바로 구할 수 있다.
			if (step > 0.0f) pos[axis] += (other->minPos[axis] - skin) - box->maxPos[axis];
			else pos[axis] += (other->maxPos[axis] + skin) - box->minPos[axis];
			tr->SetLocalPosition(pos);
			hit = true;
		}
		if (hit) return true;	// 남은 걸음은 버린다
	}
	return false;
}

// 발밑을 짧게 검사한 뒤 원래 위치로 돌아온다. 발판이 여럿이면 현재 깊이와 가까운 쪽을 택한다.
BoxCollider* PlayerController::FindGround() {
	if (velocity.y > 0.0f) return nullptr;	// 올라가는 중(점프 직후)에는 서 있지 않다

	vec3 start = tr->position;
	tr->SetLocalPosition(start - vec3(0.0f, groundProbe, 0.0f));

	BoxCollider* best = nullptr;
	float bestDistance = FLT_MAX;
	for (BoxCollider* other : GetSolids()) {
		if (IsIgnored(other) || !Overlaps(other)) continue;
		float d = DepthDistance(other, start.z);
		if (d < bestDistance) {
			best = other;
			bestDistance = d;
		}
	}

	tr->SetLocalPosition(start);
	return best;
}

// 공중에서 3D로 펼칠 때는 발 아래 가장 높은 발판을 기준으로 삼는다.
// 윗면 높이가 같으면 현재 깊이에 가까운 발판을 택한다.
BoxCollider* PlayerController::FindPlatformBelow() {
	if (!box) return nullptr;
	float feet = box->minPos.y;
	float z = Center(box).z;

	BoxCollider* best = nullptr;
	for (BoxCollider* other : GetSolids()) {
		if (IsIgnored(other)) continue;
		bool overlapX = box->maxPos.x > other->minPos.x && box->minPos.x < other->maxPos.x;
		bool overlapZ = box->maxPos.z > other->minPos.z && box->minPos.z < other->maxPos.z;
		bool below = other->maxPos.y <= feet + skin;	// 착지 간격 skin까지 허용한다.
		if (!overlapX || !overlapZ || !below) continue;

		if (!best || other->maxPos.y > best->maxPos.y
			|| (other->maxPos.y == best->maxPos.y && DepthDistance(other, z) < DepthDistance(best, z))) {
			best = other;
		}
	}
	return best;
}

vec3 PlayerController::GetFootPosition() const {
	if (!box) return tr ? tr->worldPosition : vec3(0.0f);
	vec3 c = Center(box);
	return vec3(c.x, box->minPos.y, c.z);
}

// 상자를 잠시 2D 깊이로 늘려 겹침을 검사한 뒤 원래 크기로 돌린다.
// 움직임을 막지 않는 가시도 접힌 뒤 플레이어와 겹치면 전환을 막는다.
bool PlayerController::OverlapsAny2D() {
	if (!box) return false;

	bool wasIgnoringDepth = depthIgnored;
	SetDepthIgnored(true);

	vector<BoxCollider*> blockers = GetSolids();
	for (Collider* col : gameObject->ctx.CollisionObjects) {
		if (col->type != ColliderType::Box || !col->gameObject->isValid) continue;
		if (col->gameObject->GetComponent<Spike>()) blockers.push_back(static_cast<BoxCollider*>(col));
	}

	bool hit = false;
	for (BoxCollider* other : blockers) {
		if (Overlaps(other)) {
			hit = true;
			break;
		}
	}

	SetDepthIgnored(wasIgnoringDepth);
	return hit;
}

// 한 프레임 늦게 따라가지 않도록 발판이 움직인 즉시 플레이어도 옮긴다.
// 타고 있는 발판만 충돌에서 제외한다.
void PlayerController::RideAlong(vec3 delta, BoxCollider* platform) {
	if (!tr || !box || platform != ground) return;
	MoveAxis(0, delta.x, platform);
	MoveAxis(2, delta.z, platform);
	MoveAxis(1, delta.y, platform);
}

// 플레이어 상자의 로컬 중심은 0이므로 z를 그대로 옮긴다.
void PlayerController::SetDepth(float z) {
	vec3 pos = tr->position;
	pos.z = z;
	tr->SetLocalPosition(pos);
}

// 발을 부활 위치에 맞추고 이전 속도와 접촉 상태를 지운다.
void PlayerController::Respawn(vec3 footPosition) {
	if (!box) return;
	vec3 move = footPosition - GetFootPosition();
	tr->SetLocalPosition(tr->position + move + vec3(0.0f, skin, 0.0f));

	velocity = vec3(0.0f);
	ground = nullptr;
	ignored.clear();
	jumpBufferTimer = 0.0f;
	coyoteTimer = 0.0f;
	controlLockTimer = 0.0f;		// 넉백 중에 체크포인트로 가도 바로 움직일 수 있게
	footYBeforeMove = GetFootPosition().y;	// 부활 전 높이가 밟기 판정에 섞이지 않게 한다.
}

// 책벌레를 밟으면 지지면을 놓고 위로 튀어 오른다.
void PlayerController::StompBounce() {
	velocity.y = stompBounceSpeed;
	ground = nullptr;
}

// 책벌레 반대쪽으로 튕긴 뒤 잠시 입력을 막는다.
void PlayerController::Knockback(float dirX) {
	velocity = vec3(dirX * knockbackSpeedX, knockbackSpeedY, 0.0f);
	controlLockTimer = knockbackLockTime;
	ground = nullptr;
	jumpBufferTimer = 0.0f;
}

Component* PlayerController::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	PlayerController* pc = obj->AddComponent<PlayerController>();

	if (props.contains("view")) {
		string viewName = props["view"];
		auto it = spawnedObjects.find(viewName);
		if (it != spawnedObjects.end()) pc->viewObj = it->second;
		else cout << "[PlayerController] view 오브젝트를 찾지 못했습니다: " << viewName << endl;
	}
	if (props.contains("moveSpeed")) pc->moveSpeed = props["moveSpeed"];
	if (props.contains("depthSpeed")) pc->depthSpeed = props["depthSpeed"];
	if (props.contains("jumpSpeed")) pc->jumpSpeed = props["jumpSpeed"];
	if (props.contains("gravity")) pc->gravity = props["gravity"];
	if (props.contains("maxFallSpeed")) pc->maxFallSpeed = props["maxFallSpeed"];

	return pc;
}

REGISTER_COMPONENT(PlayerController)
