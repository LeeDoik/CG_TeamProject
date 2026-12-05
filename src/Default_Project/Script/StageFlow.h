#pragma once
#include "Component.h"
#include <set>
#include <string>
#include <vector>
using namespace std;

class Object;
class BoxCollider;
class LevelInfo;
class PlayerController;
class PlayerHealth;
class DimensionSwitch;
class PlayerSpriteAnimator;
class ViewTransition;

// 장 진행 상태
enum class StageState {
	Playing,	// 플레이 중
	Cleared,	// 클리어 표시 후 다음 장을 기다리는 상태
	Loading,	// 새 지형과 충돌체의 등록을 기다리는 상태
	Ending		// 마지막 장의 조각 수집 완료
};

// Stage는 장이 바뀌어도 남아 모은 조각과 플레이 시간을 보관한다.
class StageFlow : public Component {
public:
	float clearWait = 2.0f;		// 클리어 표시 시간(초)
	int totalPages = 4;			// 전체 페이지 조각 수

	bool RestartCurrentLevel();
	void Start() override;
	void Update(float deltaTime) override;

	bool IsStopped() const { return state != StageState::Playing; }	// 클리어 대기부터 새 장이 준비될 때까지, 또는 엔딩에서 월드를 멈춘다.

	// UI는 횟수 변화를 보고 장 시작과 클리어를 표시한다.
	StageState GetState() const { return state; }
	bool IsEnding() const { return state == StageState::Ending; }			// 엔딩 화면을 띄울 때

	const LevelInfo* GetCurrentLevel() const { return level; }
	int GetStageStartCount() const { return stageStartCount; }		// 첫 장을 포함한 시작 횟수
	float GetStageTime() const { return stageTime; }				// 장 시작 후 경과 시간(초)
	int GetPage() const { return page; }							// 현재 장의 페이지 번호
	string GetStageName() const { return stageName; }				// 레벨 파일에서 읽은 이름(UTF-8)
	string GetSubtitle() const { return subtitle; }					// 장 리본에 쓸 영문 부제

	int GetClearCount() const { return clearCount; }				// 클리어 연출 횟수
	float GetClearWaitLeft() const { return clearWaitLeft; }		// Cleared일 때 다음 레벨까지 남은 시간(초)
	int GetLevelChangeCount() const { return levelChangeCount; }	// 책장 넘김 횟수

	int GetCollectedPages() const { return static_cast<int>(collectedPages.size()); }	// 중복을 뺀 페이지 수
	int GetTotalPages() const { return totalPages; }
	float GetPlayTime() const { return playTime; }					// 엔딩까지 누적한 플레이 시간(초)

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	ViewTransition* view = nullptr;
	PlayerController* player = nullptr;
	PlayerHealth* health = nullptr;			// 다음 스테이지에서 HP 3·체크포인트 초기화
	DimensionSwitch* dimension = nullptr;	// 다음 스테이지에서 게이지 100%
	PlayerSpriteAnimator* animator = nullptr;	// 클리어 그림
	BoxCollider* playerBox = nullptr;

	LevelInfo* level = nullptr;			// 지금 레벨의 정보("Level" 오브젝트). 레벨을 바꾸는 동안은 nullptr
	vector<BoxCollider*> fragments;		// 지금 레벨의 조각 상자들

	StageState state = StageState::Playing;

	// 장을 교체해도 참조할 수 있게 LevelInfo의 값을 복사한다.
	string levelFile;
	string nextFile;
	int page = 0;
	string stageName;
	string subtitle;

	set<int> collectedPages;			// 얻은 조각의 page 번호들
	float playTime = 0.0f;
	float stageTime = 0.0f;
	float clearWaitLeft = 0.0f;
	int stageStartCount = 0;
	int clearCount = 0;
	int levelChangeCount = 0;

	void FindLevel();
	void BeginStage();
	bool Touches(BoxCollider* fragment) const;
	void ClearStage(BoxCollider* fragment);
	void LoadNextLevel();
	bool LoadLevel(const string& path);
	void RemoveLevelObjects(const vector<Object*>& objects);
	bool IsNewLevelReady() const;
	void BeginEnding();
};
