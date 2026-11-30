#pragma once
#include "Component.h"
#include <unordered_map>

class ViewTransition;

// 3D에서 카메라와 플레이어 사이를 가리는 지형 블록을 반투명하게 한다 (기획서 4.1 표 "3D 모드: 카메라를 가리는 벽은 반투명", 5.3 벽)
//  메인 카메라(ViewTransition이 붙은 오브젝트)에 붙인다. 그림만 바뀌고 충돌·게임 규칙은 그대로다.
//
//  1. 가리는 블록: 카메라 → 플레이어 몸 다섯 점(발·가운데·머리, 가운데 높이의 양 끝) 선분이 블록 상자(AABB)를 지나면 "가린다"
//     - 지형 블록 = MeshRenderer3D와 막는 BoxCollider(트리거 아님)가 함께 있는 오브젝트 (레벨의 block·mover)
//     - 윗면이 플레이어 발 높이 이하인 블록(바닥, 딛고 선 발판)은 뺀다
//  2. 서서히: 블록마다 가림 정도(0 ~ 1)를 fadeTime(0.15초)에 걸쳐 올리고 내린다
//     이미 흐려진 블록은 상자를 keepMargin만큼 넓혀 검사한다 → 상자 경계에서 켜졌다 꺼졌다 하지 않는다
//  3. MeshRenderer3D::alpha = 1 - (1 - minAlpha) × 가림 정도 × 카메라가 3D인 정도(ViewTransition::GetCameraBlend)
//     2D(0)에서는 언제나 1이라 화면이 전과 같다. 전환 중에는 카메라가 3D 쪽으로 간 만큼만 흐려진다
//
//  그리는 쪽: alpha < 1인 블록은 DrawScene(main.cpp)이 불투명 물체·스프라이트를 다 그린 뒤 카메라에서 먼 것부터 그리고,
//  MeshRenderer3D::Render가 깊이 쓰기를 끄고 alpha로 섞는다
//  JSON: { "type": "WallFade", "properties": { "target": "Player", "minAlpha": 0.35, "fadeTime": 0.15 } }
class WallFade : public Component {
public:
	float minAlpha = 0.35f;		// 다 흐려졌을 때 알파 (0 = 안 보임, 1 = 불투명)
	float fadeTime = 0.15f;		// 흐려지는 데·돌아오는 데 걸리는 시간(초)
	float keepMargin = 0.1f;	// 이미 흐려진 블록은 상자를 이만큼(칸) 넓혀 검사한다
	float floorSkip = 0.05f;	// 윗면이 (발 높이 + 이 값) 이하인 블록은 바닥으로 보고 검사하지 않는다

	void Start() override;
	void Update(float deltaTime) override;

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	Object* targetObj = nullptr;					// 플레이어
	ViewTransition* view = nullptr;					// 같은 오브젝트의 시점 전환. 카메라가 얼마나 3D인지 읽는다
	unordered_map<unsigned int, float> amount;		// 블록 오브젝트 id → 가림 정도 (0이 된 블록은 지운다)
};
