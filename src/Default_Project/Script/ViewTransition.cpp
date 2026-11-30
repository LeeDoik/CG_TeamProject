#include "ViewTransition.h"
#include "Camera.h"
#include "Object.h"
#include "Transform.h"
#include "CoreRules.h"
#include "BookUnfold.h"
#include <cmath>
#include <algorithm>
#include <gl/glm/gtc/quaternion.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	// 카메라 오브젝트의 앞(+z)이 dir을 보게 하는 회전
	// 엔진 Camera는 로컬 +z를 앞으로 쓰고, quatLookAtRH는 -z를 주어진 방향에 맞추므로 방향을 뒤집어 넘긴다.
	quat LookRotation(vec3 dir) {
		return quatLookAtRH(-normalize(dir), vec3(0.0f, 1.0f, 0.0f));
	}
}

void ViewTransition::Start() {
	camera = gameObject->GetComponent<Camera>();
	if (camera) camera->useProjectionOverride = true;
	else cout << "[ViewTransition] " << gameObject->name << " 오브젝트에 Camera가 없습니다." << endl;

	if (targetObj) target = targetObj->GetComponent<Transform>();
	if (target) focus = target->worldPosition;

	UpdateCamera(0.0f);
}

void ViewTransition::Update(float deltaTime) {
	// E 키와 전환 조건(게이지, 겹침)은 DimensionSwitch가 보고 BeginTransition을 부른다

	// 전환 진행: 0.5초 동안 viewT를 0→1 또는 1→0으로 바꾼다
	if (transitioning) {
		timer += deltaTime;
		float p = std::min(1.0f, timer / transitionTime);
		viewT = (targetMode == ViewMode::View3D) ? p : 1.0f - p;

		if (p >= 1.0f) {
			mode = targetMode;
			transitioning = false;
			cout << "[시점] " << (mode == ViewMode::View3D ? "3D" : "2D") << " 전환 끝" << endl;
		}
	}

	UpdateCamera(deltaTime);
}

void ViewTransition::BeginTransition(ViewMode to) {
	if (transitioning || to == mode) return;
	targetMode = to;
	transitioning = true;
	timer = 0.0f;
	cout << "[시점] " << (to == ViewMode::View3D ? "2D → 3D" : "3D → 2D") << " 전환 시작" << endl;
}

void ViewTransition::Shake(float duration) {
	shakeDuration = duration;
	shakeTimer = duration;
}

// 다음 레벨을 시작할 때 (기획서 3.3, StageFlow::LoadNextLevel)
//  0.5초 전환 없이 바로 2D로 돌린다. 새 스테이지는 언제나 2D에서 시작한다.
//  바라보는 점도 플레이어 자리로 바로 옮긴다. 천천히 따라가게 두면 지난 레벨 끝에서 새 start까지 화면이 미끄러지기 때문이다.
void ViewTransition::ResetTo2D() {
	mode = ViewMode::View2D;
	targetMode = ViewMode::View2D;
	transitioning = false;
	timer = 0.0f;
	viewT = 0.0f;
	shakeTimer = 0.0f;
	if (target) focus = target->worldPosition;
	UpdateCamera(0.0f);
}

