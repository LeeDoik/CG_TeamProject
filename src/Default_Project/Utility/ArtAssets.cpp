#include "ArtAssets.h"
#include "Texture.h"
#include "Material.h"
#include <map>
#include <iostream>
#include <fstream>

// main.cpp에서 만든 셰이더·재질·텍스처 캐시
extern map<string, GLuint> shaders;
extern map<string, Material*> materialChache;
extern map<string, Texture*> textureChache;

namespace {
	// 재질 이름 → 타일 그림 (Assets/Textures/manifest.json의 use 칸)
	//  grassTop : 옆면 위 가장자리에 잔디 띠(paper_grass_top), 윗면은 잔디 종이
	//  cardEdge : 옆면 아래 가장자리에 골판지 단면 띠(card_edge)
	//  tileWorld: 그림 한 장이 덮는 월드 크기(칸). manifest는 1칸이지만 벽지는 1칸이면 꽃이 너무 잘아 회색 잡무늬로 보여 2칸으로 키웠다
	struct TileSpec {
		const char* material;
		const char* tile;
		bool grassTop;
		bool cardEdge;
		float tileWorld;
	};
	const TileSpec kTiles[] = {
		{ "Paper",    "Textures/Tiles/paper.png",          true,  false, 1.0f },	// 크림 종이 바닥
		{ "Card",     "Textures/Tiles/card.png",           true,  true,  1.0f },	// 앞줄 골판지 (밝음)
		{ "CardDark", "Textures/Tiles/card_dark.png",      true,  true,  1.0f },	// 안쪽 줄 골판지 (어두움, 깊이 구분)
		{ "Wall",     "Textures/Tiles/wall_wallpaper.png", false, false, 2.0f },	// 꽃무늬 벽지
		{ "Mover",    "Textures/Tiles/mover_paper.png",    false, false, 1.0f },	// 움직이는 발판 파란 종이
	};

	const float kStripHeight = 0.25f;	// 띠 그림 높이 = 0.25칸 (manifest world_size_cells [1, 0.25])

	Material* moverMaterial = nullptr;
}

namespace ArtAssets {

Texture* Load(const string& file, bool sprite, GLint wrapS, GLint wrapT) {
	string key = "Assets/" + file;
	auto it = textureChache.find(key);
	if (it != textureChache.end()) return it->second;

	Texture* tex = new Texture(file, sprite ? Texture::Sprite : Texture::Default);
	if (tex->id == 0) {
		delete tex;
		textureChache[key] = nullptr;	// 없는 파일을 매번 다시 읽지 않게
		return nullptr;
	}

	// 감싸기만 manifest 권장대로 바꾼다 (Texture 생성자는 Default = REPEAT, Sprite = CLAMP_TO_EDGE).
	//  띠·배경은 가로 REPEAT, 세로 CLAMP_TO_EDGE: 세로로 되풀이하면 반대쪽 끝 줄이 가장자리에 번져 들어온다
	glBindTexture(GL_TEXTURE_2D, tex->id);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrapS);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrapT);
	glBindTexture(GL_TEXTURE_2D, 0);

	textureChache[key] = tex;
	return tex;
}

