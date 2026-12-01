#pragma once
#include <gl/glm/glm.hpp>

// 오른쪽(0초)과 왼쪽(0.20초) 사이에서 시간을 앞뒤로 움직인다.
// 도중에 방향을 바꾸면 지금 그린 각도에서 같은 경로를 되짚는다.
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
