#include "BookUnfold.h"

namespace BookUnfold {
	// pivotZ를 고정하는 깊이 변환은 z' = pivotZ + (z - pivotZ) × s 이다.
	// GLM은 열 우선이므로 z 이동량은 m[3][2]에 둔다.
	mat4 PressMatrix(float pivotZ, float s) {
		mat4 m(1.0f);
		m[2][2] = s;
		m[3][2] = (1.0f - s) * pivotZ;
		return m;
	}

	// Penner의 ease-out-back 곡선으로 종이가 10%쯤 더 펴졌다가 멈춘다.
	float EaseOutBack(float q) {
		const float c1 = 1.70158f;
		const float c3 = c1 + 1.0f;
		float u = q - 1.0f;
		return 1.0f + c3 * u * u * u + c1 * u * u;
	}

	// smoothstep(q²)로 접기 시작할 때는 천천히, 끝에서는 짧게 감속한다.
	float EaseFoldShut(float q) {
		float g = q * q;
		return g * g * (3.0f - 2.0f * g);
	}

	// 진행도 35%에서 걸린 뒤 같은 자리로 튕겨 돌아온다.
	float CatchAndReturn(float q) {
		const float hit = 0.35f;
		if (q < hit) {
			float a = q / hit;
			return a * a;
		}
		return 1.0f - EaseOutBack((q - hit) / (1.0f - hit));
	}
}