Texture* Sprite(const string& file) {
	return Load("Sprites/" + file, true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
}

// 배경은 manifest대로 밉맵 없이 GL_LINEAR. 2D·3D 모두 화면에서 1.3배 넘게 줄어드는 곳이 없어(LevelLoader 배경판 배치) 밉맵이 필요 없고,
// 밉맵을 만들지 않으면 메모리가 1/3 줄고 읽는 시간도 짧다
Texture* Backdrop(const string& folder, const string& layer) {
	return Load(folder + layer + ".png", true, GL_REPEAT, GL_CLAMP_TO_EDGE);
}

void Setup() {
	SetupTileMaterials();
	PreloadBackdrops();
	PreloadSprites();
}

void PreloadSprites() {
	const char* files[] = {
		"spike.png", "flag_off.png", "flag_on.png", "fragment.png",
		"fragment_sparkle_01.png", "fragment_sparkle_02.png", "fragment_sparkle_03.png", "fragment_sparkle_04.png",
		"lamp.png", "lamp_glow.png",
		"bookworm_walk_01.png", "bookworm_walk_02.png", "bookworm_walk_03.png", "bookworm_walk_04.png", "bookworm_squashed.png",
	};
	for (const char* file : files) Sprite(file);
}

void PreloadBackdrops() {
	for (const char* theme : { "day", "afternoon", "sunset", "night" }) {
		string folder = BackdropFolder(theme);
		if (folder.empty()) continue;
		for (const char* layer : { "sky", "far", "near" }) Backdrop(folder, layer);	// 이미 읽은 폴더는 캐시에서 바로 돌려준다
	}
}

void SetupTileMaterials() {
	auto it = shaders.find("Standard");
	if (it == shaders.end()) return;
	if (materialChache.find("Mover") == materialChache.end()) materialChache["Mover"] = new Material(it->second);

	// 띠는 가로 REPEAT, 세로 CLAMP_TO_EDGE. 밉맵을 써서 3D에서 비스듬히 볼 때 지글거리지 않게 한다
	//  (잔디 띠의 투명한 텍셀은 Texture가 이웃 색으로 채워 두므로 밉맵이 가장자리를 어둡게 만들지 않는다)
	Texture* grass = Load("Textures/Tiles/paper_grass_top.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
	Texture* edge = Load("Textures/Tiles/card_edge.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);

	for (const TileSpec& spec : kTiles) {
		auto mat = materialChache.find(spec.material);
		if (mat == materialChache.end() || mat->second == nullptr) continue;
		Texture* tile = Load(spec.tile, false, GL_REPEAT, GL_REPEAT);
		if (!tile) continue;	// 그림이 없으면 main.cpp의 임시 색 그대로

		Material* m = mat->second;
		m->SetVec4("tColor", vec4(1.0f));	// 그림 색 그대로 (임시 색을 곱하지 않는다)
		m->SetTexture("mainTex", tile);
		m->SetFloat("uvWorldTile", spec.tileWorld);
		if (spec.grassTop && grass) {
			m->SetTexture("topStripTex", grass);
			m->SetFloat("topStripHeight", kStripHeight);
		}
		if (spec.cardEdge && edge) {
			m->SetTexture("bottomStripTex", edge);
			m->SetFloat("bottomStripHeight", kStripHeight);
		}
	}
	moverMaterial = materialChache["Mover"];
	if (!HasTile(moverMaterial)) moverMaterial = nullptr;

	// uniform 값은 재질이 아니라 셰이더 프로그램에 남는다. Material::Use는 자기가 가진 uniform만 다시 보내므로,
	// 띠가 없는 재질(Wall 등)이 앞서 그린 재질(Paper)의 띠 높이를 그대로 물려받지 않게 Standard 재질 모두에 세 값을 적어 둔다.
	for (auto& [name, m] : materialChache) {
		if (m == nullptr || m->shaderProgram != it->second) continue;
		if (m->floatUniforms.find("uvWorldTile") == m->floatUniforms.end()) m->SetFloat("uvWorldTile", 0.0f);
		if (m->floatUniforms.find("topStripHeight") == m->floatUniforms.end()) m->SetFloat("topStripHeight", 0.0f);
		if (m->floatUniforms.find("bottomStripHeight") == m->floatUniforms.end()) m->SetFloat("bottomStripHeight", 0.0f);
	}
}

bool HasTile(Material* material) {
	return material != nullptr && material->GetFloat("uvWorldTile") > 0.0f;
}

Material* MoverMaterial() {
	return moverMaterial;
}

string BackdropFolder(const string& theme) {
	// theme마다 쓸 폴더를 앞에서부터 찾는다. 폴더(그 안 sky.png)가 아직 없으면 다음 후보, 다 없으면 ""(배경판 없이 책장 크림색)
	//  sunset은 그림이 없으면 가장 가까운 afternoon으로, night은 밝은 낮 하늘이 어울리지 않아 배경 없이 둔다
	vector<string> candidates;
	if (theme == "day" || theme == "morning") candidates = { "morning" };
	else if (theme == "afternoon") candidates = { "afternoon" };
	else if (theme == "sunset") candidates = { "sunset", "afternoon" };
	else if (theme == "night") candidates = { "night" };

	for (const string& name : candidates) {
		string folder = "Backgrounds/" + name + "/";
		if (ifstream("Assets/" + folder + "sky.png").good()) return folder;
	}
	return "";
}

}
