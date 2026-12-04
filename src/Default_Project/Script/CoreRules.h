#pragma once
#include <gl/glm/glm.hpp>

// ======================================================================
//  2단계의 차원별 충돌 규칙(기획서 4.3)은 PlayerController, 전환 조건과 3D 게이지(4.1, 4.2)는
//  DimensionSwitch에 두었다. 둘 다 오브젝트 상태(위치, 충돌 상자, 서 있는 발판)를 써야 해서다.
// ======================================================================

// 돌리 줌 원근 행렬 (기획서 4.1)
//  카메라에서 바라보는 점까지 거리가 d일 때, 바라보는 점이 있는 평면(초점면)에서
//  화면 세로 높이가 2D 직교 화면과 같도록 화각(fov)을 정한다.
//      화면 세로 = 2 · d · tan(fov / 2) = 2 · halfHeight (약 11.2칸)   →   fov = 2 · atan(halfHeight / d)
//  d가 크면 fov가 작아져 직교에 가까워지고, d가 작으면 fov가 커져 원근이 강해진다. 초점면의 크기는 늘 같다.
//  E를 누르면 ViewTransition이 0.5초 동안 d를 50 → 12.6(2D→3D) 또는 12.6 → 50(3D→2D)으로 바꾸며 부른다.
//  2D 끝(정면)에서는 이 행렬 대신 직교 행렬을 쓴다. 2D의 세상은 납작하게 눌려 있어 둘의 그림이 거의 같다.
glm::mat4 DollyZoomProjection(float d, float halfHeight, float aspect, float nearPlane, float farPlane);
