#include "GameScreens.h"
#include "Object.h"
#include "ScreenSize.h"
#include "StageFlow.h"
#include "LevelLoader.h"
#include "Transform.h"
#include "Camera.h"
#include "ViewTransition.h"
#include "CoreRules.h"
#include "BoxCollider.h"
#include "PlayerHealth.h"
#include "DimensionSwitch.h"
#include "BookWorm.h"
#include "MovingPlatform.h"
#include "Spike.h"
#include "SpriteRenderer.h"
#include "ArtAssets.h"
#include "Audio.h"
#include "UI/UIImage.h"
#include "UI/UIText.h"
#include "UI/UIProgressBar.h"
#include <gl/glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>
#include <sstream>

extern ScreenSize screenSize;
extern std::map<std::string, Font*> fontChache;

namespace {
	constexpr float sweepTime = 0.38f;
	constexpr float coveredLead = 0.12f; // 최대 게임 틱(0.05초)보다 앞서 완전히 덮인 화면을 내보낸다.
	constexpr float chapterTime = 2.8f;
	constexpr float firstCardTime = 0.78f;
	constexpr float closeTime = 0.95f;
	constexpr float hintSize = 40.0f;
	constexpr char hintFontPath[] = "popupbook/PopupbookHint-Bold.ttf";
	constexpr char hintsOn[] = "안내 자막: 켜짐";
	constexpr char hintsOff[] = "안내 자막: 꺼짐";
	constexpr char controls[] = "A/D 이동 • Space 점프 • E 2D/3D 전환 • W/S 안쪽/바깥쪽(3D) • Esc 일시정지";
	constexpr char premise[] = "시점을 바꿔 네 개의 페이지 조각을 모으세요.";
	const std::string menuAndControls = std::string(hintsOn) + hintsOff + controls + premise;
	constexpr float controlsScale = 0.80f;
	constexpr float controlsBottom = 24.0f;
	constexpr float hintMaxWidth = 1320.0f;
	constexpr float hintRows = 2.0f;
	constexpr float hintLineStep = hintSize * 1.25f;
	constexpr float hintPaddingY = 19.0f;
	// 두 줄 쪽지의 윗변을 기준으로 잡아 힌트가 바뀌거나 사라져도 게이지가 움직이지 않는다.
	constexpr float hintTop = 24.0f + 2 * hintPaddingY + hintRows * hintLineStep;
	const vec2 gaugePanelSize(382, 68);
	constexpr float gaugeBottom = hintTop + 8.0f;
	constexpr float gaugeShake = 9.0f;
	const vec2 canvasSize(1920.0f, 1080.0f);
	const vec4 ink(0.075f, 0.22f, 0.20f, 1.0f);
	const vec4 cream(1.0f, 0.96f, 0.83f, 1.0f);
	const vec4 rust(0.56f, 0.16f, 0.10f, 1.0f);

	// lettering.png의 4 × 4 칸. 한글 글꼴을 설치하지 않은 PC에서도 같은 글자가 나온다.
	enum Caption { Start, Quit, Resume, Checkpoint, Title, Retry, Pause, GameOver, RetryHint,
		Tutorial, Meadow, Cliffs, Night, Clear, Keys, Escape, HintSetting }; // HintSetting은 현재 값을 글꼴로 그린다.
	struct Choice { MenuCommand command; Caption caption; };
	constexpr Choice titleRows[] = {{MenuCommand::Start, Start}, {MenuCommand::ToggleHints, HintSetting}, {MenuCommand::Quit, Quit}};
	constexpr Choice pauseRows[] = {{MenuCommand::Resume, Resume}, {MenuCommand::Checkpoint, Checkpoint},
		{MenuCommand::ToggleHints, HintSetting}, {MenuCommand::Title, Title}, {MenuCommand::Quit, Quit}};
	constexpr Choice overRows[] = {{MenuCommand::Retry, Retry}, {MenuCommand::Title, Title}};
	constexpr Choice endingRows[] = {{MenuCommand::Title, Title}, {MenuCommand::Quit, Quit}};

	struct MenuLayout {
		std::span<const Choice> rows;
		vec2 first;
		vec2 size;
		float spacing;
		vec2 Center(int row) const { return first - vec2(0.0f, spacing * row); }
	};

	MenuLayout Layout(GameScreen screen) {
		switch (screen) {
		case GameScreen::Title:   return {titleRows, {1400, 455}, {410, 72}, 81};
		case GameScreen::Pause:   return {pauseRows, {960, 671}, {448, 66}, 78};
		case GameScreen::GameOver:return {overRows, {960, 498}, {448, 82}, 101};
		case GameScreen::Ending:  return {endingRows, {1416, 329}, {392, 72}, 84};
		default: return {};
		}
	}

	float CanvasScale() {
		return std::min(screenSize.width / canvasSize.x, screenSize.height / canvasSize.y);
	}
	vec2 FramebufferSize() { return vec2(screenSize.width, screenSize.height); }

