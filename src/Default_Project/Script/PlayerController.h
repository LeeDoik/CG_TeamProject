#pragma once
#include "Component.h"
#include <vector>
#include <gl/glm/glm.hpp>
using namespace glm;

class Transform;
class BoxCollider;
class ViewTransition;
class StageFlow;

// RigidBody 없이 축별로 충돌을 푼다. 2D에서는 플레이어 상자를 깊이 방향으로 늘려 같은 OBB 검사를 쓴다.
class PlayerController : public Component {
public:
	float moveSpeed = 5.0f;			// 좌우 이동(칸/초)
	float depthSpeed = 4.0f;		// 깊이 이동(칸/초), 3D에서만
	float jumpSpeed = 11.0f;		// 점프 순간 위쪽 속도
	float gravity = 30.0f;			// 중력 가속도(칸/초²)
	float maxFallSpeed = 20.0f;		// 최대 낙하 속도(칸/초)
	float lowJumpGravityScale = 2.0f;	// 올라가는 중에 Space를 떼면 중력 배수 (낮은 점프)
	float jumpBufferTime = 0.12f;	// 착지 직전 점프 입력을 미리 받아 두는 시간
	float coyoteTime = 0.08f;		// 발판을 벗어난 뒤에도 점프를 받아 주는 시간

	float skin = 0.005f;			// 충돌 면과 남기는 간격(칸)
	float maxStep = 0.25f;			// 얇은 발판을 관통하지 않게 나눠 움직이는 거리(칸)
	float groundProbe = 0.05f;		// 발밑을 확인하는 거리
	float stepUpLimit = 0.3f;		// 올라오는 발판에 발이 이만큼까지 파묻히면 발판 위로 올린다
	float depth2D = 100.0f;			// 레벨의 모든 깊이를 덮는 2D 상자의 깊이(칸)
									// 너무 늘리면 OBB의 허용 오차가 skin보다 커져 바닥에 걸린다.

	float stompBounceSpeed = 8.0f;	// 책벌레를 밟고 튀어 오르는 속도(칸/초)
	float knockbackSpeedX = 5.0f;	// 피격 시 옆으로 튕기는 속도(칸/초)
	float knockbackSpeedY = 6.0f;	// 피격 시 위로 튕기는 속도(칸/초)
	float knockbackLockTime = 0.25f;	// 넉백 후 입력을 막는 시간(초)

	void Start() override;
	void Update(float deltaTime) override;

	// 접지 여부는 직전 이동에서 찾은 발판을 기준으로 한다.
	bool IsGrounded() const { return ground != nullptr; }
	vec3 GetVelocity() const { return velocity; }
	BoxCollider* GetGround() const { return ground; }	// 현재 차원의 지지면
	BoxCollider* FindPlatformBelow();		// 공중에서 펼칠 때 기준으로 삼을 발판
	vec3 GetFootPosition() const;			// 충돌 상자 바닥 가운데
	bool OverlapsAny2D();					// 2D로 접으면 지형이나 가시와 겹치는지 검사한다.
	void SetDepth(float z);					// 펼칠 때 플레이어의 깊이를 맞춘다.
	void RideAlong(vec3 delta, BoxCollider* platform);	// 서 있는 발판의 변위만큼 이동한다.
	void Respawn(vec3 footPosition);		// 발을 기준으로 부활 위치를 잡는다.

	void StompBounce();						// 책벌레를 밟은 후 반동
	void Knockback(float dirX);				// dirX는 책벌레 반대 방향의 부호다.
	bool IsControlLocked() const { return controlLockTimer > 0.0f; }	// 넉백 중의 조작 잠금 상태
	float GetFootYBeforeMove() const { return footYBeforeMove; }		// 이번 프레임에 움직이기 전의 발 높이 (밟기 판정)

	static Component* CreateFromJson(Object* obj, const json& props, const map<string, Object*>& spawnedObjects);

private:
	Transform* tr = nullptr;
	BoxCollider* box = nullptr;
	Object* viewObj = nullptr;
	ViewTransition* view = nullptr;
	StageFlow* stage = nullptr;		// 스테이지 클리어 대기·엔딩 동안은 멈춘다

	vec3 velocity = vec3(0.0f);

	BoxCollider* ground = nullptr;		// 지난 Update 끝에 발밑에 있던 발판 (없으면 공중)
	vector<BoxCollider*> ignored;		// 이미 겹친 채 시작해서 빠져나갈 때까지 무시하는 상자

	float jumpBufferTimer = 0.0f;	// 0보다 크면 점프 입력이 남아 있음
	float coyoteTimer = 0.0f;		// 0보다 크면 공중이어도 점프 가능
	float controlLockTimer = 0.0f;	// 넉백 후 남은 조작 잠금 시간
	float footYBeforeMove = 0.0f;	// 이번 프레임에 움직이기 전의 발 높이

	bool depthIgnored = false;		// 지금 충돌 상자가 z로 늘어나 있는지 (2D)
	float baseSizeZ = 1.0f;			// 원래 BoxCollider::size.z
	float baseDepth = 1.0f;			// 원래 충돌 상자 깊이(칸)

	void SetDepthIgnored(bool ignore);
	vector<BoxCollider*> GetSolids();
	bool Overlaps(BoxCollider* other);
	bool IsIgnored(BoxCollider* other) const;

	void HandleStartOverlaps();
	bool StepUpOnto(BoxCollider* other);
	void UpdateVelocity(float deltaTime, bool is3D);
	bool MoveAxis(int axis, float amount, BoxCollider* skip = nullptr);
	BoxCollider* FindGround();
};