void ViewTransition::UpdateCamera(float deltaTime) {
	if (!camera) return;
	Transform* tr = gameObject->GetComponent<Transform>();

	// 1. 바라보는 점: 플레이어를 부드럽게 따라간다
	if (target) {
		float follow = 1.0f - std::exp(-followSharpness * deltaTime);
		focus += (target->worldPosition - focus) * follow;
	}
	vec3 look = focus + vec3(0.0f, focusHeight, 0.0f);

	// 2. 카메라가 얼마나 3D인지 c (0 = 2D 정면, 1 = 3D). 전환 중에는 smoothstep(viewT)
	float c = GetCameraBlend();

	// 3. 돌리 줌 (기획서 4.1): 바라보는 점은 고정한 채 각도와 거리만 바꾼다.
	//    각도는 회전 보간(slerp), 거리는 DollyDistance(c). 카메라는 바라보는 점에서 d만큼 뒤에 둔다.
	//    위치를 따로 보간하면 전환 도중 화면 중심이 플레이어에서 벗어난다.
	float pitchRad = radians(pitch3D);
	vec3 toEye3D = vec3(0.0f, std::sin(pitchRad), std::cos(pitchRad));	// 바라보는 점 → 3D 카메라 방향

	quat rot2D = LookRotation(vec3(0.0f, 0.0f, -1.0f));	// 정면(-z 방향)을 본다
	quat rot3D = LookRotation(-toEye3D);					// 위·앞쪽에서 내려다본다
	quat rot = slerp(rot2D, rot3D, c);
	float dist = DollyDistance(c);
	vec3 eye = look - (rot * vec3(0.0f, 0.0f, 1.0f)) * dist;

	// 흔들림(전환 막힘): 카메라를 화면의 좌우·위아래로 조금씩 떨게 한다. 남은 시간에 비례해 약해진다.
	if (shakeTimer > 0.0f) {
		shakeTimer = std::max(0.0f, shakeTimer - deltaTime);
		float strength = shakeAmplitude * (shakeTimer / shakeDuration);
		float phase = shakeTimer * 60.0f;
		vec3 screenRight = rot * vec3(1.0f, 0.0f, 0.0f);
		vec3 screenUp = rot * vec3(0.0f, 1.0f, 0.0f);
		eye += screenRight * (std::sin(phase * 1.3f) * strength) + screenUp * (std::cos(phase) * strength);
	}

	tr->SetLocalRotation(rot);
	tr->SetLocalPosition(eye);

	// 4. 투영 행렬: 2D 정면(c = 0)이면 직교, 조금이라도 3D 쪽이면 돌리 줌 원근(CoreRules)
	//    원근 화각은 2·d·tan(fov/2) = 화면 세로(2·orthoHalfHeight)가 되게 정해서, 초점면(플레이어)의 크기가 늘 같다.
	//    직교 → 원근으로 갈아타는 순간에는 세상이 납작하게 눌려 있다(s = 0.02, 앞뒤 폭 6칸 → 0.12칸).
	//    거리 50에서 0.06칸 앞뒤로 떨어진 물체의 크기 차이는 0.1% 남짓이라 그림이 튀지 않는다.
	//    그래서 두 행렬을 원소마다 섞을(예전 BlendProjection) 필요가 없다.
	float aspect = (camera->aspectRatio > 0.0f) ? camera->aspectRatio : 16.0f / 9.0f;	// DrawScene이 매 프레임 갱신
	float halfH = orthoHalfHeight;
	float halfW = halfH * aspect;

	if (c > 0.0f) camera->projectionOverride = DollyZoomProjection(dist, halfH, aspect, camera->nearPlane, camera->farPlane);
	else camera->projectionOverride = ortho(-halfW, halfW, -halfH, halfH, camera->nearPlane, camera->farPlane);
}

// 카메라가 얼마나 3D인지 c (0 = 2D 정면 직교, 1 = 3D 내려다봄)
//  viewT(시간에 정비례)를 smoothstep으로 바꿔 천천히 출발하고 천천히 도착한다.
float ViewTransition::GetCameraBlend() const {
	float c = smoothstep(0.0f, 1.0f, viewT);
	return std::clamp(c, 0.0f, 1.0f);
}

// 돌리 줌 거리: c = 0이면 distance2D(50), c = 1이면 distance3D(12.6). 끝값은 그대로 쓴다.
//  사이에서는 1/d를 고르게 섞는다. 원근감(가까운 것이 먼 것보다 커 보이는 정도)은 1/d에 비례해서,
//  d를 고르게 바꾸면 원근감이 끝에서 몰려 생기고 1/d를 고르게 바꾸면 고르게 생긴다.
float ViewTransition::DollyDistance(float c) const {
	if (c <= 0.0f) return distance2D;
	if (c >= 1.0f) return distance3D;
	return 1.0f / mix(1.0f / distance2D, 1.0f / distance3D, c);
}

// ======================================================================
//  책 펼침 연출 (BookUnfold.h): 물체 하나를 그릴 때 깊이를 얼마나 누를지
// ======================================================================

// 물체 하나의 눌림 배율 s (1 = 실제 깊이, flatScale = 덮인 책)
//  먼저 펼침 정도 u(0 = 덮임, 1 = 펼침)를 구하고 s = flatScale ~ 1 사이로 바꾼다.
//  - 2D, 3D에 머물러 있으면 u = 0, 1
//  - 2D → 3D: 가까운 것(order 0)부터 출발하고, EaseOutBack으로 펴지며 끝에서 살짝 넘쳤다 돌아온다
//  - 3D → 2D: 먼 것(order 1)부터 출발하고, EaseFoldShut으로 점점 빨리 접히다 "탁" 닫힌다
//    → 가까운 것이 가장 늦게, 전환이 끝나는 순간에 닫힌다
float ViewTransition::GetUnfoldScale(float order) const {
	float u = (mode == ViewMode::View3D) ? 1.0f : 0.0f;

	if (transitioning) {
		float p = std::min(1.0f, timer / transitionTime);
		bool opening = (targetMode == ViewMode::View3D);
		float q = Progress(p, opening ? order : 1.0f - order);
		u = opening ? BookUnfold::EaseOutBack(q) : 1.0f - BookUnfold::EaseFoldShut(q);
	}

	return mix(flatScale, 1.0f, u);
}

