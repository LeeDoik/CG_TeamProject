#pragma once
#include "Component.h"
#include <gl/glm/glm.hpp>
using namespace glm;

class Camera;
class Transform;
class Object;

enum class ViewMode {
	View2D,		// 직교투영, 정면에서 따라감
	View3D		// 원근투영, 위·앞쪽에서 내려다보며 따라감
};

// 책 펼침 연출에서 특정 물체만 펼침 순서·깊이를 다르게 할 때 붙이는 설정 (ViewTransition::GetUnfoldMatrix가 읽는다)
//  붙이지 않으면 기본 규칙: 플레이어와 x로 가까운 것부터 펼치고, 실제 깊이(s = 1)까지 편다.
//  배경판처럼 충돌이 없는 장식에 쓴다. 지금 장면에는 붙인 물체가 없다.
//  JSON: { "type": "UnfoldLayer", "properties": { "order": 1.0, "depthScale": 1.0 } }
class UnfoldLayer : public Component {
public:
	float order = -1.0f;		// 펼침 순서 0(가장 먼저) ~ 1(가장 나중). -1이면 기본(플레이어와 x로 떨어진 거리로 정함)
	float depthScale = 1.0f;	// 눌림 배율 s에 곱하는 값. 1이면 실제 깊이, 2면 기준면에서 두 배 멀리 그린다.
								// 충돌 상자가 있는 물체는 1로 둔다(그림과 충돌이 어긋나므로)

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);
};

// 메인 카메라에 붙이는 컴포넌트
//  - 플레이어(target)를 따라가는 카메라
//  - 2D ↔ 3D 시점 전환 (0.5초 동안 돌리 줌: 바라보는 점 고정, 각도·거리·화각을 함께 바꿈, 그동안 게임 멈춤)
//    E 키 입력과 전환 조건 검사는 DimensionSwitch가 하고, 통과하면 BeginTransition을 부른다
//  - Camera의 투영 행렬을 덮어써서 전환 중간 행렬을 넘긴다
//  - 전환이 막히면 화면을 흔든다(Shake)
//  - 책 펼침 연출(BookUnfold.h): 물체마다 그릴 때 곱할 눌림 행렬을 내준다(GetUnfoldMatrix).
//    2D는 덮인 책(깊이를 기준면 쪽으로 눌러 납작), 3D는 펼친 책(실제 깊이). 그림만 바꾸고 게임 규칙은 그대로다
class ViewTransition : public Component {
public:
	// 기획서 4.1 수치
	float transitionTime = 0.5f;	// 전환 시간(초)
	float orthoHalfHeight = 5.6f;	// 2D 화면 세로 절반(칸). 세로 약 11.2칸
	float pitch3D = 40.0f;			// 3D 카메라가 내려다보는 각도(도)
	float distance3D = 12.6f;		// 3D 카메라에서 바라보는 점까지 거리
	float distance2D = 50.0f;		// 2D 카메라 거리. 직교라 화면 크기에는 영향 없음
	float focusHeight = 1.0f;		// 바라보는 점 = 플레이어 위치 + 이 높이
	float followSharpness = 8.0f;	// 따라가는 빠르기(클수록 바로 붙음)
	float shakeAmplitude = 0.15f;	// 흔들림 세기(칸). 흔들리는 동안 점점 줄어든다

	// 책 펼침 연출 수치 (그림만 바뀐다)
	float flatScale = 0.02f;		// 2D(덮인 책)의 눌림 배율 s. 0이 아니라서 앞뒤 순서가 남는다
	float spreadRange = 10.0f;		// 플레이어에서 x로 이만큼(칸) 떨어진 물체가 가장 늦게 펼쳐진다. 2D 화면 가로 절반쯤
	float spreadDelay = 0.4f;		// 가장 늦은 물체가 기다리는 시간(전환 시간에 대한 비율). 물체 하나는 남은 60%(0.3초) 동안 움직인다
	float bounceTime = 0.4f;		// 전환이 막혔을 때 튕겨 돌아오는 시간(초)
	float liftAmount = 0.13f;		// 2D에서 막히면(게이지 부족) 펼침 정도가 이만큼 들썩였다 눌린다 (s 0.02 → 약 0.15)
	float catchAmount = 0.25f;		// 3D에서 막히면(겹침) 이만큼 접히다 걸려서 돌아온다 (s 1 → 약 0.75)
	float liftPeek = 0.3f;			// 2D에서 막혔을 때 카메라가 3D 쪽으로 기우는 정도(0~1, 0.3이면 약 12도). 정면 직교에서는 깊이가 보이지 않아서 필요하다

	void Start() override;
	void Update(float deltaTime) override;

	ViewMode GetMode() const { return mode; }
	bool IsTransitioning() const { return transitioning; }
	float GetViewT() const { return viewT; }	// 0 = 2D, 1 = 3D. 전환 중에는 시간에 정비례
	float GetCameraBlend() const;				// 카메라가 얼마나 3D인지(0 = 정면 직교, 1 = 3D). 각도·거리·스프라이트 깊이 당기기가 쓴다

	void BeginTransition(ViewMode to);	// to 모드로 0.5초 전환을 시작한다 (조건 검사는 부르는 쪽에서)
	void Shake(float duration);			// duration초 동안 화면을 흔든다 (전환 막힘)
	void Bounce();						// 전환 막힘: 책이 펼치려다(2D) / 접으려다(3D) 걸려서 튕겨 돌아온다 (그림만)
	void SnapFocusToTarget(); // 순간이동 직후 낙하 중의 추적 위치를 버린다.
	void ResetTo2D();					// 전환 없이 바로 2D, 카메라도 플레이어에 바로 붙인다 (다음 레벨, StageFlow가 부른다)

	// ---- 책 펼침 연출: 렌더러가 그릴 때 부른다 ----
	bool drawingTitlePage = false; // 이 패스의 바닥·앞표지는 타이틀 책 메시가 그린다.
	void SetTitleOpening(float seconds, float idle, float aspect);
	float TitleTableau() const;
	float TitleRise(float order) const;
	float GetUnfoldScale(float order) const;							// 물체 하나의 눌림 배율 s. order = 펼치는 순서(0 가장 먼저 ~ 1 가장 나중)
	mat4 GetUnfoldMatrix(Object* obj, float xMin, float xMax) const;	// obj를 그릴 때 곱할 눌림 행렬. xMin~xMax = obj가 차지하는 x 범위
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
	float bounceTimer = 0.0f;		// 남은 튕김 시간 (책 펼침 연출)
	bool bounceFrom3D = false;		// 3D에서 막혔는지(접히다 걸림), 2D에서 막혔는지(들썩임)

	void UpdateCamera(float deltaTime);
	float DollyDistance(float c) const;			// 돌리 줌: 카메라에서 바라보는 점까지 거리
	float Progress(float p, float wait) const;	// 전체 진행도 p에서 물체 하나의 진행도 q (wait만큼 늦게 출발)
};
