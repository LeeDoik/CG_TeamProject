#pragma once
#include "UIComponent.h"
#include "Font.h"
#include "TitleBook.h"
#include <memory>
#include <vector>

struct AppContext;
class InputManager;
class StageFlow;
class PlayerHealth;
class DimensionSwitch;
class SpriteRenderer;
class Texture;
class Transform;
class ViewTransition;

enum class GameScreen { Title, Play, Pause, GameOver, Ending };
enum class MenuCommand { None, Start, Resume, Checkpoint, Retry, Title, Quit, ToggleHints };

// 레벨 교체 뒤에도 남는 화면 오브젝트. 월드가 멈춰도 입력과 UI 그리기는 계속한다.
class GameScreens : public UIComponent {
public:
	explicit GameScreens(bool& sessionHints) : hintsEnabled(sessionHints) {}
	static GameScreens* Attach(AppContext& ctx, bool directPlay, bool& hintsEnabled);
	static constexpr GLuint gaugeStencilBit = 1;
	static bool InFrontOfGauge(Object& object);
	static void MarkPlatformEdges(const AppContext& ctx, Camera& camera, glm::vec4 viewport);
	MenuCommand HandleInput(InputManager& input);
	void AdvancePage(float deltaTime);
	void DrawTitleBook(float aspect);
	void CloseTitleBook();
	bool ShowsTitleStage() const;
	float BookOpacity() const;
	void EndTitleStage();
	bool RunsWorld() const;
	bool IsPrimingPage() const;
	void AfterWorldUpdate();
	void RenderUI(const glm::mat4& orthoProj) override;
	GameScreen GetScreen() const { return screen; }
	bool IsPlaying() const { return screen == GameScreen::Play; }

private:
	bool& hintsEnabled; // 새 장면을 열어도 main이 실행 동안 보관하는 같은 설정을 쓴다.
	GameScreen screen = GameScreen::Title;
	int selected = 0;
	int mouseDownRow = -1;
	glm::vec2 lastMouse = glm::vec2(-10.0f);
	int gameOvers = 0;
	// 표지를 닫듯 화면을 덮은 뒤 장을 교체하고, 반대쪽으로 종이를 걷는다.
	enum class PagePhase { Idle, Covering, Covered, Revealing, Chapter, Opening, FirstChapter, Closing };
	PagePhase phase = PagePhase::Idle;
	float phaseTime = 0.0f;
	bool directLevel = false;
	StageFlow* stage = nullptr;
	PlayerHealth* health = nullptr;
	DimensionSwitch* dimension = nullptr;
	SpriteRenderer* playerSprite = nullptr;

	Texture *titleLogo = nullptr, *lastPage = nullptr, *card = nullptr, *ticket = nullptr;
	Texture *button = nullptr, *heart = nullptr, *ribbon = nullptr, *letters = nullptr, *fragment = nullptr;
	Texture *leaf = nullptr, *fold = nullptr;
	Font* numbers = nullptr;

	Transform* playerTransform = nullptr;
	std::unique_ptr<Font> hintFont;
	int hintStage = 0;
	std::string hintText;
	std::vector<std::string> hintLines;
	struct HintKey { std::string label; int row; float centerX, width; };
	std::vector<HintKey> hintKeys;
	float hintWidth = 0.0f;
	float hintOpacity = 0.0f;
	Texture* paperFinish = nullptr;

	TitleBook titleBook;
	float titleIdle = 0.0f;
	ViewTransition* titleView = nullptr;

	void UpdateHint(float deltaTime);
	void LayoutHint();
	void DrawHint(const glm::mat4& projection, float bottom) const;

	void Show(GameScreen next);
	MenuCommand Choose(MenuCommand command);
	void DrawMenu(const glm::mat4& projection) const;
	bool IsPageSettled() const;
	void SetPhase(PagePhase next);
	void FinishOpening(bool skipped);
	void DrawClear(const glm::mat4& projection) const;
	void DrawChapter(const glm::mat4& projection, float top, float elapsed) const;
	void DrawPageTurn(const glm::mat4& projection, glm::vec2 viewport) const;
	void DrawGauge(const glm::mat4& projection, float bottom) const;
	void DrawHUD(const glm::mat4& projection, glm::vec2 bottomLeft) const;
};
