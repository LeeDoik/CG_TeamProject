#include "DimensionSwitch.h"
#include "Audio.h"
#include "Object.h"
#include "BoxCollider.h"
#include "PlayerController.h"
#include "PlayerHealth.h"
#include "StageFlow.h"
#include <algorithm>
#include <cmath>

namespace {
	int Percent(float gauge) {
		return static_cast<int>(std::round(gauge * 100.0f));
	}
}

void DimensionSwitch::Start() {
	player = gameObject->GetComponent<PlayerController>();
	if (!player) cout << "[DimensionSwitch] " << gameObject->name << " 오브젝트에 PlayerController가 없습니다." << endl;

	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!view) view = obj->GetComponent<ViewTransition>();
		if (!stage) stage = obj->GetComponent<StageFlow>();
	}
	if (!view) cout << "[DimensionSwitch] 장면에 ViewTransition이 없습니다." << endl;

	health = gameObject->GetComponent<PlayerHealth>();
	if (!health) cout << "[DimensionSwitch] " << gameObject->name << " 오브젝트에 PlayerHealth가 없어 게이지 0 + 2D 복귀 불가일 때 체크포인트로 보내지 못합니다." << endl;
}

// 게이지가 바닥난 프레임에는 E 입력보다 강제 복귀를 먼저 처리한다.
void DimensionSwitch::Update(float deltaTime) {
	if (!player || !view) return;
	timeSinceBlocked += deltaTime;

	// 카메라 전환 중에는 게이지와 E 입력을 멈춘다.
	if (view->IsTransitioning()) return;

	if (stage && stage->IsStopped()) return;

	bool in3D = view->GetMode() == ViewMode::View3D;

	// 3D에서는 5초에 소진되고 2D에서는 2.5초에 충전된다.
	if (in3D) gauge -= deltaTime / drainTime;
	else gauge += deltaTime / fillTime;
	gauge = std::clamp(gauge, 0.0f, 1.0f);
	const bool warning = IsGaugeWarning();
	if (warning && !warningSoundPlayed) Audio::Play(Audio::Warning);
	warningSoundPlayed = warning;

	if (in3D && gauge <= 0.0f) {
		ForceReturnTo2D();
		return;
	}

	// 넉백 중에는 시점도 바꿀 수 없다.
	if (!player->IsControlLocked() && gameObject->ctx.inputManager.GetKeyDown(GLFW_KEY_E)) {
		if (in3D) TryReturnTo2D();
		else TryEnter3D();
	}
}

// 발판 깊이는 3D 진입 조건을 통과한 뒤에 맞춘다.
void DimensionSwitch::TryEnter3D() {
	if (gauge < enterMin) {
		Block(SwitchBlock::LowGauge);
		return;
	}

	// 펼쳤을 때 발밑이 비면 밟고 있던 발판의 중앙 깊이에 맞춘다.
	// 공중에서는 바로 아래의 발판을 기준으로 삼는다.
	bool standing = player->GetGround() != nullptr;
	BoxCollider* platform = standing ? player->GetGround() : player->FindPlatformBelow();
	if (platform) {
		float z = player->GetFootPosition().z;
		if (z < platform->minPos.z || z > platform->maxPos.z) {
			float center = (platform->minPos.z + platform->maxPos.z) * 0.5f;
			player->SetDepth(center);
			cout << "[전환] " << (standing ? "서 있는" : "아래쪽") << " 발판의 깊이에 맞춤: z " << z << " → " << center << endl;
		}
	}

	view->BeginTransition(ViewMode::View3D);
}

// 접힌 화면에서 플레이어가 고체나 가시 안에 놓이는지 확인한다.
void DimensionSwitch::TryReturnTo2D() {
	if (player->OverlapsAny2D()) {
		Block(SwitchBlock::Overlap);
		return;
	}

	view->BeginTransition(ViewMode::View2D);
}

// 게이지가 비면 현재 위치를 접을 수 있는지 먼저 확인한다.
void DimensionSwitch::ForceReturnTo2D() {
	// 접을 자리가 없으면 체력을 유지한 채 마지막 체크포인트로 돌아간다.
	if (health && player->OverlapsAny2D()) {
		cout << "[게이지] 0%인데 2D로 돌아갈 수 없는 자리라서 마지막 체크포인트로 보냅니다 (HP 그대로)" << endl;
		health->ReturnToCheckpoint();
		return;
	}

	cout << "[게이지] 0% → 2D로 강제 복귀" << endl;
	view->BeginTransition(ViewMode::View2D);
}

// 전환이 막힌 순간을 기록하고 카메라와 책을 흔든다.
void DimensionSwitch::Block(SwitchBlock reason) {
	++blockedCount;
	Audio::Play(Audio::Blocked);
	timeSinceBlocked = 0.0f;
	lastBlock = reason;
	view->Shake(shakeTime);
	view->Bounce();

	if (reason == SwitchBlock::LowGauge) {
		cout << "[전환 막힘] 게이지 " << Percent(gauge) << "% (" << Percent(enterMin) << "% 미만이라 3D로 못 갑니다)" << endl;
	}
	else cout << "[전환 막힘] 2D로 보면 발판·벽·가시와 겹쳐서 2D로 못 돌아갑니다" << endl;
}

// 충전 중인 2D에서는 잔량 경고를 끈다.
bool DimensionSwitch::IsGaugeWarning() const {
	return GetMode() == ViewMode::View3D && gauge <= warningLevel;
}

ViewMode DimensionSwitch::GetMode() const {
	return view ? view->GetMode() : ViewMode::View2D;
}

bool DimensionSwitch::IsTransitioning() const {
	return view && view->IsTransitioning();
}

Component* DimensionSwitch::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	DimensionSwitch* ds = obj->AddComponent<DimensionSwitch>();

	if (props.contains("drainTime")) ds->drainTime = props["drainTime"];
	if (props.contains("fillTime")) ds->fillTime = props["fillTime"];
	if (props.contains("enterMin")) ds->enterMin = props["enterMin"];
	if (props.contains("warningLevel")) ds->warningLevel = props["warningLevel"];
	if (props.contains("shakeTime")) ds->shakeTime = props["shakeTime"];

	return ds;
}

REGISTER_COMPONENT(DimensionSwitch)
