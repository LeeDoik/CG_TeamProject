#include "ViewTransition.h"
#include "Audio.h"
#include "Camera.h"
#include "Object.h"
#include "Transform.h"
#include "CoreRules.h"
#include "BookUnfold.h"
#include "TitleBook.h"
#include <cmath>
#include <algorithm>
#include <gl/glm/gtc/quaternion.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	// Camera의 앞은 +z이고 quatLookAtRH는 -z를 앞에 두므로 방향을 뒤집는다.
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

	// viewT는 전환 시간에 비례하고 곡선은 그릴 때 적용한다.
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

	// 전환이 막힌 뒤의 반동은 별도 타이머로 계산한다.
	if (bounceTimer > 0.0f) bounceTimer = std::max(0.0f, bounceTimer - deltaTime);

	UpdateCamera(deltaTime);
}

void ViewTransition::BeginTransition(ViewMode to) {
	if (transitioning || to == mode) return;
	Audio::Play(to == ViewMode::View3D ? Audio::Unfold : Audio::Fold);
	targetMode = to;
	transitioning = true;
	timer = 0.0f;
	cout << "[시점] " << (to == ViewMode::View3D ? "2D → 3D" : "3D → 2D") << " 전환 시작" << endl;
}

void ViewTransition::Shake(float duration) {
	shakeDuration = duration;
	shakeTimer = duration;
}

// 모드 전환에 실패하면 현재 모드에서 책장만 튕겨 돌아온다.
void ViewTransition::Bounce() {
	bounceTimer = bounceTime;
	bounceFrom3D = (mode == ViewMode::View3D);
}

// 새 장에서는 지난 장 끝에서 화면이 미끄러지지 않도록 2D 시점을 시작 위치에 맞춘다.
void ViewTransition::ResetTo2D() {
	mode = ViewMode::View2D;
	targetMode = ViewMode::View2D;
	transitioning = false;
	timer = 0.0f;
	viewT = 0.0f;
	shakeTimer = 0.0f;
	bounceTimer = 0.0f;
	SnapFocusToTarget();
}

void ViewTransition::SnapFocusToTarget() {
	if (target) focus = target->worldPosition;
	UpdateCamera(0.0f);
}

void ViewTransition::UpdateCamera(float deltaTime) {
	if (!camera) return;
	Transform* tr = gameObject->GetComponent<Transform>();

	// 카메라가 따라갈 초점
	if (target) {
		float follow = 1.0f - std::exp(-followSharpness * deltaTime);
		focus += (target->worldPosition - focus) * follow;
	}
	vec3 look = focus + vec3(0.0f, focusHeight, 0.0f);

	// 카메라 각도와 거리에 함께 쓸 전환 비율
	float c = GetCameraBlend();

	// 초점을 고정하고 회전과 거리로 카메라 위치를 구해 플레이어를 화면 가운데에 둔다.
	float pitchRad = radians(pitch3D);
	vec3 toEye3D = vec3(0.0f, std::sin(pitchRad), std::cos(pitchRad));	// 초점에서 카메라를 향하는 방향

	quat rot2D = LookRotation(vec3(0.0f, 0.0f, -1.0f));	// 정면(-z 방향)을 본다
	quat rot3D = LookRotation(-toEye3D);					// 위·앞쪽에서 내려다본다
	quat rot = slerp(rot2D, rot3D, c);
	float dist = DollyDistance(c);
	float halfH = orthoHalfHeight;
	float shiftX = 0.0f;
	if (titleTime >= 0.0f) {
		const auto book = TitleBook::Frame(titleTime, titleIdle, camera->aspectRatio);
		const float entry = 1.0f - TitleTableau();
		look = mix(book.focus, look, entry);
		rot = slerp(LookRotation(-book.toEye), rot, entry);
		dist = mix(book.distance, dist, entry);
		halfH = mix(book.halfHeight, halfH, entry);
		shiftX = book.shiftX * (1.0f-entry);
	}
	vec3 eye = look - (rot * vec3(0.0f, 0.0f, 1.0f)) * dist;

	// 전환이 막히면 화면 축을 따라 흔들고 남은 시간에 맞춰 진폭을 줄인다.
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

	// 정면에서는 직교 투영을 쓰고, 펼치기 시작하면 초점면 높이가 같은 원근 투영으로 바꾼다.
	// 카메라 거리 d와 화각은 d × tan(fov / 2) = orthoHalfHeight를 만족한다.
	float aspect = (camera->aspectRatio > 0.0f) ? camera->aspectRatio : 16.0f / 9.0f;	// DrawScene이 매 프레임 갱신
	float halfW = halfH * aspect;

	if (c > 0.0f) camera->projectionOverride = DollyZoomProjection(dist, halfH, aspect, camera->nearPlane, camera->farPlane);
	else camera->projectionOverride = ortho(-halfW, halfW, -halfH, halfH, camera->nearPlane, camera->farPlane);
	camera->projectionOverride[2][0] -= shiftX;
}

