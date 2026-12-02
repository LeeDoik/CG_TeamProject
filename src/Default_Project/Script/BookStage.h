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

// ======================================================================
//  책 무대 그림 (비주얼 다듬기: 2026-12-01 주인 피드백 "화면 아래가 허전하다, 컨셉 시안보다 허접하다")
//
//  [AI 작성, 담당자 검토·설명] 2026-12-01  기록: docs/AI_활용_기록.md
//
//  컨셉 시안(art_preview/map_concept 02~05)처럼 펼친 책 위에 종이 무대가 서 있게 한다.
//  그림만 더한다. 충돌·물리·게임 규칙·레벨 파일 형식은 그대로이고, 장면 오브젝트 수도 그대로다
//  (모두 "Level" 오브젝트에 붙는 컴포넌트. LevelLoader AddLevelArt가 붙인다).
//
//  Level 오브젝트에 붙는 순서 = 그리는 순서 (책 다음에 배경판):
//   1. BookBase    펼친 책: 종이 면, 앞 가장자리가 둥글게 내려가는 곳, 책장 단면, 표지, 책상
//   2. FootShadow  3D에서 플레이어·책벌레 발밑 그림자
//   3. StageDecor  블록 뒤쪽 가장자리·무대 뒤에 세우는 종이 나무·수풀·꽃·풀 (충돌 없음)
//   4. FrontBushes 책 앞 가장자리의 수풀 띠 (theme 배경 폴더의 front.png)
//  모두 Sprite 셰이더(조명 없이 그림 색 그대로)로 그리고, 같은 그림끼리 묶어 한 번에 그린다(PaperBatch).
//  Level 오브젝트에 SpriteRenderer(BookBase가 상속)가 있어서 DrawScene의 스프라이트 묶음 맨 앞(z -100)에서 그려진다
//  → 블록(불투명) 다음, 캐릭터·책벌레·가시 같은 스프라이트보다 먼저.
//
//  2D에서 장식이 플레이어·가시를 가리지 않는 이유:
//   이 그림들은 깊이 당기기(SpriteRenderer::depthPull2D)를 하지 않고 실제 깊이(책 펼침 눌림만)로 그린다.
//   플레이어·가시 등은 2D에서 카메라 쪽으로 당긴다. 책벌레는 장식과 같은 깊이 규칙을 따른다.
//
//  책 펼침 연출: 책(BookBase·FrontBushes)은 Level의 UnfoldLayer(order 0, 가장 먼저 펼침)를 따르고,
//  장식은 기본 규칙(플레이어와 x로 가까운 것부터)으로 자기 x 범위의 블록과 같이 눌리고 펼쳐진다.
//  2D에서는 모두 플레이어 깊이 쪽으로 납작하게 눌려 블록과 앞뒤 순서가 같다.
// ======================================================================

