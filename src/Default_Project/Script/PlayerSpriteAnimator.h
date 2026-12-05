#pragma once
#include "Component.h"
#include <string>
using namespace std;

class Texture;
class SpriteRenderer;
class PlayerController;
class PlayerHealth;
class BoxCollider;
class ViewTransition;

enum class PlayerSpriteState {
	Idle,		// 가만히
	Walk,		// 걷기 네 프레임 반복
	JumpRise,	// 공중, 올라가는 중
	JumpFall,	// 공중, 내려가는 중
	Hurt,		// 책벌레 넉백 중
	Clear		// 스테이지 클리어
};

// 이번 프레임의 속도로 동작을 고르므로 PlayerController 다음에 붙인다.
class PlayerSpriteAnimator : public Component {
public:
	string folder = "Assets/Characters/PaperChild/";	// 그림과 manifest.json이 있는 폴더 (실행 폴더 기준)
	float walkFps = 8.0f;				// 걷기 그림 전환 속도(장/초)
	float walkSpeedThreshold = 0.1f;	// 수평 속도가 이보다 작으면 가만히 서 있는 것으로 본다
	float airborneDelay = 0.06f;		// 발판 이음새에서 낙하 그림이 번쩍이지 않도록 기다리는 시간(초)
	float blinkInterval = 0.1f;			// 무적 중 깜빡임 간격(초)
	float blinkAlpha = 0.3f;			// 깜빡일 때의 불투명도

	void Start() override;
	void Update(float deltaTime) override;

	// 클리어처럼 이동 속도와 무관한 상태의 그림을 고정한다.
	void SetOverrideState(PlayerSpriteState s);
	void ClearOverrideState();

	PlayerSpriteState GetState() const { return state; }
	bool IsFacingLeft() const { return facingLeft; }
	string GetFrameName() const { return frameName; }	// 지금 그리는 그림 이름 (디버그 출력용)

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	SpriteRenderer* sprite = nullptr;
	PlayerController* controller = nullptr;
	PlayerHealth* health = nullptr;		// 무적 중인지 읽는다 (없으면 깜빡이지 않는다)
	BoxCollider* box = nullptr;
	ViewTransition* view = nullptr;

	Texture* idleTex = nullptr;
	Texture* walkTex[4] = { nullptr, nullptr, nullptr, nullptr };
	Texture* jumpRiseTex = nullptr;
	Texture* jumpFallTex = nullptr;
	Texture* hurtTex = nullptr;		// 책벌레에 맞아 넉백 중
	Texture* clearTex = nullptr;	// 클리어 동작 그림

	PlayerSpriteState state = PlayerSpriteState::Idle;
	bool hasOverride = false;
	PlayerSpriteState overrideState = PlayerSpriteState::Idle;

	float walkTimer = 0.0f;
	int walkFrame = 0;
	float airTimer = 0.0f;
	float blinkTimer = 0.0f;		// 무적이 시작된 뒤 지난 시간 (깜빡임 박자)
	bool facingLeft = false;
	string frameName = "idle";

	Texture* LoadFrame(const string& name);
	void FitToManifest();
	void ApplyFrame();
};
