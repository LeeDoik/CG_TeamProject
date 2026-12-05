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

	// 스프라이트 셰이더의 uniform 위치
	struct SpriteUniforms {
		GLuint program = 0;
		GLint model = -1, view = -1, proj = -1, flipX = -1, tint = -1, alphaCutoff = -1, depthScale = -1, spriteTex = -1;
		GLint uvScale = -1, uvOffset = -1, uvRect = -1, useRect = -1, paperCut = -1;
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
			u.paperCut = glGetUniformLocation(p, "paperCut");
		}
		return &u;
	}

	// 직교 정면은 0, 펼친 3D 시점은 1이다.
	float CameraBlend(Camera* cam) {
		ViewTransition* view = cam->gameObject->GetComponent<ViewTransition>();
		if (view) return view->GetCameraBlend();
		return cam->isOrthographic ? 0.0f : 1.0f;
	}

	GLuint TexId(Texture* t) { return t ? t->id : 0; }

	// 그림자 텍스처가 없으면 가장자리가 투명한 타원으로 대신한다.
	GLuint FallbackBlob() {
		static GLuint id = 0;
		if (id != 0) return id;
		const int W = 64, H = 64;
		vector<unsigned char> px(W * H * 4);
		for (int y = 0; y < H; ++y) {
			for (int x = 0; x < W; ++x) {
				// 원본 그림과 같은 타원 비율
				float dx = ((x + 0.5f) / W * 2.0f - 1.0f) / 0.67f, dy = ((y + 0.5f) / H * 2.0f - 1.0f) / 0.22f;
				float r = std::sqrt(dx * dx + dy * dy);
				float a = std::clamp(1.0f - r, 0.0f, 1.0f);
				unsigned char* p = &px[(y * W + x) * 4];
				p[0] = p[1] = p[2] = 40;
				p[3] = static_cast<unsigned char>(0.45f * 255.0f * a * a * (3.0f - 2.0f * a));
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

	// 레벨 이름을 시드로 쓰는 장식 배치
	uint64_t Fnv1a(const string& s) {
		uint64_t h = 1469598103934665603ull;
		for (unsigned char c : s) { h ^= c; h *= 1099511628211ull; }
		return h;
	}

	// SplitMix64는 같은 시드에서 항상 같은 배치를 만든다.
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
	// 발판이 맞닿은 곳에서는 높이 차만큼만 종이 단면이 드러난다.
	void BuildFootings(PaperBatch& mesh, const LevelData& level, float pageTop, float bed, GLuint texture, vec3 light) {
		vector<Box> blocks;
		vector<float> xs, zs;
		for (const LevelBox& block : level.blocks) {
			Box b = CenterBox(block.center, block.size);
			if (b.lo.y > pageTop + 0.01f || b.hi.y <= bed) continue; // 떠 있는 선반 아래는 비워 둔다
			blocks.push_back(b);
			xs.insert(xs.end(), { b.lo.x, b.hi.x });
			zs.insert(zs.end(), { b.lo.z, b.hi.z });
		}
		if (blocks.empty()) return;
		auto sortEdges = [](vector<float>& edges) {
			std::sort(edges.begin(), edges.end());
			edges.erase(std::unique(edges.begin(), edges.end()), edges.end());
		};
		sortEdges(xs);
		sortEdges(zs);
		// 모든 블록 경계에서 잘랐으므로 칸의 중앙 한 점으로 전체 칸의 지지 여부를 알 수 있다.
		struct Column { float underside, top; };
		int nx = static_cast<int>(xs.size()) - 1, nz = static_cast<int>(zs.size()) - 1;
		int stride = nx + 2; // 빈 테두리 한 칸은 무대 바깥이다.
		vector<Column> columns(stride * (nz + 2), { bed, bed });
		for (int z = 0; z < nz; ++z) for (int x = 0; x < nx; ++x) {
			float cx = (xs[x] + xs[x + 1]) * 0.5f, cz = (zs[z] + zs[z + 1]) * 0.5f;
			Column& c = columns[(z + 1) * stride + x + 1];
			for (const Box& b : blocks) {
				if (cx < b.lo.x || cx >= b.hi.x || cz < b.lo.z || cz >= b.hi.z) continue;
				float bottom = std::max(b.lo.y, bed);
				c.underside = c.top == bed ? bottom : std::min(c.underside, bottom);
				c.top = std::max(c.top, b.hi.y);
			}
		}
		int front = mesh.AddGroup(texture, vec4(light * vec3(0.76f, 0.67f, 0.55f), 1.0f), 0, true);
		int side = mesh.AddGroup(texture, vec4(light * vec3(0.63f, 0.54f, 0.43f), 1.0f), 0, true);
		auto face = [&](vec2 a, vec2 b, float bottom, float top, bool acrossX) {
			if (top <= bottom) return;
			// 단면 무늬 한 장은 높이 0.94칸. 긴 벽에서도 종이 한 겹의 두께가 같다.
			const float band = 0.94f;
			float u = (acrossX ? a.x : a.y) / (4.0f * band), v = (acrossX ? b.x : b.y) / (4.0f * band);
			int first = static_cast<int>(std::floor((bottom - bed) / band));
			int end = static_cast<int>(std::ceil((top - bed) / band));
			for (int k = first; k < end; ++k) {
				float origin = bed + band * k;
				float lo = std::max(bottom, origin), hi = std::min(top, origin + band);
				if (hi <= lo) continue;
				float lowV = (lo - origin) / band, highV = (hi - origin) / band;
				if (k % 2) { lowV = 1.0f - lowV; highV = 1.0f - highV; }
				mesh.Quad(acrossX ? front : side, vec3(a.x, lo, a.y), vec3(b.x, lo, b.y),
					vec3(b.x, hi, b.y), vec3(a.x, hi, a.y), vec2(u, lowV), vec2(v, lowV), vec2(v, highV), vec2(u, highV));
			}
		};
		// 타원 그림의 가운데부터 가장자리까지를 접촉 그림자에 쓴다.
		int shade = mesh.AddGroup(TexId(ArtAssets::ShadowTexture()), vec4(1, 1, 1, 0.78f), 0.003f, false, true);
		auto edge = [&](const Column& c, const Column& neighbor, vec2 a, vec2 b, vec2 outward) {
			face(a, b, neighbor.top, c.underside, outward.y != 0.0f);
			if (neighbor.top != bed) return;
			vec2 offset = outward * 0.62f;
			mesh.Quad(shade, vec3(a.x, bed, a.y), vec3(b.x, bed, b.y), vec3(b.x + offset.x, bed, b.y + offset.y),
				vec3(a.x + offset.x, bed, a.y + offset.y), vec2(0.5f), vec2(0.5f), vec2(0.5f, 0.64f), vec2(0.5f, 0.64f));
		};
		for (int z = 0; z < nz; ++z) for (int x = 0; x < nx; ++x) {
			int i = (z + 1) * stride + x + 1;
			const Column& c = columns[i];
			if (c.top == bed) continue;
			float left = xs[x], right = xs[x + 1], back = zs[z], ahead = zs[z + 1];
			edge(c, columns[i - stride], {left, back}, {right, back}, {0, -1});
			edge(c, columns[i + stride], {left, ahead}, {right, ahead}, {0, 1});
			edge(c, columns[i - 1], {left, back}, {left, ahead}, {-1, 0});
			edge(c, columns[i + 1], {right, back}, {right, ahead}, {1, 0});
		}
	}

}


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
		// SpriteRenderer와 같은 정점 형식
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

void PaperBatch::Draw(Camera* camera, const mat4& model, float castOpacity) {
	if (!camera || uploaded == 0 || vao == 0) return;
	const SpriteUniforms* u = SpriteProgram();
	if (!u) return;

	glUseProgram(u->program);
	if (u->model != -1) glUniformMatrix4fv(u->model, 1, GL_FALSE, value_ptr(model));
	if (u->view != -1) glUniformMatrix4fv(u->view, 1, GL_FALSE, value_ptr(camera->GetViewMatrix()));
	if (u->proj != -1) glUniformMatrix4fv(u->proj, 1, GL_FALSE, value_ptr(camera->GetProjectionMatrix()));
	if (u->flipX != -1) glUniform1i(u->flipX, 0);
	if (u->depthScale != -1) glUniform1f(u->depthScale, 1.0f);	// 무대는 실제 깊이로 그린다.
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
		if (g.paperRim > 0.0f) {
			if (castOpacity > 0.01f) {
				glDepthMask(GL_FALSE);
				glUniform2f(u->paperCut, 0.0f, castOpacity);
				glDrawArrays(GL_TRIANGLES, g.first, g.count);
			}
			glUniform2f(u->paperCut, g.paperRim, 0.0f);
		}
		glDepthMask(g.depthWrite ? GL_TRUE : GL_FALSE);
		if (g.overlay) {
			glEnable(GL_POLYGON_OFFSET_FILL);
			glPolygonOffset(-1.0f, -2.0f);
		}
		glDrawArrays(GL_TRIANGLES, g.first, g.count);
		if (g.overlay) glDisable(GL_POLYGON_OFFSET_FILL);
		if (g.paperRim > 0.0f) glUniform2f(u->paperCut, 0.0f, 0.0f);
	}

	glBindVertexArray(0);
	glDepthMask(GL_TRUE);
	glBindTexture(GL_TEXTURE_2D, 0);
	if (cullWasOn) glEnable(GL_CULL_FACE);
	if (!blendWasOn) glDisable(GL_BLEND);
}


void BookBase::Build(const LevelData& level) {
	built = false;
	batch.groups.clear();
	lowPage.groups.clear();
	lowBackdrop.groups.clear();
	footings.groups.clear();
	lowSpans.clear();
	profile.clear();
	if (level.blocks.empty()) return;

	// 발판의 이동 범위까지 책 크기에 포함한다.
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

	// 낮은 블록의 아랫면이 가장 넓게 깔린 높이를 책장 높이로 삼는다.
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

	// 책장 앞 가장자리는 사분 타원으로 내려간다.
	profile.push_back(vec2(backZ, pageTop));
	profile.push_back(vec2(flatEnd, pageTop));
	const int curveSteps = 8;
	for (int i = 1; i <= curveSteps; ++i) {
		float a = 0.5f * kPi * i / curveSteps;
		profile.push_back(vec2(flatEnd + curveDepth * std::sin(a), pageTop - curveDrop * (1.0f - std::cos(a))));
	}
	vector<float> arc(profile.size(), 0.0f);	// 단면을 따라 잰 길이 (종이 그림 세로 좌표)
	for (size_t i = 1; i < profile.size(); ++i) arc[i] = arc[i - 1] + length(profile[i] - profile[i - 1]);

	// 접힌 책은 정면에서 낮은 가시밭을 가리지 않아야 한다. 이 x 구간은 2D 앞 띠에만 쓴다.
	openPageY = level.hasKillY ? pageTop - recess : pageTop;
	vector<LowSpan> lows;
	for (const LevelBox& b : level.blocks) {
		Box box = CenterBox(b.center, b.size);
		if (box.hi.y > pageTop + 0.01f) continue;
		lows.push_back({ box.lo.x - 0.02f, box.hi.x + 0.02f, box.lo.z - 0.5f });
		openPageY = std::min(openPageY, box.lo.y - 0.15f);
	}
	std::sort(lows.begin(), lows.end(), [](LowSpan a, LowSpan b) { return a.left < b.left; });
	for (LowSpan r : lows) {
		if (!lowSpans.empty() && r.left <= lowSpans.back().right) {
			lowSpans.back().right = std::max(lowSpans.back().right, r.right);
			lowSpans.back().back = std::min(lowSpans.back().back, r.back);
		}
		else lowSpans.push_back(r);
	}

	// 책 재질이 없으면 타일을 대신 쓰고 면마다 밝기를 달리한다.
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

	// 밤 무대는 푸르게, 노을 무대는 따뜻하게 물들인다.
	vec3 themeLight(1.0f);
	if (level.theme == "night") themeLight = vec3(0.84f, 0.86f, 0.96f);
	else if (level.theme == "sunset") themeLight = vec3(1.0f, 0.93f, 0.88f);
	pageTint *= vec4(themeLight, 1.0f);
	edgeTint *= vec4(themeLight, 1.0f);
	tableTint *= vec4(themeLight, 1.0f);

	auto shade = [](vec4 c, float k) { return vec4(vec3(c) * k, c.a); };
	const int gTop = batch.AddGroup(TexId(pageTex), pageTint * vec4(0.75f, 0.68f, 0.59f, 1.0f), 0.0f, true);
	const int gCurve = batch.AddGroup(TexId(pageTex), shade(pageTint, 0.96f), 0.0f, true);
	const int gEdge = batch.AddGroup(TexId(edgeTex), shade(edgeTint, 0.94f), 0.0f, true);
	const int gCap = batch.AddGroup(TexId(edgeTex), shade(edgeTint, 0.84f), 0.0f, true);
	const int gCoverTop = batch.AddGroup(TexId(coverTex), coverTint, 0.0f, true);
	const int gCoverFront = batch.AddGroup(TexId(coverTex), shade(coverTint, 0.92f), 0.0f, true);
	const int gCoverSide = batch.AddGroup(TexId(coverTex), shade(coverTint, 0.80f), 0.0f, true);
	const int gTableTop = tableTex ? batch.AddGroup(TexId(tableTex), tableTint, 0.0f, true) : -1;
	const int gTableFront = tableTex ? batch.AddGroup(TexId(tableTex), shade(tableTint, 0.80f), 0.0f, true) : -1;
	const int gStitch = stitchTex ? batch.AddGroup(TexId(stitchTex), vec4(1.0f), 0.05f, false, true) : -1;

	lowPage.groups = batch.groups; // 두 묶음의 텍스처 번호를 맞춘다.
	if (openPageY < pageTop) {
		Texture* layers = ArtAssets::Optional("Textures/Tiles/layered_edge.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
		BuildFootings(footings, level, pageTop, openPageY, TexId(layers ? layers : edgeTex), themeLight);
		// 뒷종이가 배경판 아래까지 닿아야 책을 내려도 틈이 보이지 않는다.
		int hinge = footings.AddGroup(TexId(pageTex), pageTint * vec4(0.61f, 0.57f, 0.41f, 1), 0, false);
		float lip = (pageTop - openPageY) / pageTile;
		footings.Quad(hinge, vec3(x0, openPageY, backZ), vec3(x1, openPageY, backZ),
			vec3(x1, pageTop, backZ - 0.8f), vec3(x0, pageTop, backZ - 0.8f),
			vec2(x0 / pageTile, 0), vec2(x1 / pageTile, 0), vec2(x1 / pageTile, lip), vec2(x0 / pageTile, lip));
		footings.Upload(false);
	}

	const float yEdgeTop = profile.back().y;
	const float T = pageTile;
	// 열린 책의 밑판은 어느 구간에서나 높이가 같다.
	auto pageSurface = [&](PaperBatch& dest, float a, float b) {
		for (size_t k = 0; k + 1 < profile.size(); ++k) {
			vec2 p = profile[k], q = profile[k + 1];
			dest.Quad(k == 0 ? gTop : gCurve, vec3(a, p.y, p.x), vec3(b, p.y, p.x), vec3(b, q.y, q.x), vec3(a, q.y, q.x),
				vec2(a / T, arc[k] / T), vec2(b / T, arc[k] / T), vec2(b / T, arc[k + 1] / T), vec2(a / T, arc[k + 1] / T));
		}
	};
	// 단면 텍스처는 가로로 반복하고 세로는 면 높이에 맞춘다.
	auto frontFace = [&](PaperBatch& dest, int g, float z, float a, float b, float ylo, float yhi, float tile) {
		if (yhi <= ylo + 1e-4f || b <= a) return;
		dest.Quad(g, vec3(a, ylo, z), vec3(b, ylo, z), vec3(b, yhi, z), vec3(a, yhi, z),
			vec2(a / tile, 0.0f), vec2(b / tile, 0.0f), vec2(b / tile, 1.0f), vec2(a / tile, 1.0f));
	};
	// 책 양 끝과 낮은 구간 안쪽의 책장 단면
	auto sideWall = [&](float x) {
		for (size_t k = 0; k + 1 < profile.size(); ++k) {
			vec2 p = profile[k], q = profile[k + 1];
			batch.Quad(gCap, vec3(x, pageBottom, p.x), vec3(x, pageBottom, q.x), vec3(x, q.y, q.x), vec3(x, p.y, p.x),
				vec2(p.x / edgeTile, 0), vec2(q.x / edgeTile, 0),
				vec2(q.x / edgeTile, (q.y - pageBottom) / (pageTop - pageBottom)), vec2(p.x / edgeTile, (p.y - pageBottom) / (pageTop - pageBottom)));
		}
	};

	auto leaf = [&](PaperBatch& dest, float a, float b) {
		if (b <= a) return;
		pageSurface(dest, a, b);
		frontFace(dest, gEdge, frontZ, a, b, pageBottom, yEdgeTop, edgeTile);
	};
	int wellWall = lowBackdrop.AddGroup(TexId(edgeTex), shade(edgeTint, 0.70f), 0, true);
	float cur = x0;
	for (LowSpan r : lowSpans) {
		leaf(batch, cur, r.left);
		leaf(lowPage, r.left, r.right);
		frontFace(lowBackdrop, wellWall, r.back, r.left, r.right, pageBottom, pageTop, edgeTile);
		sideWall(r.left);
		sideWall(r.right);
		cur = r.right;
	}
	leaf(batch, cur, x1);

	// 책 양 끝의 단면
	sideWall(x0);
	sideWall(x1);

	// 책장 밖으로 나온 표지 가장자리
	const float cx0 = x0 - coverLip, cx1 = x1 + coverLip, cz1 = frontZ + coverLip;
	auto coverTop = [&](float a, float b, float za, float zb) {
		batch.Quad(gCoverTop, vec3(a, pageBottom, za), vec3(b, pageBottom, za), vec3(b, pageBottom, zb), vec3(a, pageBottom, zb),
			vec2(a / coverTile, 0.80f), vec2(b / coverTile, 0.80f), vec2(b / coverTile, 0.95f), vec2(a / coverTile, 0.95f));
	};
	coverTop(cx0, cx1, frontZ, cz1);
	coverTop(cx0, x0, backZ, frontZ);
	coverTop(x1, cx1, backZ, frontZ);
	frontFace(batch, gCoverFront, cz1, cx0, cx1, coverBottom, pageBottom, coverTile);
	for (float x : { cx0, cx1 }) {
		batch.Quad(gCoverSide, vec3(x, coverBottom, backZ), vec3(x, coverBottom, cz1), vec3(x, pageBottom, cz1), vec3(x, pageBottom, backZ),
			vec2(backZ / coverTile, 0.0f), vec2(cz1 / coverTile, 0.0f), vec2(cz1 / coverTile, 1.0f), vec2(backZ / coverTile, 1.0f));
	}

	// 배경판이 깊이를 쓰지 않으므로 책상은 가장 가까운 배경판까지만 그린다.
	if (gTableTop >= 0) {
		const float tx0 = x0 - 80.0f, tx1 = x1 + 80.0f, tz1 = cz1 + 30.0f, tt = 3.0f;
		batch.Quad(gTableTop, vec3(tx0, coverBottom, backZ), vec3(tx1, coverBottom, backZ), vec3(tx1, coverBottom, tz1), vec3(tx0, coverBottom, tz1),
			vec2(tx0 / tt, backZ / tt), vec2(tx1 / tt, backZ / tt), vec2(tx1 / tt, tz1 / tt), vec2(tx0 / tt, tz1 / tt));
		const float yLow = coverBottom - 60.0f;
		batch.Quad(gTableFront, vec3(tx0, yLow, tz1), vec3(tx1, yLow, tz1), vec3(tx1, coverBottom, tz1), vec3(tx0, coverBottom, tz1),
			vec2(tx0 / tt, yLow / tt), vec2(tx1 / tt, yLow / tt), vec2(tx1 / tt, coverBottom / tt), vec2(tx0 / tt, coverBottom / tt));
	}

	// 실밥은 굽은 가장자리를 따르되 낮게 파인 구간에서 끊는다.
	if (gStitch >= 0) {
		float c = std::clamp(1.0f - stitchDrop, 0.0f, 1.0f);
		float a = std::acos(c);
		float da = 0.5f * stitchWidth / std::max(curveDepth, curveDrop);
		auto at = [&](float ang) { return vec2(flatEnd + curveDepth * std::sin(ang), pageTop - curveDrop * (1.0f - std::cos(ang))); };
		vec2 p = at(a - da), q = at(a + da);
		float sx = x0 + 1.0f;
		auto strip = [&](PaperBatch& dest, float a0, float b0) {
			if (b0 - a0 < 0.3f) return;
			dest.Quad(gStitch, vec3(a0, q.y, q.x), vec3(b0, q.y, q.x), vec3(b0, p.y, p.x), vec3(a0, p.y, p.x),
				vec2(a0 / stitchTile, 0.0f), vec2(b0 / stitchTile, 0.0f), vec2(b0 / stitchTile, 1.0f), vec2(a0 / stitchTile, 1.0f));
		};
		for (LowSpan r : lowSpans) {
			strip(batch, sx, r.left - 0.3f);
			strip(lowPage, r.left - 0.3f, r.right + 0.3f);
			sx = r.right + 0.3f;
		}
		strip(batch, sx, x1 - 1.0f);
	}

	batch.Upload(false);
	if (!lowSpans.empty()) {
		lowPage.Upload(false);
		lowBackdrop.Upload(false);
	}
	built = true;
}

void BookBase::Render(Camera* activeCamera) {
	if (!built || !activeCamera) return;
	auto* view = activeCamera->gameObject->GetComponent<ViewTransition>();
	if (view && view->drawingTitlePage) return;
	float c = CameraBlend(activeCamera);
	mat4 unfold = ViewTransition::UnfoldMatrixFor(activeCamera, gameObject, x0, x1);
	mat4 bed = translate(unfold, vec3(0, c * (openPageY - pageTop), 0));
	batch.Draw(activeCamera, bed);
	if (!lowSpans.empty() && c > 0.0f) {
		// 접힌 상태에서는 낮은 구간의 종이가 표지 높이까지 내려가고, 3D에서는 나머지 책과 같은 면이 된다.
		mat4 low = translate(bed, vec3(0, pageBottom, 0));
		low = scale(low, vec3(1, c, 1));
		lowPage.Draw(activeCamera, translate(low, vec3(0, -pageBottom, 0)));
	}
	if (!lowSpans.empty() && c < 1.0f) {
		mat4 backdrop = translate(unfold, vec3(0, c * openPageY, 0));
		lowBackdrop.Draw(activeCamera, scale(backdrop, vec3(1, 1.0f - c, 1)));
	}
	if (c > 0.0f && openPageY < pageTop) footings.Draw(activeCamera, unfold);
}


void FootShadow::Render(Camera* activeCamera) {
	if (!activeCamera) return;
	float c = CameraBlend(activeCamera);
	if (c <= 0.001f) return;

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
		// 발 아래에서 가장 높은 블록 윗면에 그림자를 놓는다.
		vec3 f = cs.foot;
		float floorY = -1e9f;
		vec4 rect(0.0f);	// 바닥 윗면 범위 (xMin, zMin, xMax, zMax)
		for (const Box& s : solids) {
			if (s.hi.y > f.y + 0.05f || s.hi.y <= floorY) continue;
			if (f.x + cs.half.x <= s.lo.x || f.x - cs.half.x >= s.hi.x || f.z + cs.half.y <= s.lo.z || f.z - cs.half.y >= s.hi.z) continue;
			floorY = s.hi.y;
			rect = vec4(s.lo.x, s.lo.z, s.hi.x, s.hi.z);
		}
		// 장식용 책 위에는 착지할 수 없으므로 실제 지지면을 벗어나면 그림자도 사라진다.
		if (floorY < -1e8f) continue;

		float t = std::clamp((f.y - floorY) / fadeHeight, 0.0f, 1.0f);
		float alpha = maxAlpha * (1.0f - t) * c;
		if (alpha < 0.005f) continue;
		float size = cs.size * mix(1.0f, farScale, t);
		float hx = 0.5f * size, hz = 0.5f * size * depthRatio;	// 그림자 크기는 바닥의 xz 평면 기준이다.

		// 바닥 윗면 밖으로 나가는 부분은 잘라 낸다(UV도 같이)
		float ax = std::max(f.x - hx, rect.x), bx = std::min(f.x + hx, rect.z);
		float az = std::max(f.z - hz, rect.y), bz = std::min(f.z + hz, rect.w);
		if (ax >= bx || az >= bz) continue;
		auto uv = [&](float x, float z) { return vec2((x - (f.x - hx)) / (2.0f * hx), (z - (f.z - hz)) / (2.0f * hz)); };

		// 그림자와 본체는 같은 깊이 배율로 펼친다.
		mat4 m = ViewTransition::UnfoldMatrixFor(activeCamera, cs.obj, f.x - hx, f.x + hx);
		auto P = [&](float x, float z) { return vec3(m * vec4(x, floorY, z, 1.0f)); };
		int g = batch.AddGroup(tex, vec4(1.0f, 1.0f, 1.0f, alpha), 0.002f, false, true);
		batch.Quad(g, P(ax, bz), P(bx, bz), P(bx, az), P(ax, az), uv(ax, bz), uv(bx, bz), uv(bx, az), uv(ax, az));
	}
	if (batch.groups.empty()) return;
	batch.Upload(true);
	batch.Draw(activeCamera, mat4(1.0f));
}


namespace {
	// 장식의 월드 크기는 투명 여백을 포함한 원본 400픽셀을 한 칸으로 환산한다.
	struct DecorKind { const char* prefix; int count; float scale; };
	const DecorKind kDecorKinds[] = {
		{ "tree_",   2, 0.70f },
		{ "bush_",   3, 1.15f },
		{ "flower_", 3, 1.1f },
		{ "grass_",  2, 1.0f },
		{ "rock_",   1, 0.6f },
		{ "mushroom_", 1, 1.12f },
	};
	constexpr int kKindCount = static_cast<int>(sizeof(kDecorKinds) / sizeof(kDecorKinds[0]));
	const float kPixelsPerCell = 400.0f;
	const float kFootPadPixels = 16.0f;	// 원본 그림 아래의 투명 여백(픽셀)
	const float kSolidWidth = 0.75f;	// 겹침 검사에서 양옆의 투명 여백을 뺀다.
	// 장식 종류별 배치 가중치
	const float kBackEdgeWeights[kKindCount] = { 0.16f, 0.30f, 0.24f, 0.22f, 0.08f };	// 블록 윗면 뒤쪽 가장자리
	const float kBehindNearWeights[kKindCount] = { 0.25f, 0.45f, 0.10f, 0.05f, 0.15f };	// 무대 바로 뒤 종이 면
	const float kBehindFarWeights[kKindCount] = { 0.70f, 0.30f, 0.0f, 0.0f, 0.0f };		// 그 뒤
	const float kHedgeWeights[kKindCount] = { 0.15f, 0.85f, 0.0f, 0.0f, 0.0f };			// 맨 뒤 (배경판 바로 앞 수풀 줄)
	const float kLowWeights[kKindCount] = { 0.0f, 0.0f, 0.5f, 0.4f, 0.1f };				// 키 큰 장식이 안 될 때 대신
	// 펼칠 때 일어서는 정원: 먼 곳의 수관, 중간 수풀, 가장자리의 작은 식물
	const float kCanopy[kKindCount] = { 0.82f, 0.18f };
	const float kShrubs[kKindCount] = { 0.07f, 0.62f, 0.08f, 0.10f, 0.07f, 0.06f };
	const float kFlowers[kKindCount] = { 0.0f, 0.12f, 0.29f, 0.26f, 0.10f, 0.23f };
}

// 그림자는 실제로 맞닿은 두 블록의 공통 모서리에만 생긴다.
void StageDecor::BuildBlockShades(const LevelData& level) {
	for (const LevelBox& block : level.blocks) {
		Box box = CenterBox(block.center, block.size);
		vec2 caster(box.lo.x, box.hi.x);
		vec3 corner(box.hi.x, box.lo.y, box.lo.z);
		blockShades.push_back({ vec3(box.lo.x, box.lo.y, box.lo.z), corner, vec3(0.05f, -0.14f, 0), caster, false });
		blockShades.push_back({ corner, vec3(box.hi.x, box.hi.y, box.lo.z), vec3(0.14f, -0.05f, 0), caster, false });
		for (const LevelBox& support : level.blocks) {
			Box floor = CenterBox(support.center, support.size);
			float y = floor.hi.y;
			if (box.lo.y > y + 0.01f || box.hi.y <= y + 0.01f) continue;
			// x와 z 양쪽에서 모서리를 잘라 구덩이에 그림자가 뜨지 않게 한다.
			for (int axis : { 0, 2 }) {
				int along = 2 - axis;
				float lo = std::max(box.lo[along], floor.lo[along]), hi = std::min(box.hi[along], floor.hi[along]);
				if (hi <= lo) continue;
				for (float sign : { -1.0f, 1.0f }) {
					float edge = sign < 0 ? box.lo[axis] : box.hi[axis];
					if (edge < floor.lo[axis] || edge > floor.hi[axis]) continue;
					float room = sign < 0 ? edge - floor.lo[axis] : floor.hi[axis] - edge;
					if (room < 0.01f) continue;
					vec3 a(0, y, 0), b(0, y, 0), offset(0);
					a[axis] = b[axis] = edge;
					a[along] = lo; b[along] = hi;
					offset[axis] = sign * std::min(room, 0.36f);
					blockShades.push_back({ a, b, offset, caster, true });
				}
			}
		}
	}
}

void StageDecor::Build(const LevelData& level, const BookBase& book, const string& folder) {
	items.clear();
	cachedBlend = -1.0f;
	batch.groups.clear();
	blockShades.clear();
	if (!book.IsBuilt()) return;
	GLuint shadow = TexId(ArtAssets::ShadowTexture());
	sideShade = batch.AddGroup(shadow, vec4(1), 0.003f, false, true);
	contactShade = batch.AddGroup(shadow, vec4(1), 0.003f, false, true);
	BuildBlockShades(level);
	if (folder.empty()) return;

	// 멀리 있는 작은 장식이 깜빡이지 않도록 밉맵을 쓴다.
	shadeGroup = batch.AddGroup(shadow, vec4(1, 1, 1, 0.98f), 0.003f, false, true);
	Texture* tab = ArtAssets::Optional("Textures/Tiles/paper.png", false, GL_REPEAT, GL_REPEAT);
	tabGroup = batch.AddGroup(TexId(tab), vec4(0.80f, 0.69f, 0.51f, 1), 0, true);
	struct Art { int group; float aspect; float height; float footPad; };
	vector<Art> arts[kKindCount];
	for (int k = 0; k < kKindCount; ++k) {
		for (int i = 1; i <= kDecorKinds[k].count; ++i) {
			string file = folder + kDecorKinds[k].prefix + (i < 10 ? "0" : "") + to_string(i) + ".png";
			Texture* tex = ArtAssets::Optional(file, false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
			if (!tex || tex->height <= 0) continue;
			int g = batch.AddGroup(tex->id, vec4(1.0f), 0.35f, true);
			if (k <= 1) batch.groups[g].paperRim = 0.0048f; // 큰 수관과 수풀의 바깥 윤곽만 분리한다.
			float h = tex->height / kPixelsPerCell * kDecorKinds[k].scale;
			arts[k].push_back({ g, static_cast<float>(tex->width) / tex->height, h, kFootPadPixels / tex->height });
		}
	}
	bool any = false;
	for (int k = 0; k < kKindCount; ++k) any = any || !arts[k].empty();
	if (!any) return;

	// 발판의 이동 범위를 비우고, 2D에서도 소품 옆에 장식이 겹치지 않게 한다.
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
	for (const LevelMover& m : level.movers) {
		vec3 amp = abs(m.amplitude);
		mark(m.center - 0.5f * m.size - amp, m.center + 0.5f * m.size + amp);
	}
	if (level.hasStart) mark(level.start - vec3(0.4f, 0.0f, 0.3f), level.start + vec3(0.4f, 1.2f, 0.3f));

	Rng rng{ Fnv1a(level.name.empty() ? level.file : level.name) };

	// 배치에 성공하면 장식의 폭을 돌려준다.
	bool onPage = false, popUp = false;
	float sizeScale = 1.0f;	// 자리마다 크기 배율 (무대 뒤 먼 줄은 크게)
	auto tryPlace = [&](const float* weights, float left, float y, float z, float right) -> float {
		if (onPage && (z <= book.BackZ() || z > book.StageFront() + book.flatFront)) return 0.0f;
		int kind = rng.Pick(weights, kKindCount);
		for (int attempt = 0; attempt < 2; ++attempt) {
			if (arts[kind].empty()) return 0.0f;
			const Art& art = arts[kind][rng.Next() % arts[kind].size()];
			float h = art.height * sizeScale * rng.Range(0.88f, 1.12f);
			float w = h * art.aspect;
			float sw = w * kSolidWidth;		// 투명 여백을 뺀 폭
			float cx = left + 0.5f * sw;
			if (cx + 0.5f * sw > right) return 0.0f;
			float openY = onPage ? book.OpenPageY() : y;
			float checkY = popUp ? openY : y;
			Box me{ vec3(cx - 0.5f * sw, checkY + 0.05f, z - 0.1f), vec3(cx + 0.5f * sw, checkY + 0.9f * h, z + 0.1f) };

			bool ok = true;
			for (const Box& s : solids) {
				// 빈 땅에 심는 것은 수직 위치와 무관하게 발판(이동 범위 포함) 바로 아래도 피한다.
				bool underRoute = popUp && onPage && me.hi.x > s.lo.x - 0.4f && me.lo.x < s.hi.x + 0.4f
					&& me.hi.z > s.lo.z - 0.4f && me.lo.z < s.hi.z + 0.4f;
				if (underRoute || Overlap(me, s)) { ok = false; break; }
			}
			for (const Box& m : marks) {
				if (!ok) break;
				if (popUp && onPage) {
					// 이 장식은 2D에서 접혀 있다. 3D에서는 소품의 x·z 주변을 비운다.
					if (me.hi.z + 0.8f < m.lo.z || me.lo.z - 0.8f > m.hi.z) continue;
					if (me.lo.x < m.hi.x && me.hi.x > m.lo.x) ok = false;
					continue;
				}
				if (me.lo.x < m.hi.x && me.hi.x > m.lo.x && me.lo.y < m.hi.y && me.hi.y > m.lo.y) ok = false;
			}
			// 뒤쪽 지형이나 소품을 가리는 자리에는 낮은 장식만 놓는다.
			if (ok && h > 0.9f) {
				auto behind = [&](const Box& o) {
					return o.hi.z < z - 0.05f && o.lo.x < me.hi.x + 0.2f && o.hi.x > me.lo.x - 0.2f && o.hi.y > checkY + 0.3f && o.lo.y < checkY + h;
				};
				for (const Box& s : solids) if (behind(s)) { ok = false; break; }
				for (const Box& m : marks) if (ok && behind(m)) ok = false;
				if (!ok && attempt == 0) { kind = rng.Pick(kLowWeights, kKindCount); continue; }
			}
			if (!ok) return 0.0f;

			items.push_back({ kind, art.group, vec3(cx, y, z), vec2(w, h), rng.Unit() < 0.5f, art.footPad * h, openY, popUp });
			return sw;
		}
		return 0.0f;
	};
	// 한 줄씩 채우되 자리가 없으면 조금 옆에서 다시 시도한다.
	auto fillRow = [&](const float* weights, float a, float b, float y, float z, float gapMin, float gapMax) {
		float x = a + rng.Range(0.0f, gapMax);
		while (x < b) {
			float w = tryPlace(weights, x, y, z, b);
			x += (w > 0.0f) ? w + rng.Range(gapMin, gapMax) : 0.7f;
		}
	};

	const float pageTop = book.PageTop();

	// 넓은 발판의 뒷단은 3D 우회로이므로 낮은 꽃과 풀만 놓는다.
	for (const LevelBox& b : level.blocks) {
		vec3 lo = b.center - 0.5f * b.size, hi = b.center + 0.5f * b.size;
		if (hi.y <= pageTop + 0.01f || b.size.y > 2.0f + 1e-3f || b.material == "Wall") continue;
		if (b.size.x < 2.5f || b.size.z < 3.0f || lo.z > -1.5f) continue;
		fillRow(b.size.z >= 5.0f ? kLowWeights : kBackEdgeWeights, lo.x + 0.3f, hi.x - 0.3f, hi.y, lo.z + 0.3f, 0.6f, 2.2f);
	}

	// 무대와 배경판 사이에는 세 줄을 두고 뒷줄 장식일수록 크게 그린다.
	onPage = true;
	float bookBack = book.BackZ();
	fillRow(kBehindNearWeights, book.BookLeft() + 1.0f, book.BookRight() - 1.0f, pageTop, book.StageBack() - 1.0f, 1.2f, 3.5f);
	sizeScale = 1.2f;
	fillRow(kBehindFarWeights, book.BookLeft() + 1.0f, book.BookRight() - 1.0f, pageTop, book.StageBack() - 3.2f, 1.5f, 4.5f);
	sizeScale = 1.6f;
	fillRow(kHedgeWeights, book.BookLeft() + 1.0f, book.BookRight() - 1.0f, pageTop, bookBack + 0.8f, 0.0f, 1.2f);
	sizeScale = 1.0f;

	// 다리 사이의 이동 경로를 비우려고 이웃 발판까지 살핀다.
	popUp = true;
	float left = book.BookLeft() + 0.6f, right = book.BookRight() - 0.6f;
	auto gardenRow = [&](const float* weights, float depthOffset, bool front, float scale, float gap) {
		sizeScale = scale;
		for (float x = left + rng.Range(0.0f, gap); x < right;) {
			float back = 0.0f, near = 0.0f;
			for (const Box& s : solids) {
				if (s.hi.x < x - 5.0f || s.lo.x > x + 5.0f) continue;
				back = std::min(back, s.lo.z);
				near = std::max(near, s.hi.z);
			}
			float offset = depthOffset + rng.Range(-0.15f, 0.15f);
			float z = front ? near + offset : back - offset;
			float w = tryPlace(weights, x, pageTop, z, right);
			x += std::max(w, 0.35f) + rng.Range(gap * 0.5f, gap);
		}
	};
	sizeScale = 2.15f;
	fillRow(kCanopy, left, right, pageTop, bookBack + 0.35f, 0.05f, 0.65f);
	gardenRow(kCanopy, 4.0f, false, 1.7f, 0.9f);
	gardenRow(kShrubs, 2.15f, false, 1.7f, 0.45f);
	gardenRow(kFlowers, 0.95f, false, 1.55f, 0.35f);
	gardenRow(kFlowers, 0.85f, true, 1.15f, 0.75f);

	// 양끝 여백에는 넓은 정원을 두고, 플레이 구간의 앞쪽에는 낮은 풀만 둔다.
	sizeScale = 1.35f;
	for (float z : { -4.0f, -1.0f, 1.0f }) {
		fillRow(kShrubs, left, book.StageLeft() - 1.5f, pageTop, z, 0.25f, 0.8f);
		fillRow(kShrubs, book.StageRight() + 1.5f, right, pageTop, z, 0.25f, 0.8f);
	}

	// 바닥 뒷단의 꽃과 풀. 좁은 발판·선반·벽 뒤의 착지점 위에는 세우지 않는다.
	onPage = false;
	sizeScale = 1.30f;
	for (const LevelBox& b : level.blocks) {
		Box box = CenterBox(b.center, b.size);
		if (b.material != "Paper" || b.size.z < 4 || b.size.x < 5 || box.lo.y > pageTop + 0.01f || box.hi.y <= pageTop) continue;
		fillRow(kFlowers, box.lo.x + 0.35f, box.hi.x - 0.35f, box.hi.y, box.lo.z + 0.08f, 0.28f, 0.7f);
	}

	// 같은 그림끼리 묶어 그린다. 묶음 안에서는 뒤(z 작은 것)부터
	std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
		if (a.group != b.group) return a.group < b.group;
		return a.base.z < b.base.z;
	});
}

