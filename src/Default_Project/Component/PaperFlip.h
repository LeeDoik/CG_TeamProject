#pragma once
#include <gl/glm/glm.hpp>

// 종이가 도는 중에 방향을 바꾸면 현재 각도에서 거꾸로 돌아간다.
class PaperFlip {
public:
	void Update(bool faceLeft, float deltaTime) {
		time = glm::clamp(time + (faceLeft ? deltaTime : -deltaTime), 0.0f, duration);
	}

	float Angle() const {
		return glm::radians(180.0f) * glm::smoothstep(0.0f, duration, time);
	}

private:
	static constexpr float duration = 0.20f;
	float time = 0.0f;
};