	// 팀원이 만든 이미지·글자·게이지 쿼드를 같은 가상 종이(1920 × 1080)에 배치한다.
	void Picture(const mat4& proj, Texture* tex, vec2 center, vec2 size, vec4 tint = vec4(1),
		vec4 uv = vec4(0, 0, 1, 1)) {
		UIImage image(tex, center - size * 0.5f, size, tint);
		image.uvRect = uv;
		image.RenderUI(proj);
	}

	void Label(const mat4& proj, Texture* sheet, Caption id, vec2 center, float scale, vec4 color) {
		const int col = id % 4, row = id / 4;
		Picture(proj, sheet, center, vec2(640, 100) * scale, color,
			vec4(col * 0.25f, (3 - row) * 0.25f, 0.25f, 0.25f));
	}

	void Text(const mat4& proj, Font* font, const std::string& text, vec2 baseline, float height, vec4 color) {
		UIText line(font, text, baseline, height, TextAlignment::Center, color);
		line.RenderUI(proj);
	}

	void Solid(const mat4& proj, vec2 center, vec2 size, vec4 color) {
		UIProgressBar rect(center - size * 0.5f, size);
		rect.showBackground = false;
		rect.fillColor = color;
		rect.RenderUI(proj);
	}

	void KeepGameplayVisible() {
		glEnable(GL_STENCIL_TEST);
		glStencilFunc(GL_EQUAL, 0, GameScreens::gaugeStencilBit);
		glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
	}

	int StageCaption(const std::string& subtitle) {
		if (subtitle == "MORNING HILL") return Tutorial;
		if (subtitle == "AFTERNOON MEADOW") return Meadow;
		if (subtitle == "SUNSET CLIFFS") return Cliffs;
		if (subtitle == "STARRY NIGHT") return Night;
		return -1; // 직접 연 시험 레벨은 파일의 영문 부제를 쓴다.
	}

	std::string Pages(const StageFlow& stage) {
		return std::to_string(stage.GetCollectedPages()) + "/" + std::to_string(stage.GetTotalPages());
	}
}

