#include "WallFade.h"
#include "ViewTransition.h"
#include "MeshRenderer3D.h"
#include "BoxCollider.h"
#include "Transform.h"
#include "Object.h"
#include <algorithm>
#include <cmath>

namespace {
	// 슬랩 검사에서 세 축의 진입·이탈 구간이 선분 안에서 겹치면 상자를 지난다.
	bool SegmentHitsBox(vec3 p0, vec3 p1, vec3 lo, vec3 hi) {
		vec3 d = p1 - p0;
		float tEnter = 0.0f, tExit = 1.0f;
		for (int i = 0; i < 3; ++i) {
			if (std::abs(d[i]) < 1e-6f) {
				// 이 축의 변위가 0이면 시작점이 슬랩 안에 있어야 한다.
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

	// 정면 2D에서는 블록을 불투명하게 둔다.
	float c = view ? view->GetCameraBlend() : 1.0f;

	// 카메라에서 발, 중심, 머리와 몸 양옆으로 선분을 쏴 반쯤 가린 벽도 찾는다.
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
	unordered_map<unsigned int, float> next;	// 현재 장에 남은 블록의 값만 이어받는다.

	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!obj->isValid) continue;

		// 메시와 고체 충돌 상자가 함께 있는 지형만 흐리게 한다.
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