void StageDecor::Render(Camera* activeCamera) {
	if (!activeCamera || (items.empty() && blockShades.empty())) return;
	float c = CameraBlend(activeCamera);
	ViewTransition* view = activeCamera->gameObject->GetComponent<ViewTransition>();
	bool settled = (c == 0.0f || c == 1.0f) && (!view || !view->IsTransitioning());
	// 멈춘 시점에서는 모든 장식의 깊이 눌림이 같다. 한 번 올린 정점에 공통 행렬만 곱한다.
	mat4 common = settled ? ViewTransition::UnfoldMatrixFor(activeCamera, nullptr, 0, 0) : mat4(1.0f);
	if (!settled || c != cachedBlend) {
		batch.ClearVertices();
		batch.groups[sideShade].tint.a = 0.66f * (1.0f - c);
		batch.groups[contactShade].tint.a = 0.94f * smoothstep(0.82f, 1.0f, c);
		for (const ShadeStrip& strip : blockShades) {
			int group = strip.ground ? contactShade : sideShade;
			if (batch.groups[group].tint.a < 0.01f) continue;
			mat4 m = settled ? mat4(1) : ViewTransition::UnfoldMatrixFor(activeCamera, nullptr, strip.casterX.x, strip.casterX.y);
			vec3 a(m * vec4(strip.a, 1)), b(m * vec4(strip.b, 1)), offset(m * vec4(strip.outward, 0));
			// 타원 그림의 가장 짙은 곳(V=0.44)부터 투명한 곳까지 쓴다. PNG의 UV는 아래가 원점이다.
			batch.Quad(group, a, b, b + offset, a + offset, vec2(0.515f, 0.44f), vec2(0.515f, 0.44f),
				vec2(0.515f, 0.55f), vec2(0.515f, 0.55f));
		}
		for (const Item& it : items) {
			if (it.popUp && c == 0.0f) continue;
			float hw = 0.5f * it.size.x;
			float x0 = it.base.x - hw, x1 = it.base.x + hw;
			float growth = it.popUp ? c : 1.0f;
			float ground = mix(it.base.y, it.openY, c);
			float y0 = ground - it.footPad * growth;
			float y1 = y0 + it.size.y * growth;
			float z = it.base.z;
			if (!settled) {
				mat4 m = ViewTransition::UnfoldMatrixFor(activeCamera, nullptr, x0, x1);
				z = (m * vec4(it.base, 1.0f)).z;
			}
			if (c > 0.0f) {
				float x = it.base.x;
				float spread = hw * c;
				// 발밑에는 접촉 그림자를 깔고 큰 나무에만 A자 종이 받침을 단다.
				float depth = std::min(1.3f * spread, 1.45f);
				batch.Quad(shadeGroup, vec3(x - spread, ground, z - depth), vec3(x + spread, ground, z - depth),
					vec3(x + spread, ground, z + depth), vec3(x - spread, ground, z + depth),
					vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1));
				if (it.kind == 0 && it.openY < it.base.y) {
					float w = std::min(hw * 0.12f, 0.28f) * c, h = 1.35f * w;
					batch.Quad(tabGroup, vec3(x - w, ground, z + w), vec3(x + w, ground, z + w),
						vec3(x + 0.65f * w, ground + h, z), vec3(x - 0.65f * w, ground + h, z),
						vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1));
					batch.Quad(tabGroup, vec3(x - w, ground, z - w), vec3(x + w, ground, z - w),
						vec3(x + 0.65f * w, ground + h, z), vec3(x - 0.65f * w, ground + h, z),
						vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(0, 1));
				}
			}
			float u0 = it.flip ? 1.0f : 0.0f, u1 = 1.0f - u0;
			batch.Quad(it.group, vec3(x0,y0,z), vec3(x1,y0,z), vec3(x1,y1,z), vec3(x0,y1,z),
				vec2(u0,0), vec2(u1,0), vec2(u1,1), vec2(u0,1));
		}
		batch.Upload(!settled);
		cachedBlend = settled ? c : -1.0f;
	}
	batch.Draw(activeCamera, common, 0.27f * (1.0f - c));
}


