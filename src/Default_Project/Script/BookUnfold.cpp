#include "BookUnfold.h"

namespace BookUnfold {
	// z' = s·z + (1 - s)·pivotZ  ( = pivotZ + (z - pivotZ)·s )
	// 단위 행렬에서 z 줄만 바꾼다. glm은 m[열][행]이라 m[2][2]가 z에 곱하는 값, m[3][2]가 z에 더하는 값이다.
	mat4 PressMatrix(float pivotZ, float s) {
		mat4 m(1.0f);
		m[2][2] = s;
		m[3][2] = (1.0f - s) * pivotZ;
		return m;
	}

	// ease-out-back (Robert Penner의 이징 식):  f(q) = 1 + c3·(q - 1)³ + c1·(q - 1)²
	//  c1 = 1.70158이면 q ≈ 0.58에서 1.1까지 넘쳤다가 q = 1에서 정확히 1로 돌아온다.
	//  처음 기울기가 커서(약 4.7) 빠르게 튀어나오고, 넘친 뒤 천천히 제자리에 선다 → 종이가 펴지며 튕기는 느낌
	float EaseOutBack(float q) {
		const float c1 = 1.70158f;
		const float c3 = c1 + 1.0f;
		float u = q - 1.0f;
		return 1.0f + c3 * u * u * u + c1 * u * u;
	}

	// smoothstep(q²)
	//  q²: 처음엔 천천히, 점점 빨라진다(책장이 넘어가며 빨라짐)
	//  smoothstep(g) = g²(3 - 2g): 끝(g = 1)에서 속도를 0으로 만든다
	//  q²가 끝에서 빨라서 멈추는 구간이 짧다. 가장 빠른 때가 q ≈ 0.77이고 남은 23% 동안 급히 멈춘다 → "탁"
	float EaseFoldShut(float q) {
		float g = q * q;
		return g * g * (3.0f - 2.0f * g);
	}

	// 앞 35% 동안 q²로 점점 빠르게 1까지 밀려 나가다가 걸리고,
	// 남은 65% 동안 1 - EaseOutBack으로 튕겨 돌아온다(반대쪽으로 10% 넘쳤다가 0에 멈춤).
	//  q = 0.35에서 값은 1로 이어지고, 속도만 뒤집힌다 = 무엇에 부딪혀 튕긴 모양
	float CatchAndReturn(float q) {
		const float hit = 0.35f;
		if (q < hit) {
			float a = q / hit;
			return a * a;
		}
		return 1.0f - EaseOutBack((q - hit) / (1.0f - hit));
	}
}
