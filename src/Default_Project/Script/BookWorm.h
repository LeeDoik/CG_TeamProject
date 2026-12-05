#pragma once
#include "Component.h"
#include <gl/glm/glm.hpp>
using namespace glm;

class Transform;
class ViewTransition;
class StageFlow;

// 책벌레는 일정한 속도로 순찰한다. 밟기와 옆면 피격은 PlayerHealth에서 판정한다.
class BookWorm : public Component {
public:
	float range;	// 왕복 범위: 처음 x ± range
	float speed;	// 칸/초. 0 이하이면 움직이지 않는다

	BookWorm(float range, float speed) : range(range), speed(speed) {}

	void Start() override;
	void Update(float deltaTime) override;

	bool IsAlive() const;	// 생존 여부
	void Kill();			// 책벌레를 비활성화한다.
	void Revive();			// 시작 위치에서 오른쪽으로 다시 출발한다.

	float GetDirection() const { return dir; }	// +1 오른쪽, -1 왼쪽

private:
	Transform* tr = nullptr;
	ViewTransition* view = nullptr;
	StageFlow* stage = nullptr;		// 클리어와 엔딩 중에는 순찰을 멈춘다.
	vec3 startPos = vec3(0.0f);		// 순찰 중심이자 재시작 위치
	float dir = 1.0f;
};
