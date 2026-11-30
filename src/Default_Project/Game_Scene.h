#pragma once
#include "Scene.h"

// 팝업북 게임 씬
// 카메라·조명·플레이어는 Game_Scene.json, 지형·적·장치는 레벨 파일(Levels/*.txt, 기획서 6.7)에서 만든다.
// 엔진 기본 씬(Default_Scene)은 그대로 둔다.
class Game_Scene : public Scene {
public:
	// 처음에 불러올 레벨. 다른 레벨을 보려면 이 줄만 바꾼다. 비워 두면 JSON만 불러온다
	//  tutorial.txt: 게임 첫 레벨(기획서 6.2). 조각을 얻으면 next를 따라 stage1.txt(6.3)로 간다
	//   stage1.txt의 next는 stage2.txt인데 아직 파일이 없어서, 지금은 stage1 조각을 얻으면 엔딩으로 간다
	//  규칙만 시험하려면 아래 이름을 "Levels/rules_test.txt"로 바꾼다
	//  rules_test.txt: 충돌·게이지·전환 조건·HP·체크포인트·낙사·가시·책벌레 시험 레벨. next가 없어 조각을 얻으면 2초 뒤 엔딩
	//  test_page1.txt: 조각·스테이지 클리어·다음 레벨·엔딩 시험 (test_page1 → test_page2 → test_page3 → 엔딩)
	//  test.txt: 레벨 로더 시험 레벨(틀린 줄 포함)
	//  다음 레벨은 레벨 파일의 next를 보고 StageFlow가 불러온다(Game_Scene.json의 Stage 오브젝트)
	string levelFile = "Levels/tutorial.txt";

	Game_Scene(ScreenSize screenSize);

	void LoadScene(AppContext& ctx) override;
};
