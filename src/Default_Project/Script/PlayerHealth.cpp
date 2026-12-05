#include "PlayerHealth.h"
#include "Object.h"
#include "BoxCollider.h"
#include "PlayerController.h"
#include "DimensionSwitch.h"
#include "ViewTransition.h"
#include "Checkpoint.h"
#include "Spike.h"
#include "BookWorm.h"
#include "LevelLoader.h"
#include "StageFlow.h"
#include <algorithm>

void PlayerHealth::Start() {
	player = gameObject->GetComponent<PlayerController>();
	dimension = gameObject->GetComponent<DimensionSwitch>();
	box = gameObject->GetComponent<BoxCollider>();
	if (!player || !box) cout << "[PlayerHealth] " << gameObject->name << " 오브젝트에 PlayerController나 BoxCollider가 없습니다." << endl;

	// 이 장에서 피해와 부활 판정에 쓸 오브젝트를 찾는다.
	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!view) view = obj->GetComponent<ViewTransition>();
		if (!stage) stage = obj->GetComponent<StageFlow>();
		if (Checkpoint* flag = obj->GetComponent<Checkpoint>()) flags.push_back(flag);
		if (obj->GetComponent<Spike>()) {
			if (BoxCollider* spikeBox = obj->GetComponent<BoxCollider>()) spikes.push_back(spikeBox);
		}
		if (BookWorm* worm = obj->GetComponent<BookWorm>()) worms.push_back(worm);
		if (LevelInfo* info = obj->GetComponent<LevelInfo>()) {
			hasKillY = info->data.hasKillY;
			killY = info->data.killY;
		}
	}
	if (!hasKillY) cout << "[PlayerHealth] 레벨에 killY가 없어 낙사를 검사하지 않습니다." << endl;

	// 첫 깃발까지는 시작 위치가 부활 지점이다.
	hp = maxHP;
	if (player) startFoot = player->GetFootPosition();
	checkpoint = startFoot;

	// 부활하자마자 다시 떨어질 깃발 위치를 경고한다.
	for (Checkpoint* flag : flags) {
		if (hasKillY && flag->foot.y < killY) cout << "[PlayerHealth] 경고: x " << flag->foot.x << " 체크포인트가 killY보다 아래에 있습니다." << endl;
	}
}

// 플레이어 이동과 차원 전환 처리가 끝난 위치에서 피해를 판정한다.
void PlayerHealth::Update(float deltaTime) {
	if (!player || !box) return;

	// 카메라가 전환 중이면 피해 판정과 무적 시간을 모두 멈춘다.
	if (view && view->IsTransitioning()) return;

	if (stage && stage->IsStopped()) return;

	invincibleTimer = std::max(0.0f, invincibleTimer - deltaTime);

	TouchCheckpoints();

	TouchSpikes();

	TouchWorms();

	// 낙사는 발 위치를 기준으로 한다.
	if (hasKillY && player->GetFootPosition().y < killY) FallIntoPit();
}

// 2D에서는 플레이어 상자가 레벨 깊이를 덮고, 3D에서는 원래 깊이를 쓴다. 같은 AABB 검사로 두 경우를 판정한다.
bool PlayerHealth::Touches(BoxCollider* other) const {
	bool overlapX = box->maxPos.x > other->minPos.x && box->minPos.x < other->maxPos.x;
	bool overlapY = box->maxPos.y > other->minPos.y && box->minPos.y < other->maxPos.y;
	bool overlapZ = box->maxPos.z > other->minPos.z && box->minPos.z < other->maxPos.z;
	return overlapX && overlapY && overlapZ;
}

// 가시는 어느 면에 닿아도 피해를 준다. 여러 가시와 겹쳐도 한 번만 처리한다.
void PlayerHealth::TouchSpikes() {
	for (BoxCollider* spike : spikes) {
		if (!Touches(spike)) continue;
		cout << "[가시] " << spike->gameObject->name << "에 닿았습니다" << endl;
		TakeDamage(true);
		return;
	}
}

// 밟기는 속도 대신 이동 전후 발 높이로 판정한다.
// 같은 프레임에 바닥까지 닿으면 수직 속도가 이미 0일 수 있다.
void PlayerHealth::TouchWorms() {
	float footBefore = player->GetFootYBeforeMove();
	float footNow = player->GetFootPosition().y;

	for (BookWorm* worm : worms) {
		if (!worm->IsAlive()) continue;
		BoxCollider* wormBox = worm->gameObject->GetComponent<BoxCollider>();
		if (!wormBox || !Touches(wormBox)) continue;

		bool movedDown = footNow < footBefore;
		bool wasAbove = footBefore >= wormBox->maxPos.y;
		if (movedDown && wasAbove) {
			worm->Kill();
			player->StompBounce();
			++stompCount;
			Audio::Play(Audio::Stomp);
			cout << "[책벌레] " << worm->gameObject->name << " 밟아서 처치" << endl;
			continue;
		}

		float playerX = (box->minPos.x + box->maxPos.x) * 0.5f;
		float wormX = (wormBox->minPos.x + wormBox->maxPos.x) * 0.5f;
		float away = (playerX >= wormX) ? 1.0f : -1.0f;
		if (!IsInvincible()) cout << "[책벌레] " << worm->gameObject->name << "에 옆·아래에서 닿았습니다" << endl;
		TakeDamage(false, away);
	}
}

