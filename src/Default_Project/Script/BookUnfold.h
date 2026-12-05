#pragma once
#include <gl/glm/glm.hpp>
using namespace glm;

// 접힌 책도 깊이 배율을 0.02로 남겨 종이의 앞뒤 순서를 지킨다.
namespace BookUnfold {
	// 기준면을 향해 z만 s배 하는 렌더 행렬
	mat4 PressMatrix(float pivotZ, float s);

	// q는 물체 하나의 전환 진행도(0~1)
	float EaseOutBack(float q);		// 펼칠 때 끝을 조금 지나쳤다가 멈춘다.
	float EaseFoldShut(float q);	// 접힐 때는 끝에서 짧게 감속한다.
	float CatchAndReturn(float q);	// 전환이 막히면 걸렸다가 되돌아온다.
}