// 첫 장의 준비 틱 이후에는 월드를 멈춘 채 카메라와 종이만 UI 시계로 갱신한다.
void ViewTransition::SetTitleOpening(float seconds, float idle, float aspect) {
	titleTime = seconds;
	titleIdle = idle;
	if (camera) camera->aspectRatio = aspect;
	UpdateCamera(0.0f);
}

float ViewTransition::TitleTableau() const {
	return titleTime < 0.0f ? 0.0f : TitleBook::Tableau(titleTime);
}

float ViewTransition::TitleRise(float order) const {
	float p = std::clamp((titleTime-TitleBook::stageStart)/1.02f,0.0f,1.0f);
	return BookUnfold::EaseOutBack(Progress(p,order));
}

// 2D에서 막힌 경우에만 깊이가 보이도록 카메라를 살짝 기울인다.
// 3D에서 기울이면 스프라이트가 앞벽 너머로 당겨져 보일 수 있다.
float ViewTransition::GetCameraBlend() const {
	if (titleTime >= 0.0f) return 1.0f - smoothstep(2.06f, TitleBook::duration, titleTime);
	float c = smoothstep(0.0f, 1.0f, viewT);
	if (bounceTimer > 0.0f && !bounceFrom3D) c += liftPeek * BookUnfold::CatchAndReturn(1.0f - bounceTimer / bounceTime);
	return std::clamp(c, 0.0f, 1.0f);
}

// 원근감이 전환 끝에 몰리지 않도록 거리의 역수 1/d를 보간한다.
float ViewTransition::DollyDistance(float c) const {
	if (c <= 0.0f) return distance2D;
	if (c >= 1.0f) return distance3D;
	return 1.0f / mix(1.0f / distance2D, 1.0f / distance3D, c);
}


// 플레이어와 가까운 물체부터 펼치고 접을 때는 먼 물체부터 움직인다.
float ViewTransition::GetUnfoldScale(float order) const {
	if (titleTime >= 0.0f) return mix(flatScale,1.0f,TitleRise(order)*GetCameraBlend());
	float u = (mode == ViewMode::View3D) ? 1.0f : 0.0f;

	if (transitioning) {
		float p = std::min(1.0f, timer / transitionTime);
		bool opening = (targetMode == ViewMode::View3D);
		float q = Progress(p, opening ? order : 1.0f - order);
		u = opening ? BookUnfold::EaseOutBack(q) : 1.0f - BookUnfold::EaseFoldShut(q);
	}

	// 전환이 막히면 책 전체가 한꺼번에 튕긴다.
	if (bounceTimer > 0.0f) {
		float q = 1.0f - bounceTimer / bounceTime;
		float amount = bounceFrom3D ? -catchAmount : liftAmount;
		u += amount * BookUnfold::CatchAndReturn(q);
	}

	// 깊이 순서가 뒤집히지 않도록 눌림 배율을 양수로 제한한다.
	return std::max(mix(flatScale, 1.0f, u), 0.5f * flatScale);
}

// 물체마다 출발을 늦추되 마지막 물체도 전체 전환 시간 안에 도착하게 한다.
float ViewTransition::Progress(float p, float wait) const {
	float delay = spreadDelay * wait;
	return std::clamp((p - delay) / (1.0f - spreadDelay), 0.0f, 1.0f);
}

// 기준면을 플레이어의 z에 두어 펼치는 동안 발이 밀려나지 않게 한다.
// 별도 순서가 없으면 플레이어 x에서 물체의 x 범위까지 거리로 시작 시점을 정한다.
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

// 이 카메라에 펼침 효과가 없으면 단위 행렬을 쓴다.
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
	if (props.contains("bounceTime")) vt->bounceTime = props["bounceTime"];
	if (props.contains("liftAmount")) vt->liftAmount = props["liftAmount"];
	if (props.contains("catchAmount")) vt->catchAmount = props["catchAmount"];
	if (props.contains("liftPeek")) vt->liftPeek = props["liftPeek"];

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
