#pragma once
#include "SpriteRenderer.h"
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
#include <string>
#include <vector>
using namespace std;
using namespace glm;

struct LevelData;
class Camera;
class Texture;
class PlayerController;

// 무대 장식은 Level에 붙인 순서대로 실제 깊이에 그린다.

// 같은 텍스처를 쓰는 종이 사각형을 한 묶음으로 그린다.
class PaperBatch {
public:
	struct Vertex { vec3 pos; vec2 uv; };
	struct Group {
		GLuint texture = 0;
		vec4 tint = vec4(1.0f);
		float alphaCutoff = 0.1f;
		float paperRim = 0.0f; // 나무와 수풀 그림만 오림 여백을 둔다.
		bool depthWrite = true;
		bool overlay = false;		// 실밥과 그림자가 바닥과 겹치지 않게 깊이에 오프셋을 준다.
		vector<Vertex> vertices;	// 삼각형 목록
		GLint first = 0;			// Upload 뒤 버퍼 안 위치
		GLsizei count = 0;
	};
	vector<Group> groups;

	PaperBatch() = default;
	PaperBatch(const PaperBatch&) = delete;
	PaperBatch& operator=(const PaperBatch&) = delete;
	~PaperBatch();

	int AddGroup(GLuint texture, vec4 tint, float alphaCutoff, bool depthWrite, bool overlay = false);
	// 꼭짓점은 사각형 둘레를 따라 a, b, c, d 순서로 받는다.
	void Quad(int group, vec3 a, vec3 b, vec3 c, vec3 d, vec2 ua, vec2 ub, vec2 uc, vec2 ud);
	void ClearVertices();				// 텍스처 묶음을 남기고 정점만 비운다.
	void Upload(bool everyFrame);		// 정점 버퍼 갱신
	void Draw(Camera* camera, const mat4& model, float castOpacity = 0.0f);	// 정점은 월드 좌표이며 model은 책 펼침 행렬이다.
	size_t QuadCount() const;

private:
	GLuint vao = 0;
	GLuint vbo = 0;
	size_t uploaded = 0;
};

// 레벨 바닥 아래의 책장과 표지. 접으면 앞 가장자리가 정면에서 종이 띠처럼 보인다.
class BookBase : public SpriteRenderer {
public:
	// 길이 단위는 월드 한 칸이다.
	float margin = 12.0f;			// 블록 양끝에서 책 끝까지의 여백
	float backZ = -14.0f;			// 책 뒤쪽이 맞닿는 배경판의 z 좌표
	float flatFront = 1.2f;			// 무대 앞쪽의 평평한 종이 길이
	float curveDepth = 1.3f;		// 둥글게 내려가는 구간의 앞뒤 길이
	float curveDrop = 1.35f;		// 정면에서 보이는 종이 띠의 높이
	float pageThickness = 1.15f;	// 그 아래 책장 단면 높이
	float coverThickness = 0.5f;	// 표지 두께
	float coverLip = 0.25f;			// 표지가 책장보다 튀어나온 폭
	float pageTile = 4.0f;			// 종이 타일 한 장이 덮는 길이
	float edgeTile = 4.0f;			// 단면 타일의 가로 길이
	float coverTile = 4.0f;			// 표지 타일의 가로 길이
	float stitchTile = 4.0f;		// 실밥 한 무늬의 가로 길이
	float stitchWidth = 0.25f;		// 투명 여백을 포함한 실밥 띠 폭
	float stitchDrop = 0.88f;		// 둥근 가장자리에서 실밥이 내려간 높이 비율
	float recess = 3.5f;          // 펼친 지형에서 밑종이까지의 높이 차

	void Build(const LevelData& level);
	void Render(Camera* activeCamera) override;