GameScreens* GameScreens::Attach(AppContext& ctx, bool directPlay, bool& hintsEnabled) {
	// 레벨 파일이 바뀌어도 남는 Stage에 붙인다. 월드 Start 전부터 타이틀을 그릴 수 있다.
	GameScreens* ui = nullptr;
	for (auto& obj : ctx.Hierarchy) {
		if (auto* stage = obj->GetComponent<StageFlow>()) {
			ui = obj->AddComponent<GameScreens>(hintsEnabled);
			ui->stage = stage;
			break;
		}
	}
	if (!ui) {
		std::cerr << "Game_Scene.json: StageFlow missing" << std::endl;
		return nullptr;
	}
	ctx.uiComponents.push_back(ui);
	ui->layer = 100;
	for (auto& obj : ctx.Hierarchy) {
		if (auto* hp = obj->GetComponent<PlayerHealth>()) {
			ui->health = hp;
			ui->playerTransform = obj->GetComponent<Transform>();
			ui->dimension = obj->GetComponent<DimensionSwitch>();
			ui->playerSprite = obj->GetComponent<SpriteRenderer>();
			break;
		}
	}

	auto load = [](const char* name) {
		return ArtAssets::Load(std::string("UI/") + name, true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
	};
	if (!directPlay) {
		ui->titleLogo = load("title_ink.png");
		ui->titleBook.Load();
		for (auto& obj : ctx.Hierarchy) {
			if ((ui->titleView = obj->GetComponent<ViewTransition>())) break;
		}
	}
	ui->lastPage = load("last_page.jpg");
	ui->card = load("menu_card.png");
	ui->ticket = load("ticket.png");
	ui->button = load("button.png");
	ui->heart = load("heart.png");
	ui->ribbon = load("ribbon.png");
	ui->letters = load("lettering.png");
	ui->leaf = load("page_leaf.jpg");
	ui->fold = load("page_fold.png");
	ui->paperFinish = load("paper_finish.png");
	ui->directLevel = directPlay;
	ui->fragment = ArtAssets::Sprite("fragment.png");
	ui->numbers = fontChache["Pixeloid"];
	ui->hintFont = std::make_unique<Font>(hintFontPath, hintSize, menuAndControls);
	ui->Show(directPlay ? GameScreen::Play : GameScreen::Title);
	return ui;
}

void GameScreens::Show(GameScreen next) {
	screen = next;
	hintOpacity = 0.0f;
	selected = 0;
	mouseDownRow = -1;
	if (next == GameScreen::Pause) Audio::Play(Audio::Select);
	if (next == GameScreen::Pause || next == GameScreen::Play)
		Audio::SetMusicPaused(next == GameScreen::Pause);
}

MenuCommand GameScreens::Choose(MenuCommand command) {
	Audio::Play(Audio::Select);
	if (command == MenuCommand::ToggleHints) {
		hintsEnabled = !hintsEnabled;
		hintText.clear();
		hintOpacity = 0.0f;
		return MenuCommand::None;
	}
	if (command == MenuCommand::Title) Audio::StopMusic();
	if (command == MenuCommand::Start) {
		SetPhase(PagePhase::Opening);
		return command;
	}
	if (command == MenuCommand::Checkpoint && health) health->ReturnToCheckpoint();
	// 게임 오버 순간 PlayerHealth가 이미 RestartStage를 한 번 실행했다.
	if (command != MenuCommand::Title && command != MenuCommand::Quit) Show(GameScreen::Play);
	return command;
}

MenuCommand GameScreens::HandleInput(InputManager& input) {
	if (phase == PagePhase::Opening || phase == PagePhase::Closing) {
		if (input.GetKeyDown(GLFW_KEY_ENTER) || input.GetKeyDown(GLFW_KEY_SPACE) || input.GetKeyDown(GLFW_KEY_ESCAPE)) {
			if (input.GetKeyDown(GLFW_KEY_SPACE)) input.SetKey(GLFW_KEY_SPACE, false);
			if (phase == PagePhase::Opening) FinishOpening(true);
			else SetPhase(PagePhase::Idle);
		}
		return MenuCommand::None;
	}
	if (IsPlaying() && phase == PagePhase::FirstChapter && input.GetKeyDown(GLFW_KEY_ENTER))
		SetPhase(PagePhase::Idle);
	if (!directLevel && !IsPageSettled()) return MenuCommand::None;
	if (input.GetKeyDown(GLFW_KEY_R) && IsPageSettled() &&
		(IsPlaying() || screen == GameScreen::Pause || screen == GameScreen::GameOver) && stage->RestartCurrentLevel()) {
		Show(GameScreen::Play);
		SetPhase(PagePhase::Covered);
		return MenuCommand::None;
	}
	if (input.GetKeyDown(GLFW_KEY_ESCAPE)) {
		if (IsPlaying() && stage && stage->GetStageStartCount() > 0 && !stage->IsStopped()) Show(GameScreen::Pause);
		else if (screen == GameScreen::Pause) return Choose(MenuCommand::Resume);
		else if (screen == GameScreen::Ending || screen == GameScreen::GameOver) return Choose(MenuCommand::Title);
		return MenuCommand::None;
	}
	if (IsPlaying()) return MenuCommand::None;
	const MenuLayout menu = Layout(screen);
	const int count = static_cast<int>(menu.rows.size());

	const vec2 mouse(input.GetMouseX(), input.GetMouseY());
	const float scale = CanvasScale();
	int hover = -1;
	if (scale > 0.0f) {
		// 창의 정규화 마우스 좌표를 그릴 때와 같은 가상 종이 좌표로 되돌린다.
		const vec2 point = (mouse * FramebufferSize() / scale + canvasSize) * 0.5f;
		for (int i = 0; i < count; ++i) {
			if (all(lessThanEqual(abs(point - menu.Center(i)), menu.size * 0.5f))) hover = i;
		}
	}
	const int previous = selected;
	if (mouse != lastMouse && hover >= 0) selected = hover;
	lastMouse = mouse;
	if (input.GetKeyDown(GLFW_KEY_UP) || input.GetKeyDown(GLFW_KEY_LEFT) ||
		input.GetKeyDown(GLFW_KEY_W) || input.GetKeyDown(GLFW_KEY_A)) selected = (selected + count - 1) % count;
	if (input.GetKeyDown(GLFW_KEY_DOWN) || input.GetKeyDown(GLFW_KEY_RIGHT) ||
		input.GetKeyDown(GLFW_KEY_S) || input.GetKeyDown(GLFW_KEY_D)) selected = (selected + 1) % count;
	if (input.GetKeyDown(GLFW_MOUSE_BUTTON_LEFT)) {
		mouseDownRow = hover;
		if (hover >= 0) selected = hover;
	}
	if (input.GetKeyUp(GLFW_MOUSE_BUTTON_LEFT)) {
		const bool click = hover >= 0 && hover == mouseDownRow;
		mouseDownRow = -1;
		if (click) return Choose(menu.rows[hover].command);
	}
	if (selected != previous) Audio::Play(Audio::Select);
	if (input.GetKeyDown(GLFW_KEY_ENTER) || input.GetKeyDown(GLFW_KEY_SPACE)) {
		// 선택에 쓴 Space가 플레이 첫 프레임의 점프로 전달되지 않게 한다.
		if (input.GetKeyDown(GLFW_KEY_SPACE)) input.SetKey(GLFW_KEY_SPACE, false);
		return Choose(menu.rows[selected].command);
	}
	return MenuCommand::None;
}

bool GameScreens::IsPageSettled() const {
	return phase == PagePhase::Idle || phase == PagePhase::Chapter || phase == PagePhase::FirstChapter;
}

void GameScreens::SetPhase(PagePhase next) {
	phase = next;
	if (phase != PagePhase::Idle) hintOpacity = 0.0f;
	phaseTime = 0.0f;
	if (next == PagePhase::Covering || next == PagePhase::Opening) Audio::Play(Audio::Unfold);
}

void GameScreens::CloseTitleBook() {
	Audio::Play(Audio::Fold);
	SetPhase(PagePhase::Closing);
}

void GameScreens::FinishOpening(bool skipped) {
	if (titleView) {
		const float aspect = screenSize.width / static_cast<float>(std::max(1, screenSize.height));
		titleView->SetTitleOpening(-1.0f, 0.0f, aspect);
	}
	Show(GameScreen::Play);
	SetPhase(skipped ? PagePhase::Idle : PagePhase::FirstChapter);
}

// 책장을 걷은 뒤에는 월드가 진행되는 동안 UI 시계로 장 리본을 지운다.
void GameScreens::AdvancePage(float deltaTime) {
	if (screen == GameScreen::Title && phase == PagePhase::Idle) titleIdle += deltaTime;
	if (phase == PagePhase::Idle || screen == GameScreen::Pause) return;
	phaseTime += deltaTime;
	switch (phase) {
	case PagePhase::Opening:
		if (phaseTime >= TitleBook::duration && stage->GetStageStartCount() > 0) FinishOpening(false);
		break;
	case PagePhase::FirstChapter:
		if (phaseTime >= firstCardTime) SetPhase(PagePhase::Idle);
		break;
	case PagePhase::Closing:
		if (phaseTime >= closeTime) SetPhase(PagePhase::Idle);
		break;
	case PagePhase::Covering:
		if (phaseTime >= sweepTime) SetPhase(PagePhase::Covered);
		break;
	case PagePhase::Revealing:
		if (phaseTime >= sweepTime)
			SetPhase(IsPlaying() && !directLevel ? PagePhase::Chapter : PagePhase::Idle);
		break;
	case PagePhase::Chapter:
		if (phaseTime >= chapterTime - sweepTime) SetPhase(PagePhase::Idle);
		break;
	default: break;
	}
}

bool GameScreens::ShowsTitleStage() const {
	return phase == PagePhase::Opening && phaseTime >= TitleBook::stageStart && stage->GetStageStartCount() > 0;
}

float GameScreens::BookOpacity() const {
	return 1.0f - smoothstep(1.94f, 2.52f, phaseTime);
}

void GameScreens::EndTitleStage() {
	titleBook.ClearStageBounds();
	if (titleView) titleView->drawingTitlePage = false;
	if (BookOpacity() < 1.0f) titleBook.Capture(screenSize.width, screenSize.height);
}

void GameScreens::DrawTitleBook(float aspect) {
	float t = phase == PagePhase::Opening ? phaseTime : 0.0f;
	if (phase == PagePhase::Closing) t = 1.80f * (1.0f - smoothstep(0.0f, closeTime, phaseTime));
	if (phase == PagePhase::Opening && titleView && stage->GetStageStartCount() > 0) {
		titleView->SetTitleOpening(t, titleIdle, aspect);
		Camera* cam = titleView->gameObject->GetComponent<Camera>();
		titleBook.Draw(cam->GetProjectionMatrix() * cam->GetViewMatrix(), t, titleIdle);
	} else {
		const auto frame = TitleBook::Frame(t, titleIdle, aspect);
		mat4 projection = DollyZoomProjection(frame.distance, frame.halfHeight, aspect, 0.1f, 300.0f);
		projection[2][0] -= frame.shiftX;
		const mat4 view = lookAt(frame.focus + frame.toEye * frame.distance, frame.focus, vec3(0, 1, 0));
		titleBook.Draw(projection * view, t, titleIdle);
	}
	if (ShowsTitleStage() && BookOpacity() > 0.0f) {
		if (titleView) titleView->drawingTitlePage = true;
		titleBook.SetStageBounds(t);
	}
}

bool GameScreens::RunsWorld() const {
	if (phase == PagePhase::Opening) return stage->GetStageStartCount() == 0;
	// 새 장의 출발 위치는 책장이 걷힐 때까지 유지한다. 리본만 남으면 바로 움직일 수 있다.
	return IsPlaying() && (directLevel || phase != PagePhase::Revealing);
}

bool GameScreens::IsPrimingPage() const {
	return !directLevel && (phase == PagePhase::Covered || phase == PagePhase::Opening);
}

void GameScreens::AfterWorldUpdate() {
	if (phase == PagePhase::Opening) return;
	if (health && health->GetGameOverCount() != gameOvers) {
		gameOvers = health->GetGameOverCount();
		SetPhase(PagePhase::Idle);
		Show(GameScreen::GameOver);
		return;
	}
	const StageState state = stage->GetState();
	if (state == StageState::Cleared) {
		if (phase != PagePhase::Covering && phase != PagePhase::Covered &&
			stage->GetClearWaitLeft() <= sweepTime + coveredLead) SetPhase(PagePhase::Covering);
		return;
	}
	if (state == StageState::Loading) {
		if (phase != PagePhase::Covered) SetPhase(PagePhase::Covered);
		return;
	}
	if (state == StageState::Ending) Show(GameScreen::Ending);
	if (phase == PagePhase::Covered || phase == PagePhase::Covering) SetPhase(PagePhase::Revealing);
	if (IsPlaying() && IsPageSettled()) UpdateHint(static_cast<float>(gameObject->ctx.deltaTime));
}

void GameScreens::DrawMenu(const mat4& proj) const {
	const MenuLayout menu = Layout(screen);
	for (int i = 0; i < static_cast<int>(menu.rows.size()); ++i) {
		const vec2 center = menu.Center(i);
		const bool focus = selected == i;
		if (screen == GameScreen::Title) {
			if (focus) {
				Solid(proj,center,menu.size,ink);
				Solid(proj,center-vec2(menu.size.x*0.5f-5,0),{10,menu.size.y},vec4(0.70f,0.39f,0.19f,1));
			}
			else Solid(proj,center-vec2(0,menu.size.y*0.5f),{menu.size.x,1},vec4(ink.r,ink.g,ink.b,0.28f));
		}
		else Picture(proj, focus ? button : ticket, center, menu.size);
		if (menu.rows[i].caption == HintSetting)
			Text(proj, hintFont.get(), hintsEnabled ? hintsOn : hintsOff, center - vec2(0, 13), 40, focus ? cream : ink);
		else Label(proj, letters, menu.rows[i].caption, center, 0.83f, focus ? cream : ink);
	}
}

bool GameScreens::InFrontOfGauge(Object& object) {
	return object.GetComponent<PlayerHealth>() || object.GetComponent<BookWorm>();
}

void GameScreens::MarkPlatformEdges(const AppContext& ctx, Camera& camera, vec4 viewport) {
	auto* view = camera.gameObject->GetComponent<ViewTransition>();
	if (!view || view->GetCameraBlend() > 0.0f) return; // 정면 직교 화면에서만 윗면이 가로선 하나로 보인다.
	const float scale = CanvasScale();
	const float bottom = controlsBottom * scale, top = (gaugeBottom + gaugePanelSize.y) * scale;
	const float mid = screenSize.width * 0.5f;
	const vec2 halfView(viewport.z * 0.5f, viewport.w * 0.5f);
	const mat4 pv = camera.GetProjectionMatrix() * camera.GetViewMatrix();
	auto pixel = [&](vec3 world) { return vec2(viewport) + halfView * (vec2(pv * vec4(world, 1)) + 1.0f); };
	// 착지할 모서리만 비워 두어 긴 바닥이 게이지 전체를 덮지 않게 한다.
	glEnable(GL_SCISSOR_TEST);
	glClearStencil(gaugeStencilBit);
	for (Collider* collider : ctx.CollisionObjects) {
		if (collider->type != ColliderType::Box || collider->isTrigger || !collider->gameObject->isValid ||
			collider->gameObject->GetComponent<PlayerHealth>()) continue;
		auto* box = static_cast<BoxCollider*>(collider);
		const vec2 a = pixel({box->minPos.x, box->maxPos.y, box->maxPos.z});
		const vec2 b = pixel(box->maxPos);
		if (a.y + scale < bottom || a.y - 3 * scale > top) continue;
		// 아래쪽 키 설명도 발판 윗선을 가리지 않도록 넓은 쪽지 너비까지 표시한다.
		const float halfWidth = (a.y + scale < gaugeBottom * scale ? hintMaxWidth * 0.5f + 32 :
			gaugePanelSize.x * 0.5f + gaugeShake) * scale;
		const float left = std::max(a.x, mid - halfWidth), right = std::min(b.x, mid + halfWidth);
		if (left >= right) continue;
		const int x = static_cast<int>(std::floor(left));
		const int width = static_cast<int>(std::ceil(right)) - x;
		glScissor(x, static_cast<int>(std::floor(a.y - 3 * scale)), width, static_cast<int>(std::ceil(4 * scale)));
		glClear(GL_STENCIL_BUFFER_BIT);
	}
	glClearStencil(0);
	glDisable(GL_SCISSOR_TEST);
}

void GameScreens::DrawGauge(const mat4& proj, float bottom) const {
	const float elapsed = dimension->GetTimeSinceBlocked();
	const bool blocked = elapsed < 0.6f;
	const float shake = blocked ? gaugeShake * std::sin(elapsed * 65.0f) * (1.0f - elapsed / 0.6f) : 0.0f;
	const bool alert = blocked || (dimension->IsGaugeWarning() && std::fmod(stage->GetStageTime(), 0.28f) < 0.14f);
	const vec2 center(canvasSize.x * 0.5f + shake, bottom + gaugeBottom + gaugePanelSize.y * 0.5f);
	// 선반에서 떨어지는 인형이나 앞줄 가시가 지나가면 그 그림의 보이는 화소만 비워 둔다.
	KeepGameplayVisible();
	Picture(proj, ticket, center, gaugePanelSize);

	UIProgressBar bar(center - vec2(164, 14), {256, 28}, dimension->GetGauge());
	bar.padding = {3, 3};
	bar.backgroundColor = alert ? rust : vec4(0.30f, 0.23f, 0.16f, 1);
	bar.fillColor = alert ? vec4(0.94f, 0.40f, 0.22f, 1) : vec4(0.17f, 0.53f, 0.46f, 1);
	bar.RenderUI(proj);
	const float marker = bar.position.x + bar.padding.x + (bar.size.x - 2 * bar.padding.x) * dimension->enterMin;
	Solid(proj, {marker, center.y}, {4, bar.size.y + 6}, cream);
	Text(proj, numbers, dimension->GetMode() == ViewMode::View3D ? "3D" : "2D",
		center + vec2(133, -14), 42, alert ? rust : ink);
	glDisable(GL_STENCIL_TEST);
}

void GameScreens::DrawHUD(const mat4& proj, vec2 bottomLeft) const {
	if (!health || !dimension || !stage) return;
	const float left = bottomLeft.x, top = canvasSize.y - bottomLeft.y;
	const float heartWidth = health->GetMaxHP() * 54.0f + 36;
	Picture(proj, ticket, {left + 21 + heartWidth * 0.5f, top - 62}, {heartWidth, 74});
	const float blink = health->IsInvincible() && playerSprite ? playerSprite->tint.a : 1.0f;
	for (int i = 0; i < health->GetMaxHP(); ++i) {
		const vec4 color = i < health->GetHP() ? vec4(1, 1, 1, blink) : vec4(0.39f, 0.35f, 0.32f, 0.34f);
		Picture(proj, heart, {left + 66 + i * 54.0f, top - 62}, {44, 38}, color);
	}
	DrawGauge(proj, bottomLeft.y);

	const std::string subtitle = stage->GetSubtitle();
	const int caption = StageCaption(subtitle);
	Picture(proj, ticket, {960, top - 55}, {395, 66});
	if (caption >= 0) Label(proj, letters, static_cast<Caption>(caption), {960, top - 55}, 0.68f, ink);
	else Text(proj, numbers, subtitle.empty() ? "PAGE " + std::to_string(stage->GetPage()) : subtitle,
		{960, top - 64}, 32, ink);

	const float right = canvasSize.x - left;
	Picture(proj, ticket, {right - 120, top - 58}, {195, 71});
	Picture(proj, button, {right - 165, top - 57}, {62, 47});
	Picture(proj, fragment, {right - 165, top - 57}, {73, 73});
	Text(proj, numbers, Pages(*stage), {right - 91, top - 72}, 47, ink);
}

void GameScreens::UpdateHint(float deltaTime) {
	std::string_view target = controls;
	if (hintsEnabled) {
		const LevelInfo* level = stage->GetCurrentLevel();
		if (!playerTransform || !level) return;
		if (hintStage != stage->GetStageStartCount()) {
			// 글자판은 장마다 한 번 준비하고 메뉴·키 설명 글자도 남겨 둔다.
			hintStage = stage->GetStageStartCount();
			hintOpacity = 0.0f;
			hintText.clear();
			std::string characters = menuAndControls;
			for (const LevelHint& hint : level->data.hints) characters += hint.text;
			hintFont = std::make_unique<Font>(hintFontPath, hintSize, characters);
		}
		target = {};
		const float x = playerTransform->worldPosition.x;
		for (const LevelHint& hint : level->data.hints) {
			if (hint.xStart <= x && x <= hint.xEnd) { target = hint.text; break; }
		}
	}
	if (!hintFont->atlasTextureID) return;
	if (hintText != target) {
		// 맞닿은 구간에서도 두 문장을 겹쳐 그리지 않고 지난 쪽지가 흐려진 뒤 바꾼다.
		hintOpacity = std::max(0.0f, hintOpacity - deltaTime / 0.12f);
		if (hintOpacity > 0.0f) return;
		hintText = target;
		LayoutHint();
	}
	if (!hintText.empty()) hintOpacity = std::min(1.0f, hintOpacity + deltaTime / 0.18f);
}

void GameScreens::LayoutHint() {
	hintLines.clear();
	hintKeys.clear();
	hintWidth = 0.0f;
	UIText metrics(hintFont.get(), "", {0, 0}, hintSize);
	const bool wrap = hintsEnabled && metrics.MeasureLine(hintText) > hintMaxWidth;
	std::istringstream words(hintText);
	std::string line, word;
	while (words >> word) {
		std::string candidate = line.empty() ? word : line + " " + word;
		if (!line.empty() && wrap && (line.back() == '.' || metrics.MeasureLine(candidate) > hintMaxWidth)) {
			hintLines.push_back(line);
			line = word;
		}
		else line = std::move(candidate);
	}
	if (!line.empty()) hintLines.push_back(line);
	// 2D·3D의 D와 조작 키 D를 구별한다. 한글 조사는 키캡 바깥에 남긴다.
	constexpr std::string_view latin = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	for (int i = 0; i < static_cast<int>(hintLines.size()); ++i) {
		const auto& row = hintLines[i];
		const float width = metrics.MeasureLine(row);
		hintWidth = std::max(hintWidth, width);
		for (size_t at = row.find_first_of(latin); at != std::string::npos;) {
			const size_t end = row.find_first_not_of(latin, at);
			const std::string label = row.substr(at, end - at);
			if (label == "A" || label == "D" || label == "E" || label == "W" || label == "S" ||
				label == "Space" || label == "Esc") {
				const float keyWidth = metrics.MeasureLine(label);
				const float x = metrics.MeasureLine(row.substr(0, at)) - width * 0.5f + keyWidth * 0.5f;
				hintKeys.push_back({label, i, x, keyWidth});
			}
			at = row.find_first_of(latin, end);
		}
	}
}

void GameScreens::DrawHint(const mat4& proj, float bottom) const {
	if (hintOpacity <= 0.0f || hintLines.empty() || hintWidth <= 0.0f) return;
	const float alpha = smoothstep(0.0f, 1.0f, hintOpacity);
	const float rows = static_cast<float>(hintLines.size());
	const float scale = std::min({hintsEnabled ? 1.0f : controlsScale, hintMaxWidth / hintWidth, hintRows / rows});
	const float size = hintSize * scale;
	const float spacing = hintLineStep * scale;
	const float padding = hintsEnabled ? hintPaddingY : 8.0f;
	const float height = 2 * padding + spacing * rows;
	const float top = bottom + (hintsEnabled ? hintTop - (1.0f - alpha) * 10.0f : controlsBottom + height);
	if (!hintsEnabled) KeepGameplayVisible();
	Picture(proj, ticket, {960, top - height * 0.5f}, {hintWidth * scale + (hintsEnabled ? 120.0f : 64.0f), height},
		vec4(1, 1, 1, alpha));
	const float firstBaseline = top - padding - size;
	float baseline = firstBaseline;
	for (const auto& row : hintLines) {
		Text(proj, hintFont.get(), row, {960, baseline}, size, vec4(ink.r, ink.g, ink.b, alpha));
		baseline -= spacing;
	}
	for (const auto& key : hintKeys) {
		const float x = 960 + key.centerX * scale;
		const float base = firstBaseline - key.row * spacing;
		Picture(proj, button, {x, base + size * 0.36f}, {key.width * scale + 2, size}, vec4(1, 1, 1, alpha));
		Text(proj, hintFont.get(), key.label, {x, base + size * 0.07f}, size * 0.76f, vec4(cream.r, cream.g, cream.b, alpha));
	}
	if (!hintsEnabled) glDisable(GL_STENCIL_TEST);
}

void GameScreens::DrawChapter(const mat4& proj, float top, float elapsed) const {
	if (elapsed >= chapterTime) return;
	const float alpha = std::clamp((chapterTime - elapsed) / 0.45f, 0.0f, 1.0f);
	const vec2 center(960, top - 166);
	const vec4 print(ink.r, ink.g, ink.b, alpha);
	Picture(proj, ribbon, center, {650, 137}, vec4(1, 1, 1, alpha));
	const std::string subtitle = stage->GetSubtitle();
	const int caption = StageCaption(subtitle);
	const std::string page = "PAGE " + std::to_string(stage->GetPage());
	Text(proj, numbers, caption >= 0 ? page + "  /  " + subtitle : page, center + vec2(0, 9), 30, print);
	if (caption >= 0) Label(proj, letters, static_cast<Caption>(caption), center - vec2(0, 23), 0.82f, print);
	else Text(proj, numbers, subtitle, center - vec2(0, 34), 39, print);
}

void GameScreens::DrawClear(const mat4& proj) const {
	const vec2 center = canvasSize * 0.5f;
	Solid(proj, center, FramebufferSize() / CanvasScale(), vec4(0.08f, 0.12f, 0.13f, 0.49f));
	Solid(proj, center + vec2(5, -9), {780, 432}, vec4(0.15f, 0.08f, 0.03f, 0.45f));
	Picture(proj, leaf, center, {780, 432});
	Picture(proj, ribbon, center + vec2(0, 131), {498, 96});
	Text(proj, numbers, "STAGE CLEAR", center + vec2(0, 116), 53, ink);
	Label(proj, letters, Clear, center + vec2(0, 42), 0.87f, ink);
	Picture(proj, button, center + vec2(-66, -49), {97, 73});
	Picture(proj, fragment, center + vec2(-66, -49), {102, 102});
	Text(proj, numbers, Pages(*stage), center + vec2(51, -72), 70, ink);
	const int caption = StageCaption(stage->GetSubtitle());
	if (caption >= 0) Label(proj, letters, static_cast<Caption>(caption), center - vec2(0, 146), 0.64f, ink);
	else Text(proj, numbers, stage->GetSubtitle(), center - vec2(0, 155), 32, ink);
}

void GameScreens::DrawPageTurn(const mat4& proj, vec2 viewport) const {
	if (phase != PagePhase::Covering && phase != PagePhase::Covered && phase != PagePhase::Revealing) return;
	const vec2 center = canvasSize * 0.5f;
	// 4:3이나 와이드 창에서도 종이 결의 비율을 유지하며 프레임버퍼 끝까지 채운다.
	const float fit = std::max(viewport.x / canvasSize.x, viewport.y / canvasSize.y);
	const vec2 uvSize = viewport / (canvasSize * fit);
	const vec4 uv((vec2(1) - uvSize) * 0.5f, uvSize);
	if (phase == PagePhase::Covered) {
		Picture(proj, leaf, center, viewport, vec4(1), uv);
		return;
	}
	const bool closing = phase == PagePhase::Covering;
	const float t = std::clamp(phaseTime / sweepTime, 0.0f, 1.0f);
	const float motion = smoothstep(0.0f, 1.0f, t);
	const float lift = std::sin(3.14159265f * t);
	const float travel = viewport.x * 1.12f + viewport.y * 0.08f;
	const float offset = travel * (closing ? 1.0f - motion : -motion);
	// 한쪽 종이 모서리만 비스듬히 들린다. 양 끝에서는 기울기와 그림자가 모두 0이다.
	mat4 skew(1);
	skew[1][0] = 0.10f * lift;
	const mat4 page = translate(proj, vec3(center + vec2(offset, 0), 0)) * skew;
	Picture(page, leaf, {0, 0}, viewport, vec4(1), uv);
	const float width = viewport.x * 0.14f * lift;
	if (width <= 0.1f) return;
	const float x = (closing ? -1.0f : 1.0f) * (viewport.x * 0.5f - width * 0.25f);
	Picture(page, fold, {x, 0}, {width, viewport.y}, vec4(1),
		closing ? vec4(0, 0, 1, 1) : vec4(1, 0, -1, 1));
}

void GameScreens::RenderUI(const mat4& orthoProj) {
	const float scale = CanvasScale();
	if (scale <= 0.0f || phase == PagePhase::Closing) return;
	if (phase == PagePhase::Opening) {
		const float alpha = BookOpacity();
		if (alpha > 0.0f && alpha < 1.0f)
			Picture(orthoProj, titleBook.Captured(), FramebufferSize() * 0.5f, FramebufferSize(), vec4(1, 1, 1, alpha));
		return;
	}
	const vec2 margin = (FramebufferSize() - canvasSize * scale) * 0.5f;
	const mat4 proj = glm::scale(translate(orthoProj, vec3(margin, 0)), vec3(scale, scale, 1));
	const vec2 center = canvasSize * 0.5f;
	const vec2 bottomLeft = -margin / scale;
	const float top = canvasSize.y - bottomLeft.y;
	if (paperFinish && screen != GameScreen::Title && screen != GameScreen::Ending) {
		// 장면에만 종이 결을 곱한다. 이어서 그리는 글자와 HUD는 원래 알파 혼합을 쓴다.
		glBlendFunc(GL_DST_COLOR, GL_ZERO);
		Picture(proj, paperFinish, center, FramebufferSize() / scale);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	}
	if (IsPlaying()) {
		DrawHUD(proj, bottomLeft);
		if (stage->GetState() == StageState::Cleared) DrawClear(proj);
		else if (stage->GetState() == StageState::Playing) {
			if (IsPageSettled()) DrawHint(proj, bottomLeft.y);
			if (directLevel) DrawChapter(proj, top, stage->GetStageTime());
			else if (phase == PagePhase::Revealing) DrawChapter(proj, top, phaseTime);
			else if (phase == PagePhase::FirstChapter) DrawChapter(proj, top, chapterTime - firstCardTime + phaseTime);
			else if (phase == PagePhase::Chapter) DrawChapter(proj, top, sweepTime + phaseTime);
		}
	}
	else if (screen == GameScreen::Title) {
		Picture(proj,titleLogo,{1400,698},{437,157});
		Text(proj,hintFont.get(),premise,{1400,571},29,ink);
		Label(proj,letters,Keys,{1400,151},0.73f,ink);
	}
	else if (screen == GameScreen::Ending) {
		Solid(proj, center, FramebufferSize() / scale, ink);
		Picture(proj,lastPage,center,canvasSize);
		if (stage) {
			const int seconds = static_cast<int>(stage->GetPlayTime());
			const std::string clock = std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
			Text(proj, numbers, Pages(*stage), {1263, 511}, 58, ink);
			Text(proj, numbers, clock, {1543, 511}, 58, ink);
		}
	}
	else {
		if (screen == GameScreen::Pause) DrawHUD(proj, bottomLeft);
		Solid(proj, center, FramebufferSize() / scale, vec4(0.08f, 0.12f, 0.13f, 0.68f));
		Picture(proj, card, center, {674, 690});
		if (screen == GameScreen::Pause) {
			Label(proj, letters, Pause, {960, 774}, 1.0f, ink);
			Label(proj, letters, Escape, {960, 271}, 0.78f, ink);
		}
		else {
			Picture(proj, heart, {960, 793}, {58, 50});
			Label(proj, letters, GameOver, {960, 711}, 1.0f, rust);
			Label(proj, letters, RetryHint, {960, 625}, 0.85f, ink);
			Label(proj, letters, Keys, {960, 271}, 0.78f, ink);
		}
	}
	if (!IsPlaying()) DrawMenu(proj);
	if (screen != GameScreen::Pause) DrawPageTurn(proj, FramebufferSize() / scale);
}
