#pragma once
#include "UIComponent.h"

struct AppContext;
class InputManager;
class StageFlow;
class PlayerHealth;
class DimensionSwitch;
class SpriteRenderer;
class Texture;
class Font;

enum class GameScreen { Title, Play, Pause, GameOver, Ending };
enum class MenuCommand { None, Start, Resume, Checkpoint, Retry, Title, Quit };

// 레벨 교체 뒤에도 남는 화면 오브젝트. 월드가 멈춰도 입력과 UI 그리기는 계속한다.
class GameScreens : public UIComponent {
public:
	static GameScreens* Attach(AppContext& ctx, bool directPlay);
	MenuCommand HandleInput(InputManager& input);
	void AfterWorldUpdate();
	void RenderUI(const glm::mat4& orthoProj) override;
	GameScreen GetScreen() const { return screen; }
	bool IsPlaying() const { return screen == GameScreen::Play; }

private:
	GameScreen screen = GameScreen::Title;
	int selected = 0;
	int mouseDownRow = -1;
	glm::vec2 lastMouse = glm::vec2(-10.0f);
	int gameOvers = 0;
	bool openingCover = false;
	StageFlow* stage = nullptr;
	PlayerHealth* health = nullptr;
	DimensionSwitch* dimension = nullptr;
	SpriteRenderer* playerSprite = nullptr;

	Texture *cover = nullptr, *lastPage = nullptr, *card = nullptr, *ticket = nullptr;
	Texture *button = nullptr, *heart = nullptr, *ribbon = nullptr, *letters = nullptr, *fragment = nullptr;
	Font* numbers = nullptr;

	void Show(GameScreen next);
	MenuCommand Choose(MenuCommand command);
	void DrawMenu(const glm::mat4& projection) const;
	void DrawHUD(const glm::mat4& projection, float left, float top) const;
};
