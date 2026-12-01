#include "BookStage.h"
#include "ArtAssets.h"
#include "LevelLoader.h"
#include "Object.h"
#include "Transform.h"
#include "Camera.h"
#include "Texture.h"
#include "BoxCollider.h"
#include "BookWorm.h"
#include "PlayerController.h"
#include "ViewTransition.h"
#include <gl/glm/gtc/type_ptr.hpp>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <map>

extern map<string, GLuint> shaders;

namespace {
	const float kPi = 3.14159265f;

	// ---------------- Sprite 셰이더 uniform 자리 (SpriteRenderer와 같은 셰이더) ----------------
	struct SpriteUniforms {
		GLuint program = 0;
		GLint model = -1, view = -1, proj = -1, flipX = -1, tint = -1, alphaCutoff = -1, depthScale = -1, spriteTex = -1;
		GLint uvScale = -1, uvOffset = -1, uvRect = -1, useRect = -1;
	};

	const SpriteUniforms* SpriteProgram() {
		static SpriteUniforms u;
		auto it = shaders.find("Sprite");
		if (it == shaders.end()) return nullptr;
		if (u.program != it->second) {
			GLuint p = it->second;
			u.program = p;
			u.model = glGetUniformLocation(p, "model");
			u.view = glGetUniformLocation(p, "view");
			u.proj = glGetUniformLocation(p, "proj");
			u.flipX = glGetUniformLocation(p, "flipX");
			u.tint = glGetUniformLocation(p, "tint");
			u.alphaCutoff = glGetUniformLocation(p, "alphaCutoff");
			u.depthScale = glGetUniformLocation(p, "depthScale");
			u.spriteTex = glGetUniformLocation(p, "spriteTex");
			u.uvScale = glGetUniformLocation(p, "uvScale");
			u.uvOffset = glGetUniformLocation(p, "uvOffset");
			u.uvRect = glGetUniformLocation(p, "uvRect");
			u.useRect = glGetUniformLocation(p, "useRect");
		}
		return &u;
	}

	// 카메라가 얼마나 3D인지 (0 = 2D 정면 직교, 1 = 3D). BackdropLayer·SpriteRenderer와 같은 값
	float CameraBlend(Camera* cam) {
		ViewTransition* view = cam->gameObject->GetComponent<ViewTransition>();
		if (view) return view->GetCameraBlend();
		return cam->isOrthographic ? 0.0f : 1.0f;
	}

	GLuint TexId(Texture* t) { return t ? t->id : 0; }

	// 그림자 그림이 없을 때 쓰는 부드러운 타원 (가운데 진하고 가장자리로 갈수록 투명). 한 번만 만든다
	GLuint FallbackBlob() {
		static GLuint id = 0;
		if (id != 0) return id;
		const int W = 64, H = 64;
		vector<unsigned char> px(W * H * 4);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				// shadow_blob.png와 비슷하게: 보이는 타원이 가로 67%, 세로 22%
				float dx = ((x + 0.5f) / W * 2.0f - 1.0f) / 0.67f, dy = ((y + 0.5f) / H * 2.0f - 1.0f) / 0.22f;
				float r = std::sqrt(dx * dx + dy * dy);
				float a = std::clamp(1.0f - r, 0.0f, 1.0f);
				unsigned char* p = &px[(y * W + x) * 4];
				p[0] = p[1] = p[2] = 40;
				p[3] = static_cast<unsigned char>(0.45f * 255.0f * a * a * (3.0f - 2.0f * a));	// 가운데 알파 0.45 (그림과 같게)
			}
		}
		glGenTextures(1, &id);
		glBindTexture(GL_TEXTURE_2D, id);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);
		return id;
	}

	// ---------------- 정해진 무작위 (레벨 이름이 씨앗) ----------------
	uint64_t Fnv1a(const string& s) {
		uint64_t h = 1469598103934665603ull;
		for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
		return h;
	}

	// SplitMix64: 씨앗 하나로 같은 수열을 낸다(컴파일러·표준 라이브러리와 상관없이 같다)
	struct Rng {
		uint64_t state;
		uint64_t Next() {
			uint64_t z = (state += 0x9E3779B97F4A7C15ull);
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
			return z ^ (z >> 31);
		}
		float Unit() { return static_cast<float>(Next() >> 40) / static_cast<float>(1u << 24); }	// 0 이상 1 미만
		float Range(float a, float b) { return a + (b - a) * Unit(); }
		int Pick(const float* weights, int n) {
			float sum = 0.0f;
			for (int i = 0; i < n; ++i) sum += weights[i];
			float r = Unit() * sum;
			for (int i = 0; i < n; ++i) {
				if (r < weights[i]) return i;
				r -= weights[i];
			}
			return n - 1;
		}
	};

	struct Box { vec3 lo, hi; };
	bool Overlap(const Box& a, const Box& b) {
		return a.lo.x < b.hi.x && a.hi.x > b.lo.x && a.lo.y < b.hi.y && a.hi.y > b.lo.y && a.lo.z < b.hi.z && a.hi.z > b.lo.z;
	}
	Box CenterBox(vec3 c, vec3 size) { return { c - 0.5f * size, c + 0.5f * size }; }
}

// ======================================================================
//  PaperBatch
// ======================================================================

PaperBatch::~PaperBatch() {
	if (vbo != 0) glDeleteBuffers(1, &vbo);
	if (vao != 0) glDeleteVertexArrays(1, &vao);
}

int PaperBatch::AddGroup(GLuint texture, vec4 tint, float alphaCutoff, bool depthWrite, bool overlay) {
	Group g;
	g.texture = texture;
	g.tint = tint;
	g.alphaCutoff = alphaCutoff;
	g.depthWrite = depthWrite;
	g.overlay = overlay;
	groups.push_back(std::move(g));
	return static_cast<int>(groups.size()) - 1;
}

void PaperBatch::Quad(int group, vec3 a, vec3 b, vec3 c, vec3 d, vec2 ua, vec2 ub, vec2 uc, vec2 ud) {
	if (group < 0 || group >= static_cast<int>(groups.size())) return;
	vector<Vertex>& v = groups[group].vertices;
	v.push_back({ a, ua }); v.push_back({ b, ub }); v.push_back({ c, uc });
	v.push_back({ a, ua }); v.push_back({ c, uc }); v.push_back({ d, ud });
}

void PaperBatch::ClearVertices() {
	for (Group& g : groups) g.vertices.clear();
}

size_t PaperBatch::QuadCount() const {
	size_t n = 0;
	for (const Group& g : groups) n += g.vertices.size() / 6;
	return n;
}