// 종이 사각형(삼각형 두 장) 여러 장을 그림별로 묶어 그린다. Sprite 셰이더와 같은 정점 형식(위치 3 + UV 2)
class PaperBatch {
public:
	struct Vertex { vec3 pos; vec2 uv; };
	struct Group {
		GLuint texture = 0;
		vec4 tint = vec4(1.0f);
		float alphaCutoff = 0.1f;
		float paperRim = 0.0f; // 나무와 수풀 그림만 오림 여백을 둔다.
		bool depthWrite = true;
		bool overlay = false;		// 아래 면에 붙여 그리는 그림(실밥, 그림자): 깊이를 조금 당겨(glPolygonOffset) 같은 면과 겹쳐 깜빡이지 않게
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
	// a → b → c → d 순서로 도는 사각형 (a 왼쪽 아래, b 오른쪽 아래, c 오른쪽 위, d 왼쪽 위처럼)
	void Quad(int group, vec3 a, vec3 b, vec3 c, vec3 d, vec2 ua, vec2 ub, vec2 uc, vec2 ud);
	void ClearVertices();				// 묶음은 두고 정점만 비운다 (매 프레임 다시 채우는 그림)
	void Upload(bool everyFrame);		// 정점을 GPU 버퍼로 보낸다
	void Draw(Camera* camera, const mat4& model, float castOpacity = 0.0f);	// model: 책 펼침 눌림 행렬 (정점은 월드 좌표)
	size_t QuadCount() const;

private:
	GLuint vao = 0;
	GLuint vbo = 0;
	size_t uploaded = 0;
};

// 1. 펼친 책 (레벨 전체 아래)
//  - 크기는 레벨 블록 범위로 정한다: 가로는 맨 왼쪽·오른쪽 블록에서 margin만큼, 앞은 무대 앞 끝에서 flatFront + curveDepth, 뒤는 backZ(가까운 배경판).
//  - 종이 면 높이(pageTop) = 바닥 발판(높이 2칸 이하 블록) 아랫면 중 가장 넓게 깔린 높이 → 지금 레벨 넷 모두 y -1. 발판이 종이 위에 놓인다.
//  - 앞 가장자리는 펼친 책장처럼 둥글게 curveDrop만큼 내려가 책장 단면으로 이어진다.
//    2D(정면 직교)에서는 평평한 종이 면이 보이지 않으므로, 이 둥근 부분이 화면 아래에 종이 띠로 보이고 그 아래로 책장 단면·표지가 채운다.
//  - 3D에서는 장식용 책을 낮추고 실제 바닥 블록의 x·z 외곽에만 종이 단면을 세운다.
//    발판 사이와 앞뒤는 같은 높이의 책이 보인다. 낮은 가시밭 앞의 책장 띠는 접을 때에만 낮춰 2D에서도 보이게 한다.
//  - 책 아래·바깥은 책상(table) 면으로 채운다.
class BookBase : public SpriteRenderer {
public:
	// 수치(칸). 2D 화면 세로 11.2칸, 바닥(y 0)에 섰을 때 화면 아래 끝이 y -4.0이다
	float margin = 12.0f;			// 블록 양 끝에서 책 끝까지. 2D 화면 가로 절반(약 10칸)보다 넓어 2D에서는 책 끝이 보이지 않는다
	float backZ = -14.0f;			// 책 뒤 끝 = 가까운 배경판(near) 깊이. 3D에서 종이 면과 배경판 사이에 틈이 없다
	float flatFront = 1.2f;			// 무대 앞 끝(블록 앞면 중 가장 앞)에서 평평한 종이가 이어지는 길이
	float curveDepth = 1.3f;		// 둥글게 내려가는 구간의 앞뒤 길이
	float curveDrop = 1.35f;		// 둥글게 내려가는 높이 = 2D 화면의 종이 띠 높이
	float pageThickness = 1.15f;	// 그 아래 책장 단면 높이
	float coverThickness = 0.5f;	// 표지 두께
	float coverLip = 0.25f;			// 표지가 책장보다 튀어나온 폭
	float pageTile = 4.0f;			// 종이 그림 한 장이 덮는 월드 크기(칸). 아래 넷은 manifest world_size_cells 가로
	float edgeTile = 4.0f;			// 책장 단면 그림 한 장의 가로 길이(칸)
	float coverTile = 4.0f;			// 표지 단면 그림 한 장의 가로 길이(칸)
	float stitchTile = 4.0f;		// 실밥(점선) 그림 한 장의 가로 길이(칸)
	float stitchWidth = 0.25f;		// 실밥 띠 폭(칸). 그림 위아래가 투명한 여백이라 점선은 가운데 0.05칸쯤
	float stitchDrop = 0.88f;		// 실밥이 둥근 가장자리의 어디쯤(내려간 높이 비율)에 있나
	float recess = 3.5f;          // 3D 지형과 뒷종이 사이 높이. 모든 빈 곳에서 같다

	void Build(const LevelData& level);
	void Render(Camera* activeCamera) override;

