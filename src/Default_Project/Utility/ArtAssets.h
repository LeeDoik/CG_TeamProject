#pragma once
#include <string>
#include <vector>
#include <gl/glew.h>
using namespace std;

class Texture;
class Material;

// ======================================================================
//  아트 에셋 연결 (PR #11 그림 → 게임 화면)
//
//  [AI 작성, 담당자 검토·설명] 2026-11-30  기록: docs/AI_활용_기록.md
//
//  - 레벨 재질 → 타일 텍스처: Paper·Card·CardDark·Wall과 움직이는 발판(Mover)에 Assets/Textures/Tiles 그림을 입힌다.
//    엔진 구조(Material의 텍스처·uniform, MeshRenderer3D, Standard 셰이더)를 그대로 쓰고,
//    Standard 셰이더에 더한 [타일] uniform(uvWorldTile, 띠 2개)만 켠다. 다른 재질은 전과 같다.
//  - 레벨 theme → 배경 폴더(Assets/Backgrounds/...): day·morning → morning, afternoon → afternoon. 없으면 배경판을 놓지 않는다.
//  - 그림 파일은 처음 쓸 때 한 번 읽어 main.cpp의 textureChache에 둔다("Assets/" + 경로 키). 레벨을 바꿔도 다시 읽지 않는다.
//  크기·pivot 같은 숫자는 각 폴더의 manifest.json 값을 옮겨 적었다(LevelLoader.cpp [아트] 부분).
// ======================================================================
namespace ArtAssets {
	// main.cpp가 레벨 재질(Paper, Card, CardDark, Wall)을 만든 뒤 한 번 부른다. "Mover" 재질도 여기서 만든다
	void SetupTileMaterials();

	bool HasTile(Material* material);	// 타일 텍스처를 입힌 재질인가
	Material* MoverMaterial();			// 움직이는 발판 종이(mover_paper). SetupTileMaterials 전이면 nullptr

	// Assets/ 아래 그림 한 장. 처음 부를 때 읽고(Texture 생성자), 감싸기만 따로 정한다. 읽지 못하면 nullptr
	//  sprite = true : Texture::Sprite (밉맵 없는 GL_LINEAR) / false : Texture::Default (밉맵)
	Texture* Load(const string& file, bool sprite, GLint wrapS, GLint wrapT);
	Texture* Sprite(const string& file);	// Sprites/ 아래 소품 그림 (Texture::Sprite, CLAMP_TO_EDGE)

	// 레벨 theme → "Backgrounds/morning/" 같은 폴더. day·morning → morning, afternoon → afternoon,
	// sunset → sunset(없으면 afternoon), night → night(없으면 ""). 폴더가 없으면 오류 없이 ""(배경판 없음)
	string BackdropFolder(const string& theme);
}
