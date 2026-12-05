#include "StageFlow.h"
#include "Audio.h"
#include "Object.h"
#include "BoxCollider.h"
#include "Light.h"
#include "LevelLoader.h"
#include "PageFragment.h"
#include "PlayerController.h"
#include "PlayerHealth.h"
#include "DimensionSwitch.h"
#include "PlayerSpriteAnimator.h"
#include "ViewTransition.h"
#include <algorithm>

namespace {
	// next는 현재 레벨 파일이 있는 폴더를 기준으로 찾는다.
	string SameFolder(const string& currentFile, const string& next) {
		size_t slash = currentFile.find_last_of("/\\");
		if (slash == string::npos) return next;
		return currentFile.substr(0, slash + 1) + next;
	}
}

void StageFlow::Start() {
	// 레벨이 바뀌어도 남는 것: 시점 전환 카메라와 플레이어 컴포넌트
	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!view) view = obj->GetComponent<ViewTransition>();
		if (!player) player = obj->GetComponent<PlayerController>();
	}
	if (player) {
		Object* p = player->gameObject;
		health = p->GetComponent<PlayerHealth>();
		dimension = p->GetComponent<DimensionSwitch>();
		animator = p->GetComponent<PlayerSpriteAnimator>();
		playerBox = p->GetComponent<BoxCollider>();
	}
	if (!player || !playerBox) cout << "[StageFlow] 장면에 PlayerController와 BoxCollider가 붙은 플레이어가 없습니다." << endl;

	// 첫 레벨은 Game_Scene이 게임 루프 전에 불러 두었다
	FindLevel();
	BeginStage();
}

// 플레이 시간에는 시점 전환을 포함하고 클리어 대기와 장 교체 시간은 뺀다.
void StageFlow::Update(float deltaTime) {
	stageTime += deltaTime;

	if (state == StageState::Playing) {
		playTime += deltaTime;

		// 카메라가 전환 중이면 조각 획득을 잠시 보류한다.
		if (!playerBox || (view && view->IsTransitioning())) return;

		for (BoxCollider* f : fragments) {
			if (f->gameObject->isValid && Touches(f)) {
				ClearStage(f);
				return;
			}
		}
	}
	else if (state == StageState::Cleared) {
		clearWaitLeft = std::max(0.0f, clearWaitLeft - deltaTime);
		if (clearWaitLeft <= 0.0f) LoadNextLevel();
	}
	else if (state == StageState::Loading) {
		// 새 깃발·조각이 장면에 들어온 뒤에야 찾을 수 있다
		if (IsNewLevelReady()) {
			FindLevel();
			if (health) health->ResetForNewLevel();	// 새 깃발이 등록된 뒤 부활 지점을 초기화한다.
			BeginStage();
		}
	}
	// 엔딩에서는 플레이 시간이 멈춘다.
}

// 현재 장의 레벨 정보와 조각 상자를 찾는다.
void StageFlow::FindLevel() {
	level = nullptr;
	fragments.clear();
	for (auto& obj : gameObject->ctx.Hierarchy) {
		if (!obj->isValid) continue;
		if (LevelInfo* info = obj->GetComponent<LevelInfo>()) level = info;
		if (obj->GetComponent<PageFragment>()) {
			if (BoxCollider* box = obj->GetComponent<BoxCollider>()) fragments.push_back(box);
		}
	}
}

// 장을 바꾸면 LevelInfo가 사라지므로 제목과 페이지 번호를 미리 복사한다.
void StageFlow::BeginStage() {
	if (level) {
		Audio::SetTheme(level->data.theme);
		levelFile = level->data.file;
		nextFile = level->data.next;
		page = level->data.page;
		stageName = level->data.name;
		subtitle = level->data.subtitle;
	}
	else cout << "[스테이지] 경고: 장면에 레벨(Level 오브젝트)이 없습니다. Game_Scene.h의 levelFile을 확인하세요" << endl;
	if (fragments.empty()) cout << "[스테이지] 경고: 레벨에 조각(fragment)이 없어 이 스테이지는 클리어할 수 없습니다" << endl;

	state = StageState::Playing;
	stageTime = 0.0f;
	++stageStartCount;
	cout << "[스테이지] PAGE " << page << " " << subtitle << " 시작: " << levelFile
		<< " (조각 " << GetCollectedPages() << "/" << totalPages << ")" << endl;
}

