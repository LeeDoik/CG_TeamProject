#pragma once
#include "Component.h"
#include <unordered_map>

class ViewTransition;

// 카메라와 플레이어 사이를 가리는 지형을 반투명하게 한다.
// 이미 흐려진 벽은 약간 넓혀 검사해 모서리에서 깜빡이지 않게 한다.
class WallFade : public Component {
public:
	float minAlpha = 0.35f;		// 다 흐려졌을 때 알파 (0 = 안 보임, 1 = 불투명)
	float fadeTime = 0.15f;		// 흐려지는 데·돌아오는 데 걸리는 시간(초)
	float keepMargin = 0.1f;	// 이미 흐려진 블록은 상자를 이만큼(칸) 넓혀 검사한다
	float floorSkip = 0.05f;	// 발밑 지형을 검사에서 뺄 높이 여유

	void Start() override;
	void Update(float deltaTime) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	Object* targetObj = nullptr;					// 플레이어
	ViewTransition* view = nullptr;					// 현재 카메라의 전환 비율
	unordered_map<unsigned int, float> amount;		// 블록 ID별 가림 정도
};