// 전체 진행도 p(0~1)에서 물체 하나의 진행도 q(0~1)
//  wait(0~1)에 spreadDelay를 곱한 만큼 늦게 출발하고, 남은 (1 - spreadDelay) 동안 움직인다.
//  가장 늦은 물체(wait = 1)도 p = 1에 끝나므로 전체가 전환 시간 0.5초 안에 끝난다.
float ViewTransition::Progress(float p, float wait) const {
	float delay = spreadDelay * wait;
	return std::clamp((p - delay) / (1.0f - spreadDelay), 0.0f, 1.0f);
}

// obj를 그릴 때 곱할 눌림 행렬
//  기준면 = 플레이어가 선 깊이(z). 전환 중에는 게임이 멈춰 있으므로 전환을 시작할 때의 플레이어 z와 같다.
//   플레이어를 기준면에 두면 (1) 플레이어 그림이 움직이지 않고 (2) 카메라가 바라보는 점(플레이어)도 그 면 위라서
//   세상이 카메라가 보는 곳을 중심으로 접히고 펴진다. 페이지 면(z = 0)을 쓰면 플레이어가 z -2에 있을 때 같이 밀려난다.
//  펼치는 순서 = 플레이어 x에서 이 물체의 x 범위까지 거리 / spreadRange (0~1).
//   물체 x 범위 안에 플레이어가 있으면 0(발밑의 땅은 가장 먼저). UnfoldLayer가 있으면 그 값을 쓴다.
mat4 ViewTransition::GetUnfoldMatrix(Object* obj, float xMin, float xMax) const {
	if (!target) return mat4(1.0f);

	UnfoldLayer* layer = obj ? obj->GetComponent<UnfoldLayer>() : nullptr;
	float order;
	if (layer && layer->order >= 0.0f) {
		order = std::min(layer->order, 1.0f);
	}
	else {
		float px = target->worldPosition.x;
		float dx = std::max({ 0.0f, xMin - px, px - xMax });
		order = std::min(dx / spreadRange, 1.0f);
	}

	float s = GetUnfoldScale(order);
	if (layer) s *= layer->depthScale;
	return BookUnfold::PressMatrix(target->worldPosition.z, s);
}

// 렌더러용: 그리는 카메라에 ViewTransition이 붙어 있을 때만 누른다. 없으면(엔진 기본 씬 등) 단위 행렬 = 그대로 그린다
mat4 ViewTransition::UnfoldMatrixFor(Camera* activeCamera, Object* obj, float xMin, float xMax) {
	if (!activeCamera) return mat4(1.0f);
	ViewTransition* view = activeCamera->gameObject->GetComponent<ViewTransition>();
	return view ? view->GetUnfoldMatrix(obj, xMin, xMax) : mat4(1.0f);
}

Component* ViewTransition::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	ViewTransition* vt = obj->AddComponent<ViewTransition>();

	if (props.contains("target")) {
		string targetName = props["target"];
		auto it = spawnedObjects.find(targetName);
		if (it != spawnedObjects.end()) vt->targetObj = it->second;
		else cout << "[ViewTransition] target 오브젝트를 찾지 못했습니다: " << targetName << endl;
	}
	if (props.contains("transitionTime")) vt->transitionTime = props["transitionTime"];
	if (props.contains("orthoHalfHeight")) vt->orthoHalfHeight = props["orthoHalfHeight"];
	if (props.contains("pitch3D")) vt->pitch3D = props["pitch3D"];
	if (props.contains("distance3D")) vt->distance3D = props["distance3D"];
	if (props.contains("focusHeight")) vt->focusHeight = props["focusHeight"];
	if (props.contains("followSharpness")) vt->followSharpness = props["followSharpness"];
	if (props.contains("flatScale")) vt->flatScale = props["flatScale"];
	if (props.contains("spreadRange")) vt->spreadRange = props["spreadRange"];
	if (props.contains("spreadDelay")) vt->spreadDelay = props["spreadDelay"];

	return vt;
}

REGISTER_COMPONENT(ViewTransition)

Component* UnfoldLayer::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	UnfoldLayer* layer = obj->AddComponent<UnfoldLayer>();

	if (props.contains("order")) layer->order = props["order"];
	if (props.contains("depthScale")) layer->depthScale = props["depthScale"];

	return layer;
}

REGISTER_COMPONENT(UnfoldLayer)
