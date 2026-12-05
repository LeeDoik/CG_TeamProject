#pragma once
#include <string>
#include <vector>
#include <gl/glm/glm.hpp>
#include "Component.h"
#include "AppContext.h"
using namespace std;
using namespace glm;

// UTF-8 레벨을 줄마다 읽는다. 블록 좌표는 중심, 시작점과 소품의 y는 바닥 기준이다.
// 같은 설정이 여러 번 나오면 마지막 값을 쓰고 잘못된 줄만 건너뛴다.

// block, spike: 중심과 크기
struct LevelBox {
	vec3 center;
	vec3 size;			// w h d
	string material;	// 재질 이름. 비어 있으면 기본 재질(Paper)
	int line;			// 진단과 오브젝트 이름에 쓸 원본 줄 번호
};

// mover: 위치 = center + amplitude × sin(2π t / period)
struct LevelMover {
	vec3 center;
	vec3 size;
	string material;
	vec3 amplitude;		// (ax, ay, az)
	float period;		// 주기(초)
	int line;
};

// worm: x ± range를 speed로 왕복
struct LevelWorm {
	vec3 position;		// 바닥(발) 기준
	float range;
	float speed;
	int line;
};

// checkpoint, fragment: 위치만 있다
struct LevelPoint {
	vec3 position;		// 바닥(발) 기준
	int line;
};

// lamp: 점광원
struct LevelLamp {
	vec3 position;		// 바닥(발) 기준
	float brightness;	// 점광원의 세기
	int line;
};

// hint: 플레이어 x가 xStart~xEnd 안에 있을 때 보여 줄 문장
struct LevelHint {
	float xStart;
	float xEnd;
	string text;		// 표시할 UTF-8 원문
	int line;
};

// 레벨 파일 하나를 읽은 결과
struct LevelData {
	string file;			// 읽은 파일 경로

	string name;			// name: 스테이지 이름 (UTF-8)
	string subtitle;		// 장 리본에 표시할 부제
	int page = 0;			// page: 조각 번호 (0이면 파일에 없음)
	string next;			// 현재 레벨 기준 다음 파일 이름. 비어 있으면 마지막 장이다.
	string theme;			// theme: day, afternoon, sunset, night
	bool hasKillY = false;
	float killY = 0.0f;		// killY: 낙사 높이
	bool hasStart = false;
	vec3 start{ 0.0f };		// start: 시작 위치(발 기준)

	vector<LevelBox> blocks;
	vector<LevelBox> spikes;
	vector<LevelMover> movers;
	vector<LevelWorm> worms;
	vector<LevelPoint> checkpoints;
	vector<LevelPoint> fragments;
	vector<LevelLamp> lamps;
	vector<LevelHint> hints;
};

// 각 장의 Level 오브젝트에서 낙사 높이와 힌트, 다음 장 정보를 찾는다.
class LevelInfo : public Component {
public:
	LevelData data;
	vector<Object*> objects;	// 장 교체 시 지울 오브젝트 목록. Level 자신도 포함한다.
};

class LevelLoader {
public:
	int skippedLines = 0;	// 마지막 Parse에서 건너뛴 잘못된 줄 수

	// 파일을 읽고 장면을 만든다. 열지 못하면 false를 돌려준다.
	bool Load(AppContext& ctx, const string& file);

	// 잘못된 줄은 위치와 이유를 출력하고 건너뛴다.
	bool Parse(const string& file, LevelData& level);

	// 장면을 만들고 start가 있으면 플레이어를 그 위치로 옮긴다.
	void Build(AppContext& ctx, const LevelData& level);
};
