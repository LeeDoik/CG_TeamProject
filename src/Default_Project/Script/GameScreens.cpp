#include "GameScreens.h"
#include "Object.h"
#include "ScreenSize.h"
#include "StageFlow.h"
#include "PlayerHealth.h"
#include "DimensionSwitch.h"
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

extern ScreenSize screenSize;
extern std::map<std::string, Font*> fontChache;

namespace {
	const vec2 canvasSize(1920.0f, 1080.0f);
	const vec4 ink(0.075f, 0.22f, 0.20f, 1.0f);
	const vec4 cream(1.0f, 0.96f, 0.83f, 1.0f);
	const vec4 rust(0.56f, 0.16f, 0.10f, 1.0f);

	// lettering.png의 4 × 4 칸. 한글 글꼴을 설치하지 않은 PC에서도 같은 글자가 나온다.
	enum Caption { Start, Quit, Resume, Checkpoint, Title, Retry, Pause, GameOver, RetryHint,
		Tutorial, Meadow, Cliffs, Night, Clear, Keys, Escape };
	struct Choice { MenuCommand command; Caption caption; };
	constexpr Choice titleRows[] = {{MenuCommand::Start, Start}, {MenuCommand::Quit, Quit}};
	constexpr Choice pauseRows[] = {{MenuCommand::Resume, Resume}, {MenuCommand::Checkpoint, Checkpoint},
		{MenuCommand::Title, Title}, {MenuCommand::Quit, Quit}};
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
		case GameScreen::Title:   return {titleRows, {1427, 405}, {450, 85}, 102};
		case GameScreen::Pause:   return {pauseRows, {960, 651}, {448, 78}, 93};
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

GameScreens* GameScreens::Attach(AppContext& ctx, bool directPlay) {
	// 레벨 파일이 바뀌어도 남는 Stage에 붙인다. 월드 Start 전부터 타이틀을 그릴 수 있다.
	GameScreens* ui = nullptr;
	for (auto& obj : ctx.Hierarchy) {
		if (auto* stage = obj->GetComponent<StageFlow>()) {
			ui = obj->AddComponent<GameScreens>();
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
			ui->dimension = obj->GetComponent<DimensionSwitch>();
			ui->playerSprite = obj->GetComponent<SpriteRenderer>();
			break;
		}
	}

	auto load = [](const char* name) {
		return ArtAssets::Load(std::string("UI/") + name, true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
	};
	ui->cover = load("cover.jpg");
	ui->lastPage = load("last_page.jpg");
	ui->card = load("menu_card.png");
	ui->ticket = load("ticket.png");
	ui->button = load("button.png");
	ui->heart = load("heart.png");
	ui->ribbon = load("ribbon.png");
	ui->letters = load("lettering.png");
	ui->fragment = ArtAssets::Sprite("fragment.png");
	ui->numbers = fontChache["Pixeloid"];
	ui->Show(directPlay ? GameScreen::Play : GameScreen::Title);
	return ui;
}

void GameScreens::Show(GameScreen next) {
	screen = next;
	selected = 0;
	mouseDownRow = -1;
	if (next == GameScreen::Pause) Audio::Play(Audio::Select);
	if (next == GameScreen::Pause || next == GameScreen::Play)
		Audio::SetMusicPaused(next == GameScreen::Pause);
}

MenuCommand GameScreens::Choose(MenuCommand command) {
	Audio::Play(Audio::Select);
	if (command == MenuCommand::Title) Audio::StopMusic();
	if (command == MenuCommand::Start) openingCover = true;
	if (command == MenuCommand::Checkpoint && health) health->ReturnToCheckpoint();
	// 게임 오버 순간 PlayerHealth가 이미 RestartStage를 한 번 실행했다.
	if (command != MenuCommand::Title && command != MenuCommand::Quit) Show(GameScreen::Play);
	return command;
}

MenuCommand GameScreens::HandleInput(InputManager& input) {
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

void GameScreens::AfterWorldUpdate() {
	if (health && health->GetGameOverCount() != gameOvers) {
		gameOvers = health->GetGameOverCount();
		Show(GameScreen::GameOver);
	}
	else if (stage && stage->IsEnding()) Show(GameScreen::Ending);
	if (stage && stage->GetStageTime() >= 0.42f) openingCover = false;
}

void GameScreens::DrawMenu(const mat4& proj) const {
	const MenuLayout menu = Layout(screen);
	for (int i = 0; i < static_cast<int>(menu.rows.size()); ++i) {
		const vec2 center = menu.Center(i);
		const bool focus = selected == i;
		Picture(proj, focus ? button : ticket, center, menu.size);
		Label(proj, letters, menu.rows[i].caption, center, 0.83f, focus ? cream : ink);
	}
}

void GameScreens::DrawHUD(const mat4& proj, float left, float top) const {
	if (!health || !dimension || !stage) return;
	Picture(proj, ticket, {left + 180, top - 86}, {318, 126});
	const float blink = health->IsInvincible() && playerSprite ? playerSprite->tint.a : 1.0f;
	for (int i = 0; i < health->GetMaxHP(); ++i) {
		const vec4 color = i < health->GetHP() ? vec4(1, 1, 1, blink) : vec4(0.39f, 0.35f, 0.32f, 0.34f);
		Picture(proj, heart, {left + 66 + i * 54.0f, top - 62}, {44, 38}, color);
	}

	const float elapsed = dimension->GetTimeSinceBlocked();
	const bool blocked = elapsed < 0.6f;
	const float shake = blocked ? 6.0f * std::sin(elapsed * 65.0f) * (1.0f - elapsed / 0.6f) : 0.0f;
	const vec2 barPos(left + 46 + shake, top - 120);
	UIProgressBar bar(barPos, {201, 21}, dimension->GetGauge());
	bar.padding = {3, 3};
	bar.backgroundColor = vec4(0.30f, 0.23f, 0.16f, 1);
	bar.fillColor = vec4(0.17f, 0.53f, 0.46f, 1);
	if (blocked || (dimension->IsGaugeWarning() && std::fmod(stage->GetStageTime(), 0.28f) < 0.14f))
		bar.fillColor = vec4(0.94f, 0.40f, 0.22f, 1);
	bar.RenderUI(proj);
	const float marker = barPos.x + bar.padding.x + (bar.size.x - 2 * bar.padding.x) * dimension->enterMin;
	Solid(proj, {marker, barPos.y + 10.5f}, {3, 26}, cream);
	Text(proj, numbers, dimension->GetMode() == ViewMode::View3D ? "3D" : "2D",
		{left + 285 + shake, top - 119}, 36, blocked ? rust : ink);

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

	const float time = stage->GetStageTime();
	const bool cleared = stage->GetState() == StageState::Cleared;
	if (!cleared && (stage->IsStopped() || time >= 2.8f)) return;
	const float alpha = cleared ? 1.0f : std::clamp((2.8f - time) / 0.45f, 0.0f, 1.0f);
	const vec2 center(960, top - (cleared ? 235 : 166));
	Picture(proj, ribbon, center, {580, 127}, vec4(1, 1, 1, alpha));
	const vec4 print(ink.r, ink.g, ink.b, alpha);
	Text(proj, numbers, cleared ? "STAGE CLEAR" : "PAGE " + std::to_string(stage->GetPage()),
		center + vec2(0, 9), 33, print);
	if (cleared) Label(proj, letters, Clear, center - vec2(0, 22), 0.67f, print);
	else Text(proj, numbers, subtitle, center - vec2(0, 34), 40, print);
}

void GameScreens::RenderUI(const mat4& orthoProj) {
	const float scale = CanvasScale();
	if (scale <= 0.0f) return;
	const vec2 margin = (FramebufferSize() - canvasSize * scale) * 0.5f;
	const mat4 proj = glm::scale(translate(orthoProj, vec3(margin, 0)), vec3(scale, scale, 1));
	const vec2 center = canvasSize * 0.5f;
	if (IsPlaying()) {
		if (openingCover && stage) {
			const float t = std::clamp(stage->GetStageTime() / 0.42f, 0.0f, 1.0f);
			const float width = canvasSize.x * std::cos(t * 1.5707963f);
			Picture(proj, cover, {width * 0.5f, center.y}, {width, canvasSize.y}, vec4(1, 1, 1, 1 - t));
		}
		DrawHUD(proj, -margin.x / scale, canvasSize.y + margin.y / scale);
		return;
	}

	if (screen == GameScreen::Title || screen == GameScreen::Ending) {
		Solid(proj, center, FramebufferSize() / scale, ink);
		Picture(proj, screen == GameScreen::Title ? cover : lastPage, center, canvasSize);
		if (screen == GameScreen::Ending && stage) {
			const int seconds = static_cast<int>(stage->GetPlayTime());
			const std::string clock = std::to_string(seconds / 60) + ":" + (seconds % 60 < 10 ? "0" : "") + std::to_string(seconds % 60);
			Text(proj, numbers, Pages(*stage), {1263, 511}, 58, ink);
			Text(proj, numbers, clock, {1543, 511}, 58, ink);
		}
	}
	else {
		if (screen == GameScreen::Pause) DrawHUD(proj, -margin.x / scale, canvasSize.y + margin.y / scale);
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
	DrawMenu(proj);
}
