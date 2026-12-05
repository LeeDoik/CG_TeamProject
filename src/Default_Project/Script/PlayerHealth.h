#pragma once
#include "Audio.h"
#include "Component.h"
#include <vector>
#include <gl/glm/glm.hpp>
using namespace glm;

class PlayerController;
class DimensionSwitch;
class ViewTransition;
class BoxCollider;
class Checkpoint;
class StageFlow;
class BookWorm;

// DimensionSwitch 다음에 갱신해 이동과 전환이 끝난 위치에서 체크포인트와 피해를 판정한다.
class PlayerHealth : public Component {
public:
	int maxHP = 3;					// 시작 체력
	float invincibleTime = 1.0f;	// 적과 가시에 맞은 뒤의 무적 시간(초)

	void Start() override;
	void Update(float deltaTime) override;

	// 가시에 닿으면 체크포인트로, 책벌레에 닿으면 knockbackDir 방향으로 튕긴다.
	void TakeDamage(bool toCheckpoint, float knockbackDir = 0.0f);
	void ReturnToCheckpoint();			// 체력을 유지하고 체크포인트에서 게이지를 채운다.
	void RestartStage();				// 현재 장의 시작 상태를 복구한다.
	void ResetForNewLevel();			// 새 장의 시작점과 피해 대상을 다시 읽는다.

	// HUD는 이벤트 횟수가 바뀌었을 때 효과를 한 번 재생한다.
	int GetHP() const { return hp; }							// 현재 하트 수
	int GetMaxHP() const { return maxHP; }						// 하트 칸 수
	int GetHurtCount() const { return hurtCount; }				// 누적 피격 횟수
	int GetGameOverCount() const { return gameOverCount; }		// 게임 오버 화면을 열 때 쓰는 누적 횟수
	int GetCheckpointSaveCount() const { return saveCount; }	// 체크포인트 저장 횟수
	vec3 GetCheckpoint() const { return checkpoint; }			// 마지막 체크포인트(발 위치)
	bool IsInvincible() const { return invincibleTimer > 0.0f; }	// 무적 중 깜빡임 표시
	int GetStompCount() const { return stompCount; }			// 밟아서 처치한 책벌레 수

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	PlayerController* player = nullptr;
	DimensionSwitch* dimension = nullptr;	// 체크포인트로 돌아갈 때 3D 게이지를 채운다
	BoxCollider* box = nullptr;
	ViewTransition* view = nullptr;
	StageFlow* stage = nullptr;			// 스테이지 클리어 대기·엔딩 동안은 검사를 멈춘다
	vector<Checkpoint*> flags;			// 레벨의 체크포인트 깃발들
	vector<BoxCollider*> spikes;		// 레벨의 가시 상자들
	vector<BookWorm*> worms;			// 레벨의 책벌레들

	int hp = 3;
	vec3 startFoot = vec3(0.0f);		// 첫 체크포인트 전의 부활 위치
	vec3 checkpoint = vec3(0.0f);		// 마지막 체크포인트(발 위치)
	bool hasKillY = false;				// 레벨 파일에 killY가 없으면 낙사를 검사하지 않는다
	float killY = 0.0f;
	float invincibleTimer = 0.0f;		// 남은 무적 시간(초)

	double lastHurtTime = -1.0;			// 같은 프레임의 중복 피해를 거르기 위한 ctx.time
	int hurtCount = 0;
	int gameOverCount = 0;
	int saveCount = 0;
	int stompCount = 0;

	void TouchCheckpoints();
	void TouchSpikes();
	void TouchWorms();
	bool Touches(BoxCollider* other) const;
	void FallIntoPit();
	bool LoseHP(Audio::Effect cue);
	void GameOver();
};
