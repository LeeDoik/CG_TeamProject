#pragma once
#include "Scene.h"

// 카메라와 플레이어, 조명은 Game_Scene.json에서 읽고 지형과 소품은 레벨 파일에서 읽는다.
class Game_Scene : public Scene {
public:
	// --level로 시작 장을 지정할 수 있다. 이후 장은 레벨 파일의 next를 따른다.
	string levelFile = "Levels/tutorial.txt";

	Game_Scene(ScreenSize screenSize);

	void LoadScene(AppContext& ctx) override;
};
