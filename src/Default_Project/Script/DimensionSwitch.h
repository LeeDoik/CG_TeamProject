#pragma once
#include "Component.h"
#include "ViewTransition.h"
#include <gl/glm/glm.hpp>
using namespace glm;

class PlayerController;
class PlayerHealth;
class StageFlow;

// 마지막 전환을 막은 조건
enum class SwitchBlock {
	None,
	LowGauge,	// 게이지가 15% 미만이라 3D로 못 간다
	Overlap		// 접었을 때 지형이나 가시와 겹침
};

// PlayerController가 이동을 마친 위치에서 전환 조건을 검사한다.
class DimensionSwitch : public Component {
public:
	float drainTime = 5.0f;		// 3D 게이지를 모두 쓰는 시간(초)
	float fillTime = 2.5f;		// 2D에서 완충하는 시간(초)
	float enterMin = 0.15f;		// 게이지가 이보다 적으면 3D로 못 간다
	float warningLevel = 0.2f;	// 3D에서 게이지가 이 이하이면 경고(깜빡임)

	float shakeTime = 0.3f;		// 화면 흔들림 시간(초)

	void Start() override;
	void Update(float deltaTime) override;

	void RefillGauge() { gauge = 1.0f; }	// 체크포인트 복귀 시 완충

	float GetGauge() const { return gauge; }							// 3D 게이지 0~1
	bool IsGaugeWarning() const;	// 3D에서만 잔량 경고를 표시한다.
	ViewMode GetMode() const;		// 전환이 끝날 때까지 이전 모드를 돌려준다.
	bool IsTransitioning() const;	// 카메라 전환 중인지 확인한다.
	int GetBlockedCount() const { return blockedCount; }				// 막힘 효과를 한 번만 재생하기 위한 누적 횟수
	float GetTimeSinceBlocked() const { return timeSinceBlocked; }		// 마지막 전환 거부 후 경과 시간(초)
	SwitchBlock GetLastBlockReason() const { return lastBlock; }		// 마지막으로 막힌 이유

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	bool warningSoundPlayed = false;	// 경고 구간에 들어갈 때 한 번만 알린다
	PlayerController* player = nullptr;
	PlayerHealth* health = nullptr;		// 강제 복귀가 막혔을 때 사용할 체크포인트
	ViewTransition* view = nullptr;
	StageFlow* stage = nullptr;			// 클리어와 엔딩 중에는 전환을 멈춘다.

	float gauge = 1.0f;
	int blockedCount = 0;
	float timeSinceBlocked = 999.0f;	// 아직 막힌 적 없음
	SwitchBlock lastBlock = SwitchBlock::None;

	void TryEnter3D();
	void TryReturnTo2D();
	void ForceReturnTo2D();
	void Block(SwitchBlock reason);
};
