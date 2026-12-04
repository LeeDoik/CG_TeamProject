#include "TitleBook.h"
#include "ArtAssets.h"
#include "Texture.h"
#include <gl/glm/gtc/matrix_transform.hpp>
#include <gl/glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

extern std::map<std::string, GLuint> shaders;
using namespace glm;

namespace {
constexpr float width = 9.8f, depth = 12.7f;
enum Surface { Desk, BackCover, PageBlock, ClothSpine, FrontCover, Leaf };
struct Vertex {
	vec3 position, normal;
};

// 모서리가 둥근 판 하나를 표지·단면·속지가 함께 쓴다. 좌표 범위는 각 축 -0.5~0.5.
std::vector<Vertex> Plate() {
	std::vector<vec2> rim;
	for (int corner = 0; corner < 4; ++corner) {
		const float a = radians(90.0f * corner);
		const vec2 center = vec2(std::cos(a + radians(45.0f)) > 0 ? 0.479f : -0.479f,
								 std::sin(a + radians(45.0f)) > 0 ? 0.484f : -0.484f);
		for (int step = 0; step <= 5; ++step) {
			const float b = a + radians(18.0f * step);
			rim.push_back(center + vec2(0.021f * std::cos(b), 0.016f * std::sin(b)));
		}
	}
	std::vector<Vertex> vertices;
	auto triangle = [&](vec3 a, vec3 b, vec3 c, vec3 normal) {
		for (vec3 p : {a, b, c})
			vertices.push_back({p, normal});
	};
	for (size_t i = 0; i < rim.size(); ++i) {
		const vec2 a = rim[i], b = rim[(i + 1) % rim.size()];
		const vec3 topA(a.x, 0.5f, a.y), topB(b.x, 0.5f, b.y);
		const vec3 lowA(a.x, -0.5f, a.y), lowB(b.x, -0.5f, b.y);
		triangle({0, 0.5f, 0}, topB, topA, {0, 1, 0});
		triangle({0, -0.5f, 0}, lowA, lowB, {0, -1, 0});
		const vec3 outward = normalize(vec3(b.y - a.y, 0, a.x - b.x));
		triangle(lowA, topA, topB, outward);
		triangle(lowA, topB, lowB, outward);
	}
	return vertices;
}

mat4 Slab(vec3 center, vec3 size) { return scale(translate(mat4(1), center), size); }

// 축은 책등을 따라가는 +z. 양의 각도로 오른쪽 끝이 먼저 들려 왼쪽으로 넘어간다.
mat4 AroundSpine(vec3 hinge, float angle) {
	return translate(mat4(1), hinge) * rotate(mat4(1), angle, vec3(0, 0, 1)) * translate(mat4(1), -hinge);
}
} // namespace

TitleBook::TitleBook() = default;

TitleBook::~TitleBook() {
	if (vbo) glDeleteBuffers(1, &vbo);
	if (vao) glDeleteVertexArrays(1, &vao);
}

void TitleBook::Load() {
	program = shaders.at("TitleBook");
	const auto plate = Plate();
	vertices = static_cast<GLsizei>(plate.size());
	glGenVertexArrays(1, &vao);
	glGenBuffers(1, &vbo);
	glBindVertexArray(vao);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, plate.size() * sizeof(Vertex), plate.data(), GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
						  reinterpret_cast<void*>(offsetof(Vertex, normal)));
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
	modelLoc = glGetUniformLocation(program, "model");
	vpLoc = glGetUniformLocation(program, "viewProjection");
	surfaceLoc = glGetUniformLocation(program, "surface");
	hingeLoc = glGetUniformLocation(program, "hinge");
	glUseProgram(program);
	glUniform1i(glGetUniformLocation(program, "coverArt"), 0);
	glUniform1i(glGetUniformLocation(program, "paperStock"), 1);
	glUniform2f(glGetUniformLocation(program, "coverSize"), width, depth);
	cover = ArtAssets::Load("UI/front_cover.jpg", false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
	vec4 tint;
	ArtAssets::BookTexture("page", paper, tint);
	stagePrograms[0] = shaders.at("Standard");
	stagePrograms[1] = shaders.at("Sprite");
	for (int i = 0; i < 2; ++i)
		boundsLoc[i] = glGetUniformLocation(stagePrograms[i], "titleBounds");
}

