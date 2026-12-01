#pragma once
#include "Scene.h"

// 팝업북 게임 씬
// 카메라·조명·플레이어는 Game_Scene.json, 지형·적·장치는 레벨 파일(Levels/*.txt, 기획서 6.7)에서 만든다.
// 엔진 기본 씬(Default_Scene)은 그대로 둔다.
class Game_Scene : public Scene {
public:
	// 첫 장. --level stage2처럼 실행하면 main이 이 경로를 바꾸고 타이틀을 건너뛴다.
	// 기본 경로는 튜토리얼 → 스테이지 1 → 2 → 3. 이후 레벨은 StageFlow가 각 파일의 next로 연다.
	// 규칙은 rules_test, 장 전환은 test_page1, 로더는 test로 따로 확인할 수 있다.
	string levelFile = "Levels/tutorial.txt";

	Game_Scene(ScreenSize screenSize);

	void LoadScene(AppContext& ctx) override;
};