// 깃발은 3D에서도 x와 y만 비교한다. 되돌아가도 저장 지점이 뒤로 밀리지 않게 한다.
void PlayerHealth::TouchCheckpoints() {
	for (Checkpoint* flag : flags) {
		if (flag->foot.x <= checkpoint.x) continue;

		BoxCollider* f = flag->gameObject->GetComponent<BoxCollider>();
		if (!f) continue;
		bool overlapX = box->maxPos.x > f->minPos.x && box->minPos.x < f->maxPos.x;
		bool overlapY = box->maxPos.y > f->minPos.y && box->minPos.y < f->maxPos.y;
		if (!overlapX || !overlapY) continue;

		checkpoint = flag->foot;
		flag->SetActive(true);
		++saveCount;
		Audio::Play(Audio::Checkpoint);
		cout << "[체크포인트] x " << checkpoint.x << " 저장 (HP " << hp << ")" << endl;
	}
}

// 낙사는 무적 시간에도 체력을 깎는다.
void PlayerHealth::FallIntoPit() {
	cout << "[낙사] 발이 killY " << killY << " 아래로 떨어졌습니다" << endl;
	if (LoseHP(Audio::Fall)) ReturnToCheckpoint();
}

// 가시 피해는 체크포인트로 보내고 책벌레 피해는 반대쪽으로 튕긴다.
void PlayerHealth::TakeDamage(bool toCheckpoint, float knockbackDir) {
	if (IsInvincible()) return;
	invincibleTimer = invincibleTime;

	if (!LoseHP(Audio::Hurt)) return;
	if (toCheckpoint) ReturnToCheckpoint();
	else if (knockbackDir != 0.0f) player->Knockback(knockbackDir);
}

// 한 프레임에 피해 원인이 겹쳐도 ctx.time이 같으면 체력을 한 번만 깎는다.
bool PlayerHealth::LoseHP(Audio::Effect cue) {
	double now = gameObject->ctx.time;
	if (now == lastHurtTime) return true;

	lastHurtTime = now;
	hp = std::max(0, hp - 1);
	++hurtCount;
	Audio::Play(cue);
	cout << "[HP] -1 → " << hp << endl;

	if (hp > 0) return true;
	GameOver();		// 게임 오버 처리에서 시작 위치로 옮긴다.
	return false;
}

// 복귀하면 게이지를 채우고 2D로 돌아가 깊이가 다른 발판에도 설 수 있게 한다.
void PlayerHealth::ReturnToCheckpoint() {
	player->Respawn(checkpoint);
	if (dimension) dimension->RefillGauge();
	if (view && view->GetMode() == ViewMode::View3D) view->BeginTransition(ViewMode::View2D);
	cout << "[체크포인트] (" << checkpoint.x << ", " << checkpoint.y << ", " << checkpoint.z << ")로 돌아감 (HP " << hp << ")" << endl;
}

// 체력이 바닥난 순간을 UI에 알린다.
void PlayerHealth::GameOver() {
	++gameOverCount;
	cout << "[HP] 0 → 게임 오버" << endl;

	// 시작 위치 복구는 게임 오버 시 한 번만 한다.
	RestartStage();
	// 게임 오버 화면을 띄우기 전에 카메라도 시작 위치로 옮긴다.
	if (view) view->SnapFocusToTarget();
}

// 체크포인트 복귀와 달리 장을 다시 시작할 때는 깃발과 책벌레도 초기화한다.
void PlayerHealth::RestartStage() {
	hp = maxHP;
	invincibleTimer = 0.0f;
	checkpoint = startFoot;
	for (Checkpoint* flag : flags) flag->SetActive(false);
	for (BookWorm* worm : worms) worm->Revive();
	cout << "[HP] 스테이지를 처음부터 다시 합니다 (HP " << hp << ")" << endl;
	ReturnToCheckpoint();
}

// 새 장이 등록된 뒤 이전 장의 참조를 비우고 현재 시작점과 장애물을 다시 찾는다.
void PlayerHealth::ResetForNewLevel() {
	flags.clear();
	spikes.clear();
	worms.clear();
	invincibleTimer = 0.0f;
	Start();
	cout << "[HP] 다음 스테이지: HP " << hp << ", 체크포인트 = start (" << checkpoint.x << ", " << checkpoint.y << ", " << checkpoint.z << ")" << endl;
}

Component* PlayerHealth::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	PlayerHealth* ph = obj->AddComponent<PlayerHealth>();
	if (props.contains("maxHP")) ph->maxHP = props["maxHP"];
	if (props.contains("invincibleTime")) ph->invincibleTime = props["invincibleTime"];
	return ph;
}

REGISTER_COMPONENT(PlayerHealth)
