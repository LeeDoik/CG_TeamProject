#pragma once
#include <gl/glm/glm.hpp>


// 초점면에서 직교 투영과 같은 높이를 보이도록 원근 투영의 화각을 정한다.
glm::mat4 DollyZoomProjection(float d, float halfHeight, float aspect, float nearPlane, float farPlane);