// 조각은 2D에서 x와 y만, 3D에서는 깊이까지 겹쳐야 얻는다.
bool StageFlow::Touches(BoxCollider* f) const {
	bool overlapX = playerBox->maxPos.x > f->minPos.x && playerBox->minPos.x < f->maxPos.x;
	bool overlapY = playerBox->maxPos.y > f->minPos.y && playerBox->minPos.y < f->maxPos.y;
	bool overlapZ = playerBox->maxPos.z > f->minPos.z && playerBox->minPos.z < f->maxPos.z;
	bool in3D = view && view->GetMode() == ViewMode::View3D;
	return overlapX && overlapY && (overlapZ || !in3D);
}

// 같은 장의 조각을 다시 얻어도 페이지 번호당 한 번만 센다.
void StageFlow::ClearStage(BoxCollider* fragment) {
	fragment->gameObject->isValid = false;

	if (page >= 1 && page <= totalPages) collectedPages.insert(page);
	else cout << "[조각] 경고: 이 레벨의 page(" << page << ")가 1~" << totalPages << " 밖이라 모은 조각 수에 넣지 않습니다" << endl;

	++clearCount;
	Audio::Play(Audio::Pickup);
	Audio::Play(Audio::Clear);
	clearWaitLeft = clearWait;
	state = StageState::Cleared;
	if (animator) animator->SetOverrideState(PlayerSpriteState::Clear);

	cout << "[조각] PAGE " << page << " 획득 → STAGE CLEAR (조각 " << GetCollectedPages() << "/" << totalPages << "), "
		<< clearWait << "초 뒤 " << (nextFile.empty() ? "엔딩" : nextFile) << endl;
}

// next가 없으면 엔딩으로 가고, 있으면 현재 레벨을 기준으로 다음 파일을 연다.
void StageFlow::LoadNextLevel() {
	if (nextFile.empty() || !LoadLevel(SameFolder(levelFile, nextFile))) {
		BeginEnding();
		return;
	}

	++levelChangeCount;
	cout << "[스테이지] 다음 레벨로: " << nextFile << endl;
}

// R은 현재 장의 발판·적까지 처음부터 불러온다. 앞 장의 조각과 누적 플레이 시간은 Stage에 남긴다.
bool StageFlow::RestartCurrentLevel() {
	return state == StageState::Playing && level && LoadLevel(levelFile);
}

bool StageFlow::LoadLevel(const string& path) {
	vector<Object*> oldObjects;
	if (level) oldObjects = level->objects;		// 지난 장의 오브젝트 목록

	// 지난 발판을 지우기 전에 플레이어가 들고 있는 지지면 참조를 놓는다.
	if (player) player->Respawn(player->GetFootPosition());

	LevelLoader loader{};
	if (!loader.Load(gameObject->ctx, path)) {
		cout << "[스테이지] 레벨을 열지 못했습니다: " << path << endl;
		return false;
	}

	RemoveLevelObjects(oldObjects);
	level = nullptr;
	fragments.clear();

	if (dimension) dimension->RefillGauge();
	if (view) view->ResetTo2D();
	if (animator) animator->ClearOverrideState();

	state = StageState::Loading;
	return true;
}

// 삭제는 프레임 끝에 일어나므로 이전 장을 먼저 비활성화한다.
// 지워질 조명과 충돌 상자의 참조도 함께 정리한다.
void StageFlow::RemoveLevelObjects(const vector<Object*>& objects) {
	for (Object* obj : objects) {
		obj->isValid = false;
		obj->Destroy();
	}

	erase_if(gameObject->ctx.lights, [&objects](Light* light) {
		return find(objects.begin(), objects.end(), light->gameObject) != objects.end();
	});

	for (Collider* col : gameObject->ctx.CollisionObjects) col->collidingColliders.clear();
}

// 장면 등록 다음 프레임에 충돌체가 등록된다. 두 대기 목록이 모두 비어야 새 장을 시작한다.
bool StageFlow::IsNewLevelReady() const {
	AppContext& ctx = gameObject->ctx;
	return ctx.pendingHierarchy.empty() && ctx.pendingCollisionObjects.empty();
}

// 엔딩 시점의 조각 수와 누적 시간을 기록한다.
void StageFlow::BeginEnding() {
	state = StageState::Ending;
	Audio::StopMusic();
	Audio::Play(Audio::Ending);
	int seconds = static_cast<int>(playTime);
	cout << "[엔딩] 조각 " << GetCollectedPages() << "/" << totalPages << ", 클리어 시간 "
		<< seconds / 60 << "분 " << seconds % 60 << "초 (" << playTime << "초)" << endl;
}

Component* StageFlow::CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects) {
	StageFlow* sf = obj->AddComponent<StageFlow>();
	if (props.contains("clearWait")) sf->clearWait = props["clearWait"];
	if (props.contains("totalPages")) sf->totalPages = props["totalPages"];
	return sf;
}

REGISTER_COMPONENT(StageFlow)
