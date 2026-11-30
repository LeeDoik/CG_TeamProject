#include "WallFade.h"
#include "ViewTransition.h"
#include "MeshRenderer3D.h"
#include "BoxCollider.h"
#include "Transform.h"
#include "Object.h"
#include <algorithm>
#include <cmath>

namespace {
	// 선분 p0 → p1이 상자(lo ~ hi)를 지나는지 (슬랩 방법)
	//  선분 위의 점 = p0 + (p1 - p0)·t (t = 0 ~ 1). x·y·z 축마다 그 점이 상자 두께(lo ~ hi) 안에 있는 t 구간을 구하고,
	//  세 구간이 모두 겹치는 t가 있으면 선분이 상자 안을 지난다.
	bool SegmentHitsBox(vec3 p0, vec3 p1, vec3 lo, vec3 hi) {
		vec3 d = p1 - p0;
		float tEnter = 0.0f, tExit = 1.0f;
		for (int i = 0; i < 3; ++i) {
			if (std::abs(d[i]) < 1e-6f) {
				// 이 축과 나란한 선분: 두께 밖에 있으면 절대 안 지난다
				if (p0[i] < lo[i] || p0[i] > hi[i]) return false;
				continue;
			}
			float t0 = (lo[i] - p0[i]) / d[i];
			float t1 = (hi[i] - p0[i]) / d[i];
			if (t0 > t1) std::swap(t0, t1);
			tEnter = std::max(tEnter, t0);
			tExit = std::min(tExit, t1);
			if (tEnter > tExit) return false;
		}
		return true;
	}
}

void WallFade::Start() {
	view = gameObject->GetComponent<ViewTransition>();
	if (!view) cout << "[WallFade] " << gameObject->name << " 오브젝트에 ViewTransition이 없어 3D로 보고 검사합니다." << endl;
	if (!targetObj) cout << "[WallFade] target(플레이어)이 없어 벽을 흐리게 하지 않습니다." << endl;
}

void WallFade::Update(float deltaTime) {
	BoxCollider* body = targetObj ? targetObj->GetComponent<BoxCollider>() : nullptr;
	Transform* camTr = gameObject->GetComponent<Transform>();
	if (!body || !camTr) return;

	// 카메라가 얼마나 3D인지 (0 = 2D 정면, 1 = 3D). 2D(0)에서는 검사하지 않고 모두 돌아온다(알파도 1)
	float c = view ? view->GetCameraBlend() : 1.0f;

	// 선분의 한쪽 끝 = 카메라 자리, 다른 끝 = 플레이어 몸 다섯 점(충돌 상자 깊이 가운데 = 그림이 서 있는 면)
	//  가운데 세로줄의 발·가운데·머리 + 가운데 높이의 왼쪽·오른쪽 끝. 양 끝이 있어야 벽 옆면 뒤로 몸이 반쯤 들어갈 때부터 흐려진다
	//  ViewTransition이 같은 오브젝트에서 먼저 Update하므로 이번 프레임 카메라 자리다
	vec3 eye = camTr->worldPosition;
	vec3 lo = body->minPos, hi = body->maxPos;
	float cx = 0.5f * (lo.x + hi.x), cy = 0.5f * (lo.y + hi.y), cz = 0.5f * (lo.z + hi.z);
	const vec3 points[5] = {
		vec3(cx, lo.y + 0.1f, cz),
		vec3(cx, cy, cz),
		vec3(cx, hi.y - 0.1f, cz),
		vec3(lo.x, cy, cz),
		vec3(hi.x, cy, cz)
	};

	float step = (fadeTime > 0.0f) ? deltaTime / fadeTime : 1.0f;
	unordered_map<unsigned int, float> next;	// 이번 프레임에 남은 블록만 옮겨 담는다 (레벨이 바뀌어 지워진 블록 값은 버려진다)

	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!obj->isValid) continue;

		// 지형 블록만: 보이는 메시 + 막는 충돌 상자. 가시·책벌레·깃발·조각(트리거)과 플레이어(메시 없음)는 건드리지 않는다
		MeshRenderer3D* mr = obj->GetComponent<MeshRenderer3D>();
		if (!mr || !mr->isValid) continue;
		BoxCollider* box = obj->GetComponent<BoxCollider>();
		if (!box || box->isTrigger) continue;

		auto it = amount.find(obj->id);
		float a = (it != amount.end()) ? it->second : 0.0f;

		bool hides = false;
		if (c > 0.0f && box->maxPos.y > lo.y + floorSkip) {
			vec3 margin(a > 0.0f ? keepMargin : 0.0f);
			for (const vec3& p : points) {
				if (SegmentHitsBox(eye, p, box->minPos - margin, box->maxPos + margin)) { hides = true; break; }
			}
		}

		a = hides ? std::min(1.0f, a + step) : std::max(0.0f, a - step);
		if (a > 0.0f) next[obj->id] = a;
		mr->alpha = 1.0f - (1.0f - minAlpha) * a * c;
	}

	amount.swap(next);
}

Component* WallFade::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	WallFade* fade = obj->AddComponent<WallFade>();

	if (props.contains("target")) {
		string targetName = props["target"];
		auto it = spawnedObjects.find(targetName);
		if (it != spawnedObjects.end()) fade->targetObj = it->second;
		else cout << "[WallFade] target 오브젝트를 찾지 못했습니다: " << targetName << endl;
	}
	if (props.contains("minAlpha")) fade->minAlpha = props["minAlpha"];
	if (props.contains("fadeTime")) fade->fadeTime = props["fadeTime"];
	if (props.contains("keepMargin")) fade->keepMargin = props["keepMargin"];
	if (props.contains("floorSkip")) fade->floorSkip = props["floorSkip"];

	return fade;
}

REGISTER_COMPONENT(WallFade)
