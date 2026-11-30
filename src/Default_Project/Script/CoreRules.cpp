#include "CoreRules.h"
#include <cmath>
#include <gl/glm/gtc/matrix_transform.hpp>

// [AI 임시 코드] 직접 다시 작성할 것 (CoreRules.h 참고)
//
// 원근 행렬은 초점면에서 화면 세로 절반이 d · tan(fov / 2)인 화면을 만든다.
// 이것이 2D 직교 화면의 세로 절반 halfHeight와 같으면, 초점면 위 물체(바라보는 점의 플레이어)는
// d가 얼마이든 화면에서 같은 크기로 보인다. 그래서 d를 바꾸는 동안 캐릭터 크기가 출렁이지 않는다.
//   d · tan(fov / 2) = halfHeight   →   fov = 2 · atan(halfHeight / d)
// 예: 3D 끝값 d = 12.6이면 fov = 2 · atan(5.6 / 12.6) ≈ 47.9°, 2D 쪽 끝값 d = 50이면 ≈ 12.8°
glm::mat4 DollyZoomProjection(float d, float halfHeight, float aspect, float nearPlane, float farPlane) {
	float fov = 2.0f * std::atan(halfHeight / d);
	return glm::perspective(fov, aspect, nearPlane, farPlane);
}
