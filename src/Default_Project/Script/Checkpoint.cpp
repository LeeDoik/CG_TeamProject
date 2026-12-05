#include "Checkpoint.h"
#include "Object.h"
#include "MeshRenderer3D.h"
#include "SpriteRenderer.h"
#include "ArtAssets.h"

// 깃발 색에 쓰는 공용 재질
extern map<string, Material*> materialChache;

// 깃발 상태에 맞춰 재질과 스프라이트를 함께 바꾼다.
void Checkpoint::SetActive(bool on) {
	MeshRenderer3D* mr = gameObject->GetComponent<MeshRenderer3D>();
	if (mr) mr->materials[0] = materialChache[on ? "DarkYellow" : "Green"];

	SpriteRenderer* sr = gameObject->GetComponent<SpriteRenderer>();
	Texture* flag = ArtAssets::Sprite(on ? "flag_on.png" : "flag_off.png");
	if (sr && flag) sr->texture = flag;
}