void PaperBatch::Upload(bool everyFrame) {
	vector<Vertex> all;
	for (Group& g : groups) {
		g.first = static_cast<GLint>(all.size());
		g.count = static_cast<GLsizei>(g.vertices.size());
		all.insert(all.end(), g.vertices.begin(), g.vertices.end());
	}
	uploaded = all.size();

	if (vao == 0) {
		glGenVertexArrays(1, &vao);
		glGenBuffers(1, &vbo);
		glBindVertexArray(vao);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		// SpriteRenderer 사각형과 같은 형식: 위치(속성 0), UV(속성 1)
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
		glEnableVertexAttribArray(1);
		glBindVertexArray(0);
	}
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, all.size() * sizeof(Vertex), all.empty() ? nullptr : all.data(), everyFrame ? GL_STREAM_DRAW : GL_STATIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void PaperBatch::Draw(Camera* camera, const mat4& model) {
	if (!camera || uploaded == 0 || vao == 0) return;
	const SpriteUniforms* u = SpriteProgram();
	if (!u) return;

	glUseProgram(u->program);
	if (u->model != -1) glUniformMatrix4fv(u->model, 1, GL_FALSE, value_ptr(model));
	if (u->view != -1) glUniformMatrix4fv(u->view, 1, GL_FALSE, value_ptr(camera->GetViewMatrix()));
	if (u->proj != -1) glUniformMatrix4fv(u->proj, 1, GL_FALSE, value_ptr(camera->GetProjectionMatrix()));
	if (u->flipX != -1) glUniform1i(u->flipX, 0);
	if (u->depthScale != -1) glUniform1f(u->depthScale, 1.0f);	// 깊이 당기기 없음: 실제 깊이(책 펼침 눌림만)
	if (u->spriteTex != -1) glUniform1i(u->spriteTex, 0);
	if (u->uvScale != -1) glUniform2f(u->uvScale, 1.0f, 1.0f);
	if (u->uvOffset != -1) glUniform2f(u->uvOffset, 0.0f, 0.0f);
	if (u->uvRect != -1) glUniform4f(u->uvRect, 0.0f, 0.0f, 1.0f, 1.0f);
	if (u->useRect != -1) glUniform1i(u->useRect, 0);

	GLboolean cullWasOn = glIsEnabled(GL_CULL_FACE);
	GLboolean blendWasOn = glIsEnabled(GL_BLEND);
	glDisable(GL_CULL_FACE);	// 종이 한 장이라 앞뒤 모두 그린다
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	glActiveTexture(GL_TEXTURE0);
	glBindVertexArray(vao);

	for (const Group& g : groups) {
		if (g.count <= 0 || g.texture == 0) continue;
		if (u->tint != -1) glUniform4fv(u->tint, 1, value_ptr(g.tint));
		if (u->alphaCutoff != -1) glUniform1f(u->alphaCutoff, g.alphaCutoff);
		glBindTexture(GL_TEXTURE_2D, g.texture);
		glDepthMask(g.depthWrite ? GL_TRUE : GL_FALSE);
		if (g.overlay) {
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(-1.0f, -2.0f);
		}
		glDrawArrays(GL_TRIANGLES, g.first, g.count);
		if (g.overlay) glDisable(GL_POLYGON_OFFSET_FILL);
	}

	glBindVertexArray(0);
	glDepthMask(GL_TRUE);
	glBindTexture(GL_TEXTURE_2D, 0);
	if (cullWasOn) glEnable(GL_CULL_FACE);
	if (!blendWasOn) glDisable(GL_BLEND);
}

// ======================================================================
//  1. BookBase
// ======================================================================

void BookBase::Build(const LevelData& level) {
	built = false;
	batch.groups.clear();
	holes.clear();
	profile.clear();
	if (level.blocks.empty()) return;

	// ---- 무대 범위: 블록·움직이는 발판(움직이는 범위까지)·가시 ----
	vec3 lo(1e9f), hi(-1e9f);
	auto extend = [&](vec3 a, vec3 b) { lo = min(lo, a); hi = max(hi, b); };
	for (const LevelBox& b : level.blocks) extend(b.center - 0.5f * b.size, b.center + 0.5f * b.size);
	for (const LevelBox& s : level.spikes) extend(s.center - 0.5f * s.size, s.center + 0.5f * s.size);
	for (const LevelMover& m : level.movers) {
		vec3 amp = abs(m.amplitude);
		extend(m.center - 0.5f * m.size - amp, m.center + 0.5f * m.size + amp);
	}
	stageLeft = lo.x; stageRight = hi.x;
	stageBack = lo.z; stageFront = hi.z;

	// ---- 종이 면 높이: 바닥 발판(높이 2칸 이하) 아랫면 중 가장 넓게 깔린 높이 ----
	//  기둥·벽(키 큰 블록)은 아랫면이 제각각이라 빼고 센다. 바닥 발판이 없으면 가장 낮은 윗면보다 1칸 아래
	map<long, float> area;
	float minTop = 1e9f;
	for (const LevelBox& b : level.blocks) {
		minTop = std::min(minTop, b.center.y + 0.5f * b.size.y);
		if (b.size.y > 2.0f + 1e-3f) continue;
		area[std::lround((b.center.y - 0.5f * b.size.y) * 100.0f)] += b.size.x * b.size.z;
	}
	if (area.empty()) pageTop = minTop - 1.0f;
	else {
		auto best = std::max_element(area.begin(), area.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
		pageTop = best->first / 100.0f;
	}

	x0 = stageLeft - margin;
	x1 = stageRight + margin;
	flatEnd = stageFront + flatFront;
	frontZ = flatEnd + curveDepth;
	pageBottom = pageTop - curveDrop - pageThickness;
	coverBottom = pageBottom - coverThickness;

	// ---- 종이 면 단면 (z, y): 뒤 끝 → 평평한 끝 → 사분 타원으로 둥글게 내려가 앞 끝(아래로 수직) ----
	profile.push_back(vec2(backZ, pageTop));
	profile.push_back(vec2(flatEnd, pageTop));
	const int curveSteps = 8;
	for (int i = 1; i <= curveSteps; ++i) {
		float a = 0.5f * kPi * i / curveSteps;
		profile.push_back(vec2(flatEnd + curveDepth * std::sin(a), pageTop - curveDrop * (1.0f - std::cos(a))));
	}
	vector<float> arc(profile.size(), 0.0f);	// 단면을 따라 잰 길이 (종이 그림 세로 좌표)
	for (size_t i = 1; i < profile.size(); ++i) arc[i] = arc[i - 1] + length(profile[i] - profile[i - 1]);

	// ---- 파낸 곳(구멍) 1: 윗면이 종이 면 높이 이하인 블록(낮은 바닥, 스테이지 2 가시 구덩이)이 있는 x 구간 ----
	//  그 블록 뒤 0.5칸부터 책 앞 끝까지(앞 가장자리도 끊는다), 그 블록 아랫면(표지 위까지만) 높이로 판다
	vector<Hole> lows;
	for (const LevelBox& b : level.blocks) {
		float top = b.center.y + 0.5f * b.size.y;
		if (top > pageTop + 0.01f) continue;
		Hole r;
		r.xMin = std::max(b.center.x - 0.5f * b.size.x - holeSkin, x0 + 1.0f);
		r.xMax = std::min(b.center.x + 0.5f * b.size.x + holeSkin, x1 - 1.0f);
		r.floorY = std::max(b.center.y - 0.5f * b.size.y, pageBottom);
		r.backZ = std::clamp(b.center.z - 0.5f * b.size.z - 0.5f, backZ, flatEnd);
		r.frontZ = frontZ;
		r.throughFront = true;
		if (r.xMax > r.xMin) lows.push_back(r);
	}
	std::sort(lows.begin(), lows.end(), [](const Hole& a, const Hole& b) { return a.xMin < b.xMin; });
	for (const Hole& r : lows) {
		if (!holes.empty() && r.xMin <= holes.back().xMax) {
			Hole& m = holes.back();
			m.xMax = std::max(m.xMax, r.xMax);
			m.floorY = std::min(m.floorY, r.floorY);
			m.backZ = std::min(m.backZ, r.backZ);
		}
		else holes.push_back(r);
	}

	// ---- 파낸 곳(구멍) 2: 구덩이 = 종이 면 높이에 블록이 없는 x 구간 (떨어지면 killY까지 떨어지는 곳) ----
	//  종이 면 높이에 닿는 블록(아랫면이 종이 면 + 0.5칸 이하: 바닥 발판·기둥·낮은 바닥)이 하나도 없는 x 구간이다.
	//  선반처럼 떠 있는 블록 아래도 구덩이다(레벨 주석 "선반 아래는 구덩이"). killY가 없는 레벨은 떨어져도 죽지 않으므로 파지 않는다.
	//  무대 뒤 끝 0.5칸 뒤부터 무대 앞 끝 0.2칸 앞까지 책장·표지를 뚫어 책상까지 판다(바닥은 어둡게).
	//  책 앞 가장자리(둥근 종이·책장 단면·표지)는 남긴다 → 2D(정면)에서는 앞 가장자리가 구멍을 가려 화면 아래 띠가 끊기지 않는다
	if (level.hasKillY) {
		vector<pair<float, float>> ground;
		for (const LevelBox& b : level.blocks) {
			if (b.center.y - 0.5f * b.size.y > pageTop + 0.5f) continue;
			ground.push_back({ b.center.x - 0.5f * b.size.x, b.center.x + 0.5f * b.size.x });
		}
		std::sort(ground.begin(), ground.end());
		vector<pair<float, float>> covered;
		for (auto& g : ground) {
			if (!covered.empty() && g.first <= covered.back().second + 1e-3f) covered.back().second = std::max(covered.back().second, g.second);
			else covered.push_back(g);
		}
		for (size_t i = 0; i + 1 < covered.size(); ++i) {
			float a = covered[i].second, b = covered[i + 1].first;
			if (b - a < 0.3f) continue;
			Hole p;
			p.xMin = a - holeSkin;
			p.xMax = b + holeSkin;
			p.floorY = std::clamp(level.killY, coverBottom, pageTop - 0.5f);
			p.backZ = std::max(backZ + 0.5f, stageBack - 0.5f);
			p.frontZ = std::min(flatEnd - 0.3f, stageFront + 0.2f);
			p.throughFront = false;
			holes.push_back(p);
		}
	}
	// x 순서로 놓고, 맞닿은 두 구멍(얇게 넓힌 만큼 겹친다)은 가운데에서 나눈다
	std::sort(holes.begin(), holes.end(), [](const Hole& a, const Hole& b) { return a.xMin < b.xMin; });
	for (size_t i = 0; i + 1 < holes.size(); ++i) {
		if (holes[i + 1].xMin < holes[i].xMax) {
			float m = 0.5f * (holes[i + 1].xMin + holes[i].xMax);
			holes[i].xMax = holes[i + 1].xMin = m;
		}
	}

	// ---- 그림 ----
	//  그림이 아직 없으면 기존 타일 그림을 색만 바꿔 쓴다(ArtAssets::BookTexture). 조명 대신 면마다 밝기(tint)를 조금씩 달리해 입체를 낸다
	Texture* pageTex = nullptr; vec4 pageTint;
	Texture* edgeTex = nullptr; vec4 edgeTint;
	Texture* coverTex = nullptr; vec4 coverTint;
	Texture* tableTex = nullptr; vec4 tableTint;
	ArtAssets::BookTexture("page", pageTex, pageTint);
	ArtAssets::BookTexture("page_edge", edgeTex, edgeTint);
	ArtAssets::BookTexture("cover_edge", coverTex, coverTint);
	ArtAssets::BookTexture("table", tableTex, tableTint);
	Texture* stitchTex = ArtAssets::BookStitch();
	if (!pageTex || !edgeTex || !coverTex) return;

	// theme 빛: 종이·책장·책상은 그림 색 그대로면 밤하늘 아래에서 낮처럼 밝아 보여 조금 푸르고 어둡게, 노을은 조금 따뜻하게
	vec3 themeLight(1.0f);
	if (level.theme == "night") themeLight = vec3(0.84f, 0.86f, 0.96f);
	else if (level.theme == "sunset") themeLight = vec3(1.0f, 0.93f, 0.88f);
	pageTint *= vec4(themeLight, 1.0f);
	edgeTint *= vec4(themeLight, 1.0f);
	tableTint *= vec4(themeLight, 1.0f);

	auto shade = [](vec4 c, float k) { return vec4(vec3(c) * k, c.a); };
	const int gTop = batch.AddGroup(TexId(pageTex), pageTint, 0.0f, true);
	const int gCurve = batch.AddGroup(TexId(pageTex), shade(pageTint, 0.96f), 0.0f, true);
	const int gEdge = batch.AddGroup(TexId(edgeTex), shade(edgeTint, 0.94f), 0.0f, true);
	const int gCap = batch.AddGroup(TexId(edgeTex), shade(edgeTint, 0.84f), 0.0f, true);
	const int gHoleFloor = batch.AddGroup(TexId(pageTex), shade(pageTint, 0.80f), 0.0f, true);
	const int gHoleWall = batch.AddGroup(TexId(edgeTex), shade(edgeTint, 0.70f), 0.0f, true);
	// 구덩이: 벽은 낮은 바닥보다 어둡게, 바닥(책상 높이)은 아주 어둡게 해서 깊어 보이게. 바닥은 책상 윗면과 같은 높이라 overlay(깊이를 조금 당김)
	const int gPitWall = batch.AddGroup(TexId(edgeTex), shade(edgeTint, 0.58f), 0.0f, true);
	const int gPitCover = batch.AddGroup(TexId(coverTex), shade(coverTint, 0.55f), 0.0f, true);
	const int gPitFloor = tableTex ? batch.AddGroup(TexId(tableTex), shade(tableTint, 0.40f), 0.0f, true, true)
		: batch.AddGroup(TexId(coverTex), shade(coverTint, 0.40f), 0.0f, true, true);
	const int gCoverTop = batch.AddGroup(TexId(coverTex), coverTint, 0.0f, true);
	const int gCoverFront = batch.AddGroup(TexId(coverTex), shade(coverTint, 0.92f), 0.0f, true);
	const int gCoverSide = batch.AddGroup(TexId(coverTex), shade(coverTint, 0.80f), 0.0f, true);
	const int gTableTop = tableTex ? batch.AddGroup(TexId(tableTex), tableTint, 0.0f, true) : -1;
	const int gTableFront = tableTex ? batch.AddGroup(TexId(tableTex), shade(tableTint, 0.80f), 0.0f, true) : -1;
	const int gStitch = stitchTex ? batch.AddGroup(TexId(stitchTex), vec4(1.0f), 0.05f, false, true) : -1;

	const float yEdgeTop = profile.back().y;	// 둥근 가장자리 끝 = 책장 단면 윗변
	const float T = pageTile;

	// 종이 면(평평한 곳 + 둥근 곳) 한 x 구간을 단면의 z가 zLo ~ zHi인 부분만 그린다(구멍 앞뒤에서 자른다)
	auto pageSurface = [&](float a, float b, float zLo, float zHi) {
		for (size_t k = 0; k + 1 < profile.size(); ++k) {
			vec2 p = profile[k], q = profile[k + 1];
			float sp = arc[k], sq = arc[k + 1];
			if (q.x <= zLo || p.x >= zHi) continue;
			if (p.x < zLo) { float t = (zLo - p.x) / (q.x - p.x); p = mix(p, q, t); sp = mix(sp, sq, t); }
			if (q.x > zHi) { float t = (zHi - p.x) / (q.x - p.x); q = mix(p, q, t); sq = mix(sp, sq, t); }
			int g = (k == 0) ? gTop : gCurve;
			batch.Quad(g, vec3(a, p.y, p.x), vec3(b, p.y, p.x), vec3(b, q.y, q.x), vec3(a, q.y, q.x),
				vec2(a / T, sp / T), vec2(b / T, sp / T), vec2(b / T, sq / T), vec2(a / T, sq / T));
		}
	};
	// 수직 면 (z 고정) x a~b, y lo~hi. 단면 그림은 가로로 되풀이, 세로는 면 높이에 한 장
	auto frontFace = [&](int g, float z, float a, float b, float ylo, float yhi, float tile) {
		if (yhi <= ylo + 1e-4f || b <= a) return;
		batch.Quad(g, vec3(a, ylo, z), vec3(b, ylo, z), vec3(b, yhi, z), vec3(a, yhi, z),
			vec2(a / tile, 0.0f), vec2(b / tile, 0.0f), vec2(b / tile, 1.0f), vec2(a / tile, 1.0f));
	};
	// 옆면 (x 고정): 위 끝은 단면을 따라, 아래 끝은 yFloor. 단면의 z가 zFrom ~ zTo인 부분만
	auto sideWall = [&](int g, float x, float yFloor, float zFrom, float zTo) {
		float hTotal = pageTop - yFloor;
		for (size_t k = 0; k + 1 < profile.size(); ++k) {
			vec2 p = profile[k], q = profile[k + 1];
			if (q.x <= zFrom || p.x >= zTo) continue;
			if (p.x < zFrom) p = mix(p, q, (zFrom - p.x) / (q.x - p.x));
			if (q.x > zTo) q = mix(p, q, (zTo - p.x) / (q.x - p.x));
			batch.Quad(g, vec3(x, yFloor, p.x), vec3(x, yFloor, q.x), vec3(x, q.y, q.x), vec3(x, p.y, p.x),
				vec2(p.x / edgeTile, 0.0f), vec2(q.x / edgeTile, 0.0f),
				vec2(q.x / edgeTile, (q.y - yFloor) / hTotal), vec2(p.x / edgeTile, (p.y - yFloor) / hTotal));
		}
	};

	// 구멍 벽: 책장 높이(표지 윗면 위)는 책장 단면, 그 아래(구덩이가 표지를 뚫은 곳)는 표지 단면. 구덩이 벽은 낮은 바닥 벽보다 어둡다
	auto wallGroup = [&](const Hole& h) { return h.throughFront ? gHoleWall : gPitWall; };
	auto zFrontOf = [&](const Hole& h) { return h.throughFront ? frontZ : h.frontZ; };
	// 앞뒤 벽 (z 고정) y lo ~ hi
	auto holeWallZ = [&](const Hole& h, float z, float ylo, float yhi) {
		frontFace(wallGroup(h), z, h.xMin, h.xMax, std::max(ylo, pageBottom), yhi, edgeTile);
		frontFace(gPitCover, z, h.xMin, h.xMax, ylo, std::min(yhi, pageBottom), coverTile);
	};
	// 옆벽 (x 고정) z zFrom ~ zTo, 바닥 yFloor에서 종이 면(단면)까지
	auto holeWallX = [&](const Hole& h, float x, float zFrom, float zTo) {
		if (zTo <= zFrom + 1e-4f) return;
		sideWall(wallGroup(h), x, std::max(h.floorY, pageBottom), zFrom, zTo);
		if (h.floorY < pageBottom) {
			batch.Quad(gPitCover, vec3(x, h.floorY, zFrom), vec3(x, h.floorY, zTo), vec3(x, pageBottom, zTo), vec3(x, pageBottom, zFrom),
				vec2(zFrom / coverTile, 0.0f), vec2(zTo / coverTile, 0.0f), vec2(zTo / coverTile, 1.0f), vec2(zFrom / coverTile, 1.0f));
		}
	};
	// 옆벽: 이웃이 막힌 종이면 구멍 깊이 전체. 이웃도 구멍이면 겹치지 않는 z 구간만 전체, 겹치는 구간은 이웃 바닥이 더 높을 때 그 턱만
	auto holeSide = [&](const Hole& h, float x, const Hole* n) {
		float zb = h.backZ, zf = zFrontOf(h);
		if (!n) { holeWallX(h, x, zb, zf); return; }
		float ob = std::max(zb, n->backZ), of = std::min(zf, zFrontOf(*n));
		if (of <= ob) { holeWallX(h, x, zb, zf); return; }
		holeWallX(h, x, zb, ob);
		holeWallX(h, x, of, zf);
		if (n->floorY > h.floorY + 1e-4f) {
			float y0 = h.floorY, y1 = n->floorY;
			auto piece = [&](int g, float ylo, float yhi, float tile) {
				if (yhi <= ylo + 1e-4f) return;
				batch.Quad(g, vec3(x, ylo, ob), vec3(x, ylo, of), vec3(x, yhi, of), vec3(x, yhi, ob),
					vec2(ob / tile, 0.0f), vec2(of / tile, 0.0f), vec2(of / tile, 1.0f), vec2(ob / tile, 1.0f));
			};
			piece(wallGroup(h), std::max(y0, pageBottom), y1, edgeTile);
			piece(gPitCover, y0, std::min(y1, pageBottom), coverTile);
		}
	};

	// x 구간: 보통 구간과 구멍 구간이 번갈아 온다
	auto normalSpan = [&](float a, float b) {
		if (b <= a) return;
		pageSurface(a, b, -1e9f, 1e9f);
		frontFace(gEdge, frontZ, a, b, pageBottom, yEdgeTop, edgeTile);
	};
	auto holeSpan = [&](const Hole& h, const Hole* left, const Hole* right) {
		float zf = zFrontOf(h);
		// 남은 종이 면: 구멍 뒤, (구덩이면) 구멍 앞 가장자리
		pageSurface(h.xMin, h.xMax, -1e9f, h.backZ);
		if (!h.throughFront) pageSurface(h.xMin, h.xMax, h.frontZ, 1e9f);
		// 책 앞면(책장 단면): 낮은 바닥은 그 바닥 아래만, 구덩이는 그대로
		frontFace(gEdge, frontZ, h.xMin, h.xMax, pageBottom, h.throughFront ? h.floorY : yEdgeTop, edgeTile);
		// 바닥: 낮은 바닥은 종이, 구덩이는 어두운 책상(책상 윗면과 같은 높이라 overlay로 그린다)
		int gFloor = h.throughFront ? gHoleFloor : gPitFloor;
		batch.Quad(gFloor, vec3(h.xMin, h.floorY, h.backZ), vec3(h.xMax, h.floorY, h.backZ), vec3(h.xMax, h.floorY, zf), vec3(h.xMin, h.floorY, zf),
			vec2(h.xMin / T, h.backZ / T), vec2(h.xMax / T, h.backZ / T), vec2(h.xMax / T, zf / T), vec2(h.xMin / T, zf / T));
		// 뒷벽, (구덩이면) 앞벽, 양 옆벽
		holeWallZ(h, h.backZ, h.floorY, pageTop);
		if (!h.throughFront) holeWallZ(h, h.frontZ, h.floorY, pageTop);
		holeSide(h, h.xMin, left);
		holeSide(h, h.xMax, right);
	};
	float cur = x0;
	for (size_t i = 0; i < holes.size(); ++i) {
		const Hole& h = holes[i];
		normalSpan(cur, h.xMin);
		const Hole* left = (i > 0 && std::abs(holes[i - 1].xMax - h.xMin) < 1e-4f) ? &holes[i - 1] : nullptr;
		const Hole* right = (i + 1 < holes.size() && std::abs(holes[i + 1].xMin - h.xMax) < 1e-4f) ? &holes[i + 1] : nullptr;
		holeSpan(h, left, right);
		cur = h.xMax;
	}
	normalSpan(cur, x1);

	// 책 양 끝 (책장 단면)
	sideWall(gCap, x0, pageBottom, backZ, frontZ);
	sideWall(gCap, x1, pageBottom, backZ, frontZ);

	// 표지: 책장보다 coverLip만큼 넓은 판. 윗면 테두리(앞·양옆), 앞면, 양 옆면
	const float cx0 = x0 - coverLip, cx1 = x1 + coverLip, cz1 = frontZ + coverLip;
	auto coverTop = [&](float a, float b, float za, float zb) {
		batch.Quad(gCoverTop, vec3(a, pageBottom, za), vec3(b, pageBottom, za), vec3(b, pageBottom, zb), vec3(a, pageBottom, zb),
			vec2(a / coverTile, 0.80f), vec2(b / coverTile, 0.80f), vec2(b / coverTile, 0.95f), vec2(a / coverTile, 0.95f));
	};
	coverTop(cx0, cx1, frontZ, cz1);
	coverTop(cx0, x0, backZ, frontZ);
	coverTop(x1, cx1, backZ, frontZ);
	frontFace(gCoverFront, cz1, cx0, cx1, coverBottom, pageBottom, coverTile);
	for (float x : { cx0, cx1 }) {
		batch.Quad(gCoverSide, vec3(x, coverBottom, backZ), vec3(x, coverBottom, cz1), vec3(x, pageBottom, cz1), vec3(x, pageBottom, backZ),
			vec2(backZ / coverTile, 0.0f), vec2(cz1 / coverTile, 0.0f), vec2(cz1 / coverTile, 1.0f), vec2(backZ / coverTile, 1.0f));
	}

	// 책상: 표지 아랫면 높이의 넓은 면 + 앞면. 뒤로는 가까운 배경판(backZ)까지만 깐다
	//  (배경판은 깊이를 쓰지 않아서, 더 뒤까지 깔면 배경판 앞에 있어야 할 그림을 책상이 덮는다)
	if (gTableTop >= 0) {
		const float tx0 = x0 - 80.0f, tx1 = x1 + 80.0f, tz1 = cz1 + 30.0f, tt = 3.0f;
		batch.Quad(gTableTop, vec3(tx0, coverBottom, backZ), vec3(tx1, coverBottom, backZ), vec3(tx1, coverBottom, tz1), vec3(tx0, coverBottom, tz1),
			vec2(tx0 / tt, backZ / tt), vec2(tx1 / tt, backZ / tt), vec2(tx1 / tt, tz1 / tt), vec2(tx0 / tt, tz1 / tt));
		const float yLow = coverBottom - 60.0f;
		batch.Quad(gTableFront, vec3(tx0, yLow, tz1), vec3(tx1, yLow, tz1), vec3(tx1, coverBottom, tz1), vec3(tx0, coverBottom, tz1),
			vec2(tx0 / tt, yLow / tt), vec2(tx1 / tt, yLow / tt), vec2(tx1 / tt, coverBottom / tt), vec2(tx0 / tt, coverBottom / tt));
	}

	// 실밥(점선): 둥근 가장자리를 따라 stitchDrop 높이에. 앞 끝까지 판 낮은 바닥은 끊는다. 면 위에 얹어 그린다(overlay)
	if (gStitch >= 0) {
		float c = std::clamp(1.0f - stitchDrop, 0.0f, 1.0f);
		float a = std::acos(c);
		float da = 0.5f * stitchWidth / std::max(curveDepth, curveDrop);
		auto at = [&](float ang) { return vec2(flatEnd + curveDepth * std::sin(ang), pageTop - curveDrop * (1.0f - std::cos(ang))); };
		vec2 p = at(a - da), q = at(a + da);
		float sx = x0 + 1.0f;
		auto strip = [&](float a0, float b0) {
			if (b0 - a0 < 0.3f) return;
			batch.Quad(gStitch, vec3(a0, q.y, q.x), vec3(b0, q.y, q.x), vec3(b0, p.y, p.x), vec3(a0, p.y, p.x),
				vec2(a0 / stitchTile, 0.0f), vec2(b0 / stitchTile, 0.0f), vec2(b0 / stitchTile, 1.0f), vec2(a0 / stitchTile, 1.0f));
		};
		for (const Hole& r : holes) {
			if (!r.throughFront) continue;	// 구덩이는 앞 가장자리를 남기므로 실밥도 이어진다
			strip(sx, r.xMin - 0.3f);
			sx = r.xMax + 0.3f;
		}
		strip(sx, x1 - 1.0f);
	}

	batch.Upload(false);
	built = true;
}

float BookBase::PageHeightAt(float x, float z, bool& inside) const {
	inside = built && x >= x0 && x <= x1 && z >= backZ && z <= frontZ;
	if (!inside) return -1e9f;
	for (const Hole& r : holes) {
		if (x >= r.xMin && x <= r.xMax && z >= r.backZ && z <= r.frontZ) return r.floorY;
	}
	for (size_t k = 0; k + 1 < profile.size(); ++k) {
		vec2 p = profile[k], q = profile[k + 1];
		if (z <= q.x) return (q.x > p.x) ? mix(p.y, q.y, (z - p.x) / (q.x - p.x)) : q.y;
	}
	return profile.back().y;
}

void BookBase::Render(Camera* activeCamera) {
	if (!built || !activeCamera) return;
	// 책 펼침: Level의 UnfoldLayer(order 0)를 따른다 → 가장 먼저 펴지고 가장 늦게 접힌다. 2D에서는 블록과 같이 납작하다
	mat4 unfold = ViewTransition::UnfoldMatrixFor(activeCamera, gameObject, x0, x1);
	batch.Draw(activeCamera, unfold);
}

// ======================================================================
//  2. FootShadow
// ======================================================================

void FootShadow::Render(Camera* activeCamera) {
	if (!activeCamera || !book) return;
	float c = CameraBlend(activeCamera);
	if (c <= 0.001f) return;	// 2D에서는 그리지 않는다

	if (!player) {
		for (auto& obj : gameObject->ctx.Hierarchy) {
			if (PlayerController* pc = obj->GetComponent<PlayerController>()) { player = pc; break; }
		}
	}

	struct Caster { vec3 foot; vec2 half; float size; Object* obj; };
	vector<Caster> casters;
	vector<Box> solids;
	if (player && player->gameObject->isValid) casters.push_back({ player->GetFootPosition(), vec2(0.35f, 0.25f), playerSize, player->gameObject });

	LevelInfo* info = gameObject->GetComponent<LevelInfo>();
	if (info) {
		for (Object* o : info->objects) {
			if (!o->isValid) continue;
			BoxCollider* box = o->GetComponent<BoxCollider>();
			if (!box) continue;
			if (box->isTrigger) {
				BookWorm* worm = o->GetComponent<BookWorm>();
				if (worm && worm->IsAlive()) {
					vec3 foot((box->minPos.x + box->maxPos.x) * 0.5f, box->minPos.y, (box->minPos.z + box->maxPos.z) * 0.5f);
					casters.push_back({ foot, vec2(0.3f, 0.2f), wormSize, o });
				}
				continue;
			}
			solids.push_back({ box->minPos, box->maxPos });	// 블록·움직이는 발판 (막는 충돌 상자)
		}
	}

	GLuint tex = TexId(ArtAssets::ShadowTexture());
	if (tex == 0) tex = FallbackBlob();

	batch.groups.clear();
	for (const Caster& cs : casters) {
		// 발 아래 가장 높은 바닥: 발바닥(충돌 상자 바닥)과 겹치는 블록 윗면 중 발 높이 이하
		vec3 f = cs.foot;
		float floorY = -1e9f;
		vec4 rect(0.0f);	// 바닥 윗면 범위 (xMin, zMin, xMax, zMax)
		for (const Box& s : solids) {
			if (s.hi.y > f.y + 0.05f || s.hi.y <= floorY) continue;
			if (f.x + cs.half.x <= s.lo.x || f.x - cs.half.x >= s.hi.x || f.z + cs.half.y <= s.lo.z || f.z - cs.half.y >= s.hi.z) continue;
			floorY = s.hi.y;
			rect = vec4(s.lo.x, s.lo.z, s.hi.x, s.hi.z);
		}
		bool inside = false;
		float pageY = book->PageHeightAt(f.x, f.z, inside);
		if (inside && pageY > floorY && pageY <= f.y + 0.05f) {
			floorY = pageY;
			rect = vec4(book->BookLeft(), -1e9f, book->BookRight(), 1e9f);
			for (const BookBase::Hole& r : book->Holes()) {
				if (f.x >= r.xMin && f.x <= r.xMax && f.z >= r.backZ && f.z <= r.frontZ) rect = vec4(r.xMin, r.backZ, r.xMax, r.frontZ);
			}
		}
		if (floorY < -1e8f) continue;

		float t = std::clamp((f.y - floorY) / fadeHeight, 0.0f, 1.0f);
		float alpha = maxAlpha * (1.0f - t) * c;
		if (alpha < 0.005f) continue;
		float size = cs.size * mix(1.0f, farScale, t);
		float hx = 0.5f * size, hz = 0.5f * size * depthRatio;	// 바닥에 눕힌 그림 (x 가로, z 앞뒤)

		// 바닥 윗면 밖으로 나가는 부분은 잘라 낸다(UV도 같이)
		float ax = std::max(f.x - hx, rect.x), bx = std::min(f.x + hx, rect.z);
		float az = std::max(f.z - hz, rect.y), bz = std::min(f.z + hz, rect.w);
		if (ax >= bx || az >= bz) continue;
		auto uv = [&](float x, float z) { return vec2((x - (f.x - hx)) / (2.0f * hx), (z - (f.z - hz)) / (2.0f * hz)); };

		// 책 펼침: 그 물체(플레이어·책벌레)의 그림과 같은 눌림. 3D에 머물러 있으면 그대로다
		mat4 m = ViewTransition::UnfoldMatrixFor(activeCamera, cs.obj, f.x - hx, f.x + hx);
		auto P = [&](float x, float z) { return vec3(m * vec4(x, floorY, z, 1.0f)); };
		int g = batch.AddGroup(tex, vec4(1.0f, 1.0f, 1.0f, alpha), 0.002f, false, true);
		batch.Quad(g, P(ax, bz), P(bx, bz), P(bx, az), P(ax, az), uv(ax, bz), uv(bx, bz), uv(bx, az), uv(ax, az));
	}
	if (batch.groups.empty()) return;
	batch.Upload(true);
	batch.Draw(activeCamera, mat4(1.0f));
}

// ======================================================================
//  3. StageDecor
// ======================================================================

namespace {
	// 장식 종류: 그림 파일 이름 앞부분, 장 수, 크기 배율
	//  크기 = 그림 픽셀 / 400 (manifest: 400px = 1칸, world_size_cells는 투명 여백까지 넣은 캔버스) × 배율.
	//  나무 캔버스 5.12칸(보이는 나무 약 3.6칸)은 플레이어(1.2칸)의 3배라 0.7배(보이는 높이 약 2.5칸)로 줄였다
	struct DecorKind { const char* prefix; int count; float scale; };
	const DecorKind kDecorKinds[5] = {
		{ "tree_",   2, 0.70f },	// 0 나무
		{ "bush_",   3, 1.15f },	// 1 수풀
		{ "flower_", 3, 1.1f },	// 2 꽃 (캔버스 0.64칸, 보이는 높이 약 0.5칸)
		{ "grass_",  2, 1.0f },	// 3 풀 (보이는 높이 약 0.45칸)
		{ "rock_",   1, 0.6f },	// 4 돌 (캔버스 1.28칸 → 보이는 높이 약 0.4칸)
	};
	const float kPixelsPerCell = 400.0f;
	const float kFootPadPixels = 16.0f;	// 그림 아래 투명 여백(manifest notes "16 px bottom padding") → 이만큼 내려 발이 바닥에 닿게
	const float kSolidWidth = 0.75f;	// 겹침 검사에 쓰는 가로 = 캔버스 가로 × 이 값 (캔버스 양옆은 투명 여백)
	// 자리마다 종류 비율 (나무, 수풀, 꽃, 풀, 돌)
	const float kBackEdgeWeights[5] = { 0.16f, 0.30f, 0.24f, 0.22f, 0.08f };	// 블록 윗면 뒤쪽 가장자리
	const float kBehindNearWeights[5] = { 0.25f, 0.45f, 0.10f, 0.05f, 0.15f };	// 무대 바로 뒤 종이 면
	const float kBehindFarWeights[5] = { 0.70f, 0.30f, 0.0f, 0.0f, 0.0f };		// 그 뒤
	const float kHedgeWeights[5] = { 0.15f, 0.85f, 0.0f, 0.0f, 0.0f };			// 맨 뒤 (배경판 바로 앞 수풀 줄)
	const float kLowWeights[5] = { 0.0f, 0.0f, 0.5f, 0.4f, 0.1f };				// 키 큰 장식이 안 될 때 대신
}

void StageDecor::Build(const LevelData& level, const BookBase& book, const string& folder) {
	items.clear();
	batch.groups.clear();
	if (folder.empty() || !book.IsBuilt()) return;

	// 그림: 종류마다 있는 파일만 (밉맵 + CLAMP_TO_EDGE. 화면에서 3배쯤 줄어 그려지므로 밉맵이 지글거림을 막는다)
	struct Art { int group; float aspect; float height; float footPad; };
	vector<Art> arts[5];
	for (int k = 0; k < 5; ++k) {
		for (int i = 1; i <= kDecorKinds[k].count; ++i) {
			string file = folder + kDecorKinds[k].prefix + (i < 10 ? "0" : "") + to_string(i) + ".png";
			Texture* tex = ArtAssets::Optional(file, false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
			if (!tex || tex->height <= 0) continue;
			int g = batch.AddGroup(tex->id, vec4(1.0f), 0.35f, true);
			float h = tex->height / kPixelsPerCell * kDecorKinds[k].scale;
			arts[k].push_back({ g, static_cast<float>(tex->width) / tex->height, h, kFootPadPixels / tex->height });
		}
	}
	bool any = false;
	for (int k = 0; k < 5; ++k) any = any || !arts[k].empty();
	if (!any) return;

	// ---- 피할 것 ----
	//  solids: 장식이 파고들면 안 되는 상자 (블록, 움직이는 발판이 지나가는 범위)
	//  marks : 가까이 두지 않을 소품 (x로 pad만큼 넓혀 높이가 겹치면 뺀다. 깊이는 보지 않는다 → 2D에서도 옆에 붙지 않는다)
	vector<Box> solids, marks;
	for (const LevelBox& b : level.blocks) solids.push_back(CenterBox(b.center, b.size));
	for (const LevelMover& m : level.movers) {
		vec3 amp = abs(m.amplitude);
		solids.push_back({ m.center - 0.5f * m.size - amp, m.center + 0.5f * m.size + amp });
	}
	const float pad = 0.8f;
	auto mark = [&](vec3 lo, vec3 hi) { marks.push_back({ lo - vec3(pad, 0.5f, 0.0f), hi + vec3(pad, 0.5f, 0.0f) }); };
	for (const LevelBox& s : level.spikes) mark(s.center - 0.5f * s.size, s.center + 0.5f * s.size);
	for (const LevelWorm& w : level.worms) mark(w.position - vec3(w.range + 0.3f, 0.0f, 0.2f), w.position + vec3(w.range + 0.3f, 0.6f, 0.2f));
	for (const LevelPoint& c : level.checkpoints) mark(c.position - vec3(0.4f, 0.0f, 0.1f), c.position + vec3(0.4f, 1.3f, 0.1f));
	for (const LevelPoint& f : level.fragments) mark(f.position - vec3(0.6f, 0.0f, 0.2f), f.position + vec3(0.6f, 1.0f, 0.2f));
	for (const LevelLamp& l : level.lamps) mark(l.position - vec3(0.3f, 0.0f, 0.1f), l.position + vec3(0.3f, 1.3f, 0.1f));
	for (const LevelMover& m : level.movers) {	// 움직이는 발판: 2D에서 옆에 키 큰 장식이 붙어 어지럽지 않게
		vec3 amp = abs(m.amplitude);
		mark(m.center - 0.5f * m.size - amp, m.center + 0.5f * m.size + amp);
	}
	if (level.hasStart) mark(level.start - vec3(0.4f, 0.0f, 0.3f), level.start + vec3(0.4f, 1.2f, 0.3f));

	Rng rng{ Fnv1a(level.name.empty() ? level.file : level.name) };

	// 한 자리에 한 장 놓아 본다. 놓으면 그 가로 폭, 못 놓으면 0
	float sizeScale = 1.0f;	// 자리마다 크기 배율 (무대 뒤 먼 줄은 크게)
	auto tryPlace = [&](const float* weights, float left, float y, float z, float right) -> float {
		int kind = rng.Pick(weights, 5);
		for (int attempt = 0; attempt < 2; ++attempt) {
			if (arts[kind].empty()) return 0.0f;
			const Art& art = arts[kind][rng.Next() % arts[kind].size()];
			float h = art.height * sizeScale * rng.Range(0.88f, 1.12f);
			float w = h * art.aspect;
			float sw = w * kSolidWidth;		// 보이는 폭쯤
			float cx = left + 0.5f * sw;
			if (cx + 0.5f * sw > right) return 0.0f;
			Box me{ vec3(cx - 0.5f * sw, y + 0.05f, z - 0.1f), vec3(cx + 0.5f * sw, y + 0.9f * h, z + 0.1f) };

			bool ok = true;
			for (const Box& s : solids) if (Overlap(me, s)) { ok = false; break; }
			for (const Box& m : marks) {
				if (!ok) break;
				if (me.lo.x < m.hi.x && me.hi.x > m.lo.x && me.lo.y < m.hi.y && me.hi.y > m.lo.y) ok = false;
			}
			// 3D에서 이 장식 뒤(더 안쪽)에 블록·발판·소품이 있고 장식 밑동보다 높이 솟아 있으면, 키 큰 장식은 그것을 가린다 → 낮은 것으로 바꿔 본다
			if (ok && h > 0.9f) {
				auto behind = [&](const Box& o) {
					return o.hi.z < z - 0.05f && o.lo.x < me.hi.x + 0.2f && o.hi.x > me.lo.x - 0.2f && o.hi.y > y + 0.3f && o.lo.y < y + h;
				};
				for (const Box& s : solids) if (behind(s)) { ok = false; break; }
				for (const Box& m : marks) if (ok && behind(m)) ok = false;
				if (!ok && attempt == 0) { kind = rng.Pick(kLowWeights, 5); continue; }
			}
			if (!ok) return 0.0f;

			items.push_back({ kind, art.group, vec3(cx, y - art.footPad * h, z), vec2(w, h), rng.Unit() < 0.5f });
			return sw;
		}
		return 0.0f;
	};
	// x 줄 하나를 왼쪽부터 채운다. 놓은 뒤 gapMin~gapMax 띄우고, 못 놓으면 조금씩 옮겨 본다
	auto fillRow = [&](const float* weights, float a, float b, float y, float z, float gapMin, float gapMax) {
		float x = a + rng.Range(0.0f, gapMax);
		while (x < b) {
			float w = tryPlace(weights, x, y, z, b);
			x += (w > 0.0f) ? w + rng.Range(gapMin, gapMax) : 0.7f;
		}
	};

	const float pageTop = book.PageTop();

	// (1) 블록 윗면 뒤쪽 가장자리: 바닥 발판(높이 2칸 이하, 벽 재질 아님) 중 깊이 3칸 이상, 뒤쪽 끝이 z -1.5보다 안쪽
	//  깊이 5칸 이상인 바닥은 안쪽 줄이 3D 뒷길(벽·가시를 돌아가는 길)이라 뒤쪽 가장자리를 걸을 수 있다 → 낮은 것(꽃·풀·돌)만
	for (const LevelBox& b : level.blocks) {
		vec3 lo = b.center - 0.5f * b.size, hi = b.center + 0.5f * b.size;
		if (hi.y <= pageTop + 0.01f || b.size.y > 2.0f + 1e-3f || b.material == "Wall") continue;
		if (b.size.x < 2.5f || b.size.z < 3.0f || lo.z > -1.5f) continue;
		fillRow(b.size.z >= 5.0f ? kLowWeights : kBackEdgeWeights, lo.x + 0.3f, hi.x - 0.3f, hi.y, lo.z + 0.3f, 0.6f, 2.2f);
	}

	// (2) 무대 뒤 종이 면: 가장 뒤 블록보다 1칸·3.2칸 뒤, 그리고 배경판 바로 앞(수풀 줄) 세 줄.
	//  2D에서는 발판 뒤로 나무 윗부분만 보이고, 3D에서는 무대와 배경판 사이 빈 종이 면을 채운다(컨셉 03·05). 뒤 줄일수록 크게
	float bookBack = book.BackZ();
	fillRow(kBehindNearWeights, book.BookLeft() + 1.0f, book.BookRight() - 1.0f, pageTop, book.StageBack() - 1.0f, 1.2f, 3.5f);
	sizeScale = 1.2f;
	fillRow(kBehindFarWeights, book.BookLeft() + 1.0f, book.BookRight() - 1.0f, pageTop, book.StageBack() - 3.2f, 1.5f, 4.5f);
	sizeScale = 1.6f;
	fillRow(kHedgeWeights, book.BookLeft() + 1.0f, book.BookRight() - 1.0f, pageTop, bookBack + 0.8f, 0.0f, 1.2f);
	sizeScale = 1.0f;

	// 구덩이 x 구간은 종이 면을 파냈으므로(BookBase 구멍) 거기에는 장식을 세우지 않는다

	// 같은 그림끼리 묶어 그린다. 묶음 안에서는 뒤(z 작은 것)부터
	std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
		if (a.group != b.group) return a.group < b.group;
		return a.base.z < b.base.z;
	});
}

void StageDecor::Render(Camera* activeCamera) {
	if (!activeCamera || items.empty()) return;
	batch.ClearVertices();
	for (const Item& it : items) {
		float hw = 0.5f * it.size.x;
		// 책 펼침: 기본 규칙(플레이어와 x로 가까운 것부터)으로 자기 x 범위만큼. 서 있는 블록과 같이 눌리고 펼쳐진다
		mat4 m = ViewTransition::UnfoldMatrixFor(activeCamera, nullptr, it.base.x - hw, it.base.x + hw);
		float z = (m * vec4(it.base, 1.0f)).z;
		float u0 = it.flip ? 1.0f : 0.0f, u1 = 1.0f - u0;
		float x0 = it.base.x - hw, x1 = it.base.x + hw, y0 = it.base.y, y1 = it.base.y + it.size.y;
		batch.Quad(it.group, vec3(x0, y0, z), vec3(x1, y0, z), vec3(x1, y1, z), vec3(x0, y1, z),
			vec2(u0, 0.0f), vec2(u1, 0.0f), vec2(u1, 1.0f), vec2(u0, 1.0f));
	}
	batch.Upload(true);
	batch.Draw(activeCamera, mat4(1.0f));
}

// ======================================================================
//  4. FrontBushes
// ======================================================================

void FrontBushes::Render(Camera* activeCamera) {
	if (!activeCamera || !book || !book->IsBuilt() || !strip || strip->height <= 0) return;
	if (group < 0) group = batch.AddGroup(strip->id, vec4(1.0f), 0.3f, true);

	// 2D 배치와 3D 배치를 카메라가 3D인 정도로 섞는다
	float c = CameraBlend(activeCamera);
	float bottom = mix(book->PageTop() - drop2D, book->PageTop(), c);
	float z = mix(book->FrontZ() + front2D, book->StageFront() + inset3D, c);
	float tileW = height * strip->width / strip->height;

	batch.ClearVertices();
	auto span = [&](float a, float b) {
		if (b - a < 0.3f) return;
		batch.Quad(group, vec3(a, bottom, z), vec3(b, bottom, z), vec3(b, bottom + height, z), vec3(a, bottom + height, z),
			vec2(a / tileW, 0.0f), vec2(b / tileW, 0.0f), vec2(b / tileW, 1.0f), vec2(a / tileW, 1.0f));
	};
	float cur = book->BookLeft();
	for (const BookBase::Hole& r : book->Holes()) {
		if (!r.throughFront) continue;	// 구덩이는 앞 가장자리를 남기므로 수풀 띠도 이어진다
		span(cur, r.xMin - 0.15f);
		cur = r.xMax + 0.15f;
	}
	span(cur, book->BookRight());
	batch.Upload(true);

	// 책과 같은 눌림 (Level의 UnfoldLayer, order 0)
	batch.Draw(activeCamera, ViewTransition::UnfoldMatrixFor(activeCamera, gameObject, book->BookLeft(), book->BookRight()));
}
