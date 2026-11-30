#include "Checkpoint.h"
#include "Object.h"
#include "MeshRenderer3D.h"
#include "SpriteRenderer.h"
#include "ArtAssets.h"

// main.cpp에서 만든 재질 캐시 (LevelLoader.cpp와 같은 방식)
extern map<string, Material*> materialChache;

// 깃발의 재질(색)을 바꾼다. 색은 main.cpp에 이미 있는 임시 색을 쓴다.
// [아트] 깃발 그림(LevelLoader가 붙인 SpriteRenderer)이 있으면 꺼짐/켜짐 그림도 바꾼다. 임시 상자는 감춰져 있다
void Checkpoint::SetActive(bool on) {
	MeshRenderer3D* mr = gameObject->GetComponent<MeshRenderer3D>();
	if (mr) mr->materials[0] = materialChache[on ? "DarkYellow" : "Green"];

	SpriteRenderer* sr = gameObject->GetComponent<SpriteRenderer>();
	Texture* flag = ArtAssets::Sprite(on ? "flag_on.png" : "flag_off.png");
	if (sr && flag) sr->texture = flag;
}
