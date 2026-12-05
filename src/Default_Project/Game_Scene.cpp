#include "Game_Scene.h"
#include "Common.h"
#include "SceneLoader.h"
#include "LevelLoader.h"

Game_Scene::Game_Scene(ScreenSize screenSize) {
	name = "Game_Scene";
	this->screenSize = screenSize;
}

void Game_Scene::LoadScene(AppContext& ctx) {
	SceneLoader sceneLoader{};
	sceneLoader.LoadScene(ctx, "Game_Scene.json");

	if (!levelFile.empty()) {
		LevelLoader levelLoader{};
		levelLoader.Load(ctx, levelFile);
	}

	// 첫 프레임의 Start가 깃발과 조각을 찾을 수 있도록 대기 중인 오브젝트를 먼저 등록한다.
	for (auto& obj : ctx.pendingHierarchy) ctx.Hierarchy.push_back(move(obj));
	ctx.pendingHierarchy.clear();
}