	// 다른 그림(장식·앞 수풀·그림자)이 쓰는 값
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
	// 낮은 가시밭을 정면에서도 볼 수 있게 접힌 책의 앞 가장자리만 낮추는 x 구간
	struct LowSpan { float left, right, back; };
	const vector<LowSpan>& LowSpans() const { return lowSpans; }

private:
	bool built = false;
	float pageTop = -1.0f;
	float stageLeft = 0.0f, stageRight = 0.0f, stageFront = 0.0f, stageBack = 0.0f;
	float x0 = 0.0f, x1 = 0.0f;
	float flatEnd = 0.0f, frontZ = 0.0f, pageBottom = 0.0f, coverBottom = 0.0f;
	vector<vec2> profile;		// 종이 면 단면 (z, y): 뒤 끝 → 평평한 끝 → 둥글게 내려가 앞 끝
	float openPageY = -1.0f;
	vector<LowSpan> lowSpans;
	PaperBatch lowBackdrop;      // 정면에서 가시 뒤로 보이는 책장; 펼치면 밑종이 높이로 접힌다
	PaperBatch lowPage;          // 접을 때 낮아지는 앞 가장자리
	PaperBatch footings;         // 바닥 블록을 받치는 노출 단면 (게임 충돌에는 쓰지 않는다)
	PaperBatch batch;
};

// 2. 발밑 그림자 (기획서 4.1 3D 표 "발밑에 반투명 그림자")
//  플레이어·살아 있는 책벌레의 발 아래 가장 가까운 바닥 윗면(블록·움직이는 발판)에 동그란 그림자를 깐다.
//  높이(발 - 바닥)가 높을수록 작고 옅어진다. 진하기에 카메라가 3D인 정도(GetCameraBlend)를 곱해 2D에서는 보이지 않는다.
//  그림자가 바닥 블록 밖으로 나가는 부분은 그 블록 윗면 안으로 잘라 허공에 뜨지 않게 한다.
class FootShadow : public SpriteRenderer {
public:
	float playerSize = 1.2f;	// 바닥에 섰을 때 그림 가로(칸). shadow_blob은 가운데 67%만 보여서 보이는 폭 약 0.8 (플레이어 폭 0.7)
	float wormSize = 0.95f;		// 보이는 폭 약 0.64 (책벌레 폭 0.6)
	float depthRatio = 1.5f;	// 그림 세로(바닥에서는 앞뒤 길이) / 가로. 그림의 납작한 타원(가로:세로 = 6:1)이 바닥에서 2:1로 보이게 늘린다
	float maxAlpha = 1.0f;		// 바닥에 섰을 때 진하기 배율 (그림 가운데 알파가 이미 0.45)
	float fadeHeight = 4.0f;	// 발이 바닥에서 이만큼 떨어지면 사라진다
	float farScale = 0.5f;		// fadeHeight에서 크기 배율

	void Render(Camera* activeCamera) override;

private:
	PaperBatch batch;
	PlayerController* player = nullptr;
};

// 3. 무대 장식 (충돌 없음). 레벨 이름을 씨앗으로 한 정해진 무작위라 같은 레벨은 언제나 같은 자리에 선다.
//  - 블록 윗면 뒤쪽 가장자리: 깊이 3칸 이상이고 뒤쪽 끝이 기본 줄(z 0)에서 1.5칸 넘게 떨어진 블록만. 플레이어가 서는 곳보다 뒤라 3D에서 가리지 않는다
//  - 무대 뒤와 양끝은 나무·수풀, 앞과 발판 뒷단은 꽃·풀·돌·버섯. 추가한 장식은 접을 때 눕힌다
//  피하는 것: 가시·깃발·조각·등불·책벌레 왕복 구간·시작 위치 근처(x), 블록·움직이는 발판이 지나가는 상자와 겹치는 자리,
//  3D에서 장식 뒤에 블록·발판·소품이 있어 가릴 수 있는 자리(키 큰 장식만 뺀다)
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

// 4. 책 앞 가장자리 수풀 띠 (Backgrounds/<theme>/front.png, 가로로 되풀이)
//  2D: 책장 단면 앞에 서서 화면 맨 아래 종이 띠를 덮는다(윗변 = 종이 면 높이 → 발판 앞면을 가리지 않는다).
//  3D: 무대 앞 평평한 종이 면 위에 선다(컨셉 03·05처럼 무대 앞의 낮은 수풀).
//  전환 중에는 카메라가 3D인 정도(GetCameraBlend)로 두 배치를 섞는다(BackdropLayer와 같은 방식). 접힌 앞 띠는 낮은 가시밭에서만 끊긴다.
class FrontBushes : public SpriteRenderer {
public:
	float height = 2.0f;		// 그림(캔버스) 높이(칸). 윗절반은 투명이라 수풀은 아래 1칸쯤. 그림 한 장 가로 = height × 4
	float drop2D = 1.0f;		// 2D 띠 아랫변 = 종이 면 - drop2D → 수풀 윗선이 종이 면 높이(발판 아랫면)쯤이라 발판을 가리지 않는다
	float inset3D = 0.45f;		// 3D: 무대 앞 끝에서 이만큼 앞에 선다
	float front2D = 0.08f;		// 2D: 책장 단면에서 이만큼 앞에 선다

	BookBase* book = nullptr;
	Texture* strip = nullptr;	// front.png (가로 REPEAT). 없으면 그리지 않는다
	void Render(Camera* activeCamera) override;

private:
	PaperBatch batch;
	int group = -1;
};