	// 장식과 그림자 배치에 쓰는 무대 경계
	bool IsBuilt() const { return built; }
	float PageTop() const { return pageTop; }
	float StageFront() const { return stageFront; }		// 블록 앞면 중 가장 앞 z
	float StageBack() const { return stageBack; }		// 블록 뒷면 중 가장 뒤 z
	float StageLeft() const { return stageLeft; }
	float StageRight() const { return stageRight; }
	float BookLeft() const { return x0; }
	float BookRight() const { return x1; }
	float FrontZ() const { return frontZ; }				// 책장 단면(앞면) z
	float BackZ() const { return backZ; }					// 책 뒤 끝 z
	float OpenPageY() const { return openPageY; }
	// 접힌 앞 가장자리를 낮출 가시밭의 x 구간
	struct LowSpan { float left, right, back; };
	const vector<LowSpan>& LowSpans() const { return lowSpans; }

private:
	bool built = false;
	float pageTop = -1.0f;
	float stageLeft = 0.0f, stageRight = 0.0f, stageFront = 0.0f, stageBack = 0.0f;
	float x0 = 0.0f, x1 = 0.0f;
	float flatEnd = 0.0f, frontZ = 0.0f, pageBottom = 0.0f, coverBottom = 0.0f;
	vector<vec2> profile;		// 뒤에서 앞 가장자리까지의 단면 (z, y)
	float openPageY = -1.0f;
	vector<LowSpan> lowSpans;
	PaperBatch lowBackdrop;      // 정면에서는 가시 뒤를 채우고 펼치면 밑종이까지 내려간다.
	PaperBatch lowPage;          // 접을 때 낮아지는 앞 가장자리
	PaperBatch footings;         // 바닥 블록을 받치는 노출 단면 (게임 충돌에는 쓰지 않는다)
	PaperBatch batch;
};

// 플레이어와 책벌레의 발밑 그림자를 가장 가까운 바닥 윗면 안에 그린다.
class FootShadow : public SpriteRenderer {
public:
	float playerSize = 1.2f;	// 투명 여백을 포함한 가로 길이(칸)
	float wormSize = 0.95f;		// 그림자에서 실제로 보이는 폭은 약 0.64칸
	float depthRatio = 1.5f;	// 바닥에 그린 타원이 2:1로 보이게 깊이 방향을 늘린다.
	float maxAlpha = 1.0f;		// 바닥에 섰을 때의 불투명도 배율
	float fadeHeight = 4.0f;	// 발이 바닥에서 이만큼 떨어지면 사라진다
	float farScale = 0.5f;		// fadeHeight에서 크기 배율

	void Render(Camera* activeCamera) override;

private:
	PaperBatch batch;
	PlayerController* player = nullptr;
};

// 레벨 이름을 시드로 삼아 발판과 소품을 가리지 않는 자리에 장식을 놓는다.
class StageDecor : public SpriteRenderer {
public:
	struct Item {
		int kind;			// 0 나무, 1 수풀, 2 꽃, 3 풀, 4 돌, 5 버섯
		int group;			// PaperBatch 묶음 (그림)
		vec3 base;			// 아래 가운데 (월드)
		vec2 size;			// 가로·세로(칸)
		bool flip;
		float footPad;       // 그림 아래 투명 여백의 월드 높이
		float openY;         // 3D에서 펼친 밑동 높이
		bool popUp;          // 책을 펼칠 때만 일어서는 장식
	};
	vector<Item> items;

	void Build(const LevelData& level, const BookBase& book, const string& folder);
	void Render(Camera* activeCamera) override;

private:
	PaperBatch batch;
	float cachedBlend = -1.0f;
	int shadeGroup = -1, tabGroup = -1, sideShade = -1, contactShade = -1;
	struct ShadeStrip {
		vec3 a, b, outward; // 짙은 쪽의 두 꼭짓점과 옅은 쪽까지의 벡터
		vec2 casterX;       // 그림자를 드리운 블록과 같은 순서로 책을 펼친다.
		bool ground;
	};
	vector<ShadeStrip> blockShades;
	void BuildBlockShades(const LevelData& level);
};

// 책 앞 수풀은 2D에서는 책장 단면에, 3D에서는 무대 앞 종이 위에 선다.
class FrontBushes : public SpriteRenderer {
public:
	float height = 2.0f;		// 투명한 윗절반을 포함한 캔버스 높이(칸)
	float drop2D = 1.0f;		// 접힌 수풀이 발판을 가리지 않도록 내리는 거리
	float inset3D = 0.45f;		// 펼친 무대 앞면과의 간격
	float front2D = 0.08f;		// 접힌 책장 앞면과의 간격

	BookBase* book = nullptr;
	Texture* strip = nullptr;	// front.png (가로 REPEAT). 없으면 그리지 않는다
	void Render(Camera* activeCamera) override;

private:
	PaperBatch batch;
	int group = -1;
};
