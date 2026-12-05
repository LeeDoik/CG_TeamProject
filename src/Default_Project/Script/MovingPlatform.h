#pragma once
#include "Component.h"
#include <gl/glm/glm.hpp>
using namespace glm;

class Transform;
class BoxCollider;
class ViewTransition;
class PlayerController;
class StageFlow;

// 발판 위치는 중심 + 진폭 × sin(2π t / 주기)이다. 멈춘 시간은 t에서 제외한다.
class MovingPlatform : public Component {
public:
	vec3 center;		// 중심
	vec3 amplitude;		// 진폭 (ax, ay, az)
	float period;		// 주기(초), 0보다 커야 한다

	MovingPlatform(vec3 center, vec3 amplitude, float period);

	void Start() override;
	void Update(float deltaTime) override;

private:
	Transform* tr = nullptr;
	BoxCollider* box = nullptr;
	ViewTransition* view = nullptr;
	PlayerController* player = nullptr;
	StageFlow* stage = nullptr;
	float elapsed = 0.0f;	// 왕복 운동의 경과 시간(초)
};
