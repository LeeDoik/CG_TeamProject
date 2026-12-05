#pragma once
#include "Component.h"
#include <gl/glm/glm.hpp>
using namespace glm;

class Camera;
class Transform;
class Object;

enum class ViewMode {
	View2D,		// 정면 직교 투영
	View3D		// 위에서 내려다보는 원근 투영
};

// 장식의 펼침 순서와 깊이 배율을 개별 지정한다.
class UnfoldLayer : public Component {
public:
	float order = -1.0f;		// 펼침 순서(0~1). 음수면 플레이어와의 거리로 정한다.
	float depthScale = 1.0f;	// 그릴 때 기준면에서 벌어지는 깊이의 배율
								// 충돌하는 물체는 그림과 상자를 맞추기 위해 1로 둔다.

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};

// 플레이어를 따라가며 투영을 전환하고 물체마다 책 펼침 행렬을 계산한다.
class ViewTransition : public Component {
public:
	float transitionTime = 0.5f;	// 전환 시간(초)
	float orthoHalfHeight = 5.6f;	// 직교 화면의 세로 반높이(칸)
	float pitch3D = 40.0f;			// 3D 카메라가 내려다보는 각도(도)
	float distance3D = 12.6f;		// 3D 카메라에서 바라보는 점까지 거리
	float distance2D = 50.0f;		// 2D 카메라 거리. 직교라 화면 크기에는 영향 없음
	float focusHeight = 1.0f;		// 플레이어 위치를 기준으로 한 초점 높이
	float followSharpness = 8.0f;	// 따라가는 빠르기(클수록 바로 붙음)
	float shakeAmplitude = 0.15f;	// 흔들림 세기(칸). 흔들리는 동안 점점 줄어든다

	// 책장 배치
	float flatScale = 0.02f;		// 접힌 책에서 앞뒤 순서를 남기는 깊이 배율
	float spreadRange = 10.0f;		// 가장 늦게 펼칠 물체까지의 거리(칸)
	float spreadDelay = 0.4f;		// 마지막 물체의 시작 지연(전체 전환 시간의 비율)
	float bounceTime = 0.4f;		// 전환이 막혔을 때 튕겨 돌아오는 시간(초)
	float liftAmount = 0.13f;		// 2D에서 펼치기가 막혔을 때 들썩이는 양
	float catchAmount = 0.25f;		// 3D에서 접기가 막혔을 때 잠깐 접히는 양
	float liftPeek = 0.3f;			// 정면에서도 책장 반동이 보이게 기울이는 비율

	void Start() override;
	void Update(float deltaTime) override;

	ViewMode GetMode() const { return mode; }
	bool IsTransitioning() const { return transitioning; }
	float GetViewT() const { return viewT; }	// 0 = 2D, 1 = 3D. 전환 중에는 시간에 정비례
	float GetCameraBlend() const;				// 카메라 기울기와 스프라이트 깊이에 쓰는 보간값

	void BeginTransition(ViewMode to);	// 전환 조건을 통과한 모드로 이동한다.
	void Shake(float duration);			// 카메라 흔들림 시간은 초 단위다.
	void Bounce();						// 막힌 책장이 튕겨 돌아오는 연출
	void SnapFocusToTarget(); // 순간이동 직후 낙하 중의 추적 위치를 버린다.
	void ResetTo2D();					// 새 장의 플레이어 위치에 2D 시점을 맞춘다.

	bool drawingTitlePage = false; // 이 패스의 바닥·앞표지는 타이틀 책 메시가 그린다.
	void SetTitleOpening(float seconds, float idle, float aspect);
	float TitleTableau() const;
	float TitleRise(float order) const;
	float GetUnfoldScale(float order) const;							// order는 물체가 펼쳐지는 순서(0~1)
	mat4 GetUnfoldMatrix(Object* obj, float xMin, float xMax) const;	// 물체의 월드 x 범위를 기준으로 구한 깊이 압축 행렬
	static mat4 UnfoldMatrixFor(Camera* activeCamera, Object* obj, float xMin, float xMax);	// 카메라에 ViewTransition이 없으면 단위 행렬(그대로)

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	float titleTime = -1.0f, titleIdle = 0.0f;
	Object* targetObj = nullptr;
	Transform* target = nullptr;
	Camera* camera = nullptr;

	ViewMode mode = ViewMode::View2D;
	ViewMode targetMode = ViewMode::View2D;
	bool transitioning = false;
	float timer = 0.0f;
	float viewT = 0.0f;
	vec3 focus = vec3(0.0f);
	float shakeTimer = 0.0f;		// 남은 흔들림 시간
	float shakeDuration = 0.0f;		// 이번 흔들림 전체 시간
	float bounceTimer = 0.0f;		// 남은 반동 시간(초)
	bool bounceFrom3D = false;		// 막히기 직전의 시점

	void UpdateCamera(float deltaTime);
	float DollyDistance(float c) const;			// 돌리 줌: 카메라에서 바라보는 점까지 거리
	float Progress(float p, float wait) const;	// 물체마다 다른 시작 지연을 적용한 전환 진행도
};
