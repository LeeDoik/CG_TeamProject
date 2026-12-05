#pragma once
#include "Component.h"
#include <gl/glm/glm.hpp>
using namespace glm;

// PlayerHealth가 저장할 부활 위치와 깃발 표시를 맡는다.
class Checkpoint : public Component {
public:
	vec3 foot;		// 부활할 발 위치

	Checkpoint(vec3 foot) : foot(foot) {}

	// 깃발 색과 켜짐 그림을 함께 바꾼다.
	void SetActive(bool on);
};