void FrontBushes::Render(Camera* activeCamera) {
	if (!activeCamera || !book || !book->IsBuilt() || !strip || strip->height <= 0) return;
	if (group < 0) group = batch.AddGroup(strip->id, vec4(1.0f), 0.3f, true);

	// 카메라 각도에 맞춰 앞 수풀의 위치를 옮긴다.
	float c = CameraBlend(activeCamera);
	float bottom = mix(book->PageTop() - drop2D, book->OpenPageY(), c);
	float z = mix(book->FrontZ() + front2D, book->StageFront() + inset3D, c);
	float tileW = height * strip->width / strip->height;

	batch.ClearVertices();
	auto span = [&](float a, float b, float y, float h) {
		if (b - a < 0.3f || h <= 0.0f) return;
		batch.Quad(group, vec3(a, y, z), vec3(b, y, z), vec3(b, y + h, z), vec3(a, y + h, z),
			vec2(a / tileW, 0), vec2(b / tileW, 0), vec2(b / tileW, 1), vec2(a / tileW, 1));
	};
	float cur = book->BookLeft();
	for (BookBase::LowSpan r : book->LowSpans()) {
		span(cur, r.left - 0.15f, bottom, height);
		// 낮은 구간도 앞쪽 책장과 함께 펴져 3D에서는 같은 높이로 이어진다.
		float folded = book->PageTop() - book->curveDrop - book->pageThickness;
		span(r.left - 0.15f, r.right + 0.15f, mix(folded, book->OpenPageY(), c), c * height);
		cur = r.right + 0.15f;
	}
	span(cur, book->BookRight(), bottom, height);
	batch.Upload(true);

	// 책과 같은 순서로 펼친다.
	batch.Draw(activeCamera, ViewTransition::UnfoldMatrixFor(activeCamera, gameObject, book->BookLeft(), book->BookRight()));
}
