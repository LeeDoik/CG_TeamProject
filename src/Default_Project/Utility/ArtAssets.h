#pragma once
#include <string>
#include <vector>
#include <gl/glew.h>
#include <gl/glm/glm.hpp>
using namespace std;

class Texture;
class Material;

// 레벨 재질과 배경에 쓸 텍스처를 장 사이에 공유한다.
namespace ArtAssets {
	// 장 전환이나 피격 순간에 PNG를 처음 풀지 않도록 시작할 때 읽어 둔다.
	void Setup();

	// 레벨 타일과 움직이는 발판 재질을 준비한다.
	void SetupTileMaterials();
	void SetLevelPaperTone(const string& theme, bool hasLitLamp);

	void PreloadBackdrops();	// 있는 theme 폴더의 배경판(2048×1024 세 장씩)
	void PreloadSprites();		// Assets/Sprites의 소품 그림 전부

	bool HasTile(Material* material);	// 타일 텍스처를 입힌 재질인가
	Material* MoverMaterial();			// 움직이는 발판 종이(mover_paper). SetupTileMaterials 전이면 nullptr

	// Assets 아래의 그림을 캐시한다. sprite가 켜지면 밉맵 없이 읽는다.
	Texture* Load(const string& file, bool sprite, GLint wrapS, GLint wrapT);
	Texture* Sprite(const string& file);	// Sprites/ 아래 소품 그림 (Texture::Sprite, CLAMP_TO_EDGE)
	Texture* Backdrop(const string& folder, const string& layer);	// 배경은 가로로만 반복한다.

	bool Exists(const string& file);	// Assets/ 아래 파일이 있나
	Texture* Optional(const string& file, bool sprite, GLint wrapS, GLint wrapT);	// 없는 그림은 오류 출력 없이 건너뛴다.
	// 책 텍스처가 없으면 종이나 골판지 타일에 색을 입힌다.
	void BookTexture(const string& name, Texture*& texture, glm::vec4& tint);
	Texture* BookStitch();		// 가로로 반복할 실밥 텍스처
	Texture* ShadowTexture();	// 텍스처가 없으면 FootShadow에서 타원을 만든다.
	string DecorFolder(const string& theme);	// 테마의 장식 폴더. 없으면 빈 문자열
	Texture* FrontStrip(const string& theme);	// 앞쪽 수풀은 테마 폴더의 front.png를 가로로 반복한다.
	void PreloadDressing();	// 책과 장식 텍스처 미리 읽기

	// 테마에 맞는 배경 폴더. 노을은 오후 그림으로 대체할 수 있다.
	string BackdropFolder(const string& theme);
}
