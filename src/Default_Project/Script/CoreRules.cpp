#include "CoreRules.h"
#include <cmath>
#include <gl/glm/gtc/matrix_transform.hpp>

// 초점면의 세로 반높이 d × tan(fov / 2)를 고정해 카메라가 움직여도 플레이어의 크기를 유지한다.
glm::mat4 DollyZoomProjection(float d, float halfHeight, float aspect, float nearPlane, float farPlane) {
	float fov = 2.0f * std::atan(halfHeight / d);
	return glm::perspective(fov, aspect, nearPlane, farPlane);
}