TitleBook::Framing TitleBook::Frame(float time, float idle, float aspect) {
	const float pan = smoothstep(0.0f, 1.30f, time);
	const float breathe = std::sin(idle * 0.72f) * (1.0f - pan);
	float pitch = radians(mix(54.0f + 0.65f * breathe, 33.0f, pan));
	float yaw = radians(mix(-16.0f + 0.65f * breathe, -6.0f, pan));
	float fit = (16.0f / 9.0f) / aspect;
	vec3 focus = mix(vec3(4.85f, -0.90f, 0.70f), vec3(0.0f, 0.65f, 0.0f), pan);
	// 앞표지부터 마지막 속지까지, 세로로 선 모서리가 렌즈 안에 머물도록 높이와 화각을 잠시 넓힌다.
	const float lift = smoothstep(0.18f, 0.62f, time) * (1.0f - smoothstep(1.40f, 1.82f, time));
	focus.y += 2.10f * lift;
	return {focus,
			{std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)},
			mix(27.0f, 21.8f, pan),
			(mix(8.15f, 7.82f, pan) + 1.72f * lift) * std::max(1.0f, fit),
			-0.445f * (1.0f - pan) * std::min(fit, 1.0f)};
}

float TitleBook::Tableau(float time) { return 1.0f - smoothstep(1.91f, 2.54f, time); }

void TitleBook::Draw(const mat4& viewProjection, float time, float idle) const {
	const float tableau = Tableau(time);
	if (tableau <= 0.0f) return;
	const float motion = smoothstep(0.14f, 1.46f, time);
	const float angle = radians(mix(0.32f + 0.19f * std::sin(idle * 0.72f), 179.2f, motion));
	const vec3 hinge(0, pageY + 0.23f - 0.52f * motion, 0);
	glUseProgram(program);
	glUniformMatrix4fv(vpLoc, 1, GL_FALSE, value_ptr(viewProjection));
	glUniform3f(hingeLoc, hinge.x, hinge.y, angle);
	if (cover) cover->Bind(0);
	if (paper) paper->Bind(1);
	glActiveTexture(GL_TEXTURE0);
	glBindVertexArray(vao);
	auto draw = [&](Surface surface, const mat4& model) {
		glUniform1i(surfaceLoc, surface);
		glUniformMatrix4fv(modelLoc, 1, GL_FALSE, value_ptr(model));
		glDrawArrays(GL_TRIANGLES, 0, vertices);
	};
	draw(Desk, Slab({0, -2.00f, 0}, {430.0f, 0.10f, 430.0f}));
	draw(BackCover, Slab({width * 0.5f, -1.84f, 0}, {width, 0.19f, depth}));
	draw(PageBlock, Slab({width * 0.5f, -1.375f, 0}, {width - 0.23f, 0.75f, depth - 0.30f}));
	draw(ClothSpine, Slab({0.025f, -1.37f, 0}, {0.30f, 1.01f, depth - 0.08f}));
	for (int sheet = 0; sheet < 3; ++sheet) {
		const float delay = 0.14f * sheet;
		const float q = smoothstep(0.34f + delay, 1.49f + delay, time);
		const vec3 fold(0.09f, pageY + 0.16f - 0.05f * sheet - 0.39f * q, 0);
		mat4 leaf = AroundSpine(fold, radians((178.6f - 1.3f * sheet) * q));
		draw(Leaf, leaf * Slab(fold + vec3((width - 0.30f) * 0.5f, 0, 0), {width - 0.30f, 0.025f, depth - 0.32f}));
	}
	draw(FrontCover,
		 AroundSpine(hinge, angle) * Slab(hinge + vec3(width * 0.5f, 0.095f, 0), {width, 0.19f, depth}));
	glBindVertexArray(0);
}

void TitleBook::SetStageBounds(float time) const {
	const float rise = smoothstep(stageStart, 1.88f, time);
	// 하늘판이 원래 z로 물러나는 동안 뒤 절단면도 함께 물린다.
	const float backDepth = mix(39.0f, 6.12f, Tableau(time));
	// 실제 레벨의 첫 구간만 제본된 종이 위에 얹는다. 입장 후의 월드 패스는 가장자리를 자르지 않는다.
	for (int i = 0; i < 2; ++i) {
		glUseProgram(stagePrograms[i]);
		glUniform4f(boundsLoc[i], 9.45f, backDepth, mix(0.008f, 1.0f, rise), pageY - 0.03f);
	}
	for (int i = 0; i < 5; ++i)
		glEnable(GL_CLIP_DISTANCE0 + i);
}

void TitleBook::ClearStageBounds() const {
	for (int i = 0; i < 5; ++i)
		glDisable(GL_CLIP_DISTANCE0 + i);
	for (int i = 0; i < 2; ++i) {
		glUseProgram(stagePrograms[i]);
		glUniform4f(boundsLoc[i], 0, 0, 1, 0);
	}
}

void TitleBook::Capture(int width, int height) {
	if (!captured) {
		captured = std::make_unique<Texture>();
		glGenTextures(1, &captured->id);
	}
	captured->Bind();
	if (captured->width != width || captured->height != height) {
		captured->width = width;
		captured->height = height;
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	}
	glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
}
