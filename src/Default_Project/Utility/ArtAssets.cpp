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

	// [비주얼 다듬기 2026-12-01] 지형 재질만: 종이 무광(Standard 셰이더 paperMatte·paperTone), 옆면 오림 테두리(borderTex)
	//  무광 0.6: 빛 방향에 따른 명암을 40%만 남기고 고른 밝기 0.94 쪽으로 당긴다.
	//  지금 방향광(Game_Scene.json, 위·앞·오른쪽에서)으로 앞면 밝기 배율이 0.65 → 0.83, 왼쪽 옆면 0.20 → 0.64, 윗면 1.07 → 0.99
	//  (셰이더가 더하는 0.1배 빛까지 넣으면 앞면이 그림 색의 90% 이상). 면마다 밝기 차이가 남아 3D 입체는 그대로 보인다
	const float kPaperMatte = 0.6f;
	const float kPaperTone = 0.94f;
	const float kBorderWidth = 0.16f;			// 오림 테두리 칸 폭(칸). 그림(256px = 1칸)의 1.5배로 키워 2D에서 15px쯤 보이게
	const float kBorderSlice = 28.0f / 256.0f;	// paper_cut_border.png 모서리 칸 28px (manifest notes)
	const float kScallopHeight = 0.32f;			// grass_scallop.png 높이(칸). manifest world_size_cells [2.56, 0.32]

	Material* moverMaterial = nullptr;

	// 레벨 theme마다 쓸 그림 폴더 이름을 앞에서부터 (BackdropFolder·DecorFolder·FrontStrip이 같이 쓴다)
	//  sunset은 그림이 없으면 가장 가까운 afternoon으로, night은 밝은 낮 그림이 어울리지 않아 대신하지 않는다
	vector<string> ThemeCandidates(const string& theme) {
		if (theme == "day" || theme == "morning") return { "morning" };
		if (theme == "afternoon") return { "afternoon" };
		if (theme == "sunset") return { "sunset", "afternoon" };
		if (theme == "night") return { "night" };
		return {};
	}

	// [비주얼 다듬기] 책 그림 이름 → 파일·세로 감싸기, 없을 때 대신 쓸 타일 그림과 곱할 색
	struct BookSpec {
		const char* name;
		const char* file;
		GLint wrapT;
		const char* fallback;
		glm::vec4 fallbackTint;
	};
	const BookSpec kBookSpecs[] = {
		{ "page",       "Textures/Book/page.png",       GL_REPEAT,        "Textures/Tiles/paper.png",     glm::vec4(1.0f, 0.99f, 0.95f, 1.0f) },	// 종이 면 (되풀이)
		{ "page_edge",  "Textures/Book/page_edge.png",  GL_CLAMP_TO_EDGE, "Textures/Tiles/paper.png",     glm::vec4(0.90f, 0.86f, 0.78f, 1.0f) },	// 책장 단면 (가로 되풀이)
		{ "cover_edge", "Textures/Book/cover_edge.png", GL_CLAMP_TO_EDGE, "Textures/Tiles/card_dark.png", glm::vec4(0.95f, 0.50f, 0.42f, 1.0f) },	// 표지 단면 (가로 되풀이)
		{ "table",      "Textures/Book/table.png",      GL_REPEAT,        "Textures/Tiles/card_dark.png", glm::vec4(0.82f, 0.62f, 0.48f, 1.0f) },	// 책상 (전용 그림이 없으면 골판지 색)
	};
	const char* kDecorFiles[] = {
		"tree_01.png", "tree_02.png", "bush_01.png", "bush_02.png", "bush_03.png",
		"flower_01.png", "flower_02.png", "flower_03.png", "grass_01.png", "grass_02.png", "rock_01.png", "mushroom_01.png",
	};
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
	PreloadDressing();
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
	// [비주얼 다듬기] 물결 잔디(grass_scallop: 윗줄 잔디, 아래로 물결이 늘어진 띠). 있으면 옆면 위 가장자리 띠만 이것으로 바꾼다.
	//  윗면은 지금처럼 paper_grass_top을 접어 깐다(물결 잔디의 잎 무늬를 윗면에 깔면 줄무늬가 너무 어지럽다)
	Texture* scallop = Optional("Textures/Tiles/grass_scallop.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
	Texture* edge = Load("Textures/Tiles/card_edge.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
	Texture* layers = Optional("Textures/Tiles/layered_edge.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
	Texture* border = Optional("Textures/Tiles/paper_cut_border.png", false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);	// 없으면 테두리 없이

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
			if (scallop) {
				m->SetTexture("grassLipTex", scallop);
				m->SetFloat("grassLipHeight", kScallopHeight);
			}
		}
		Texture* section = spec.cardEdge ? edge : layers;
		if (section && string(spec.material) != "Mover") {
			// 골판지는 물결 단면, 종이와 벽지는 겹친 종이 속지. 앞면의 벽지 무늬는 남긴다.
			m->SetTexture("bottomStripTex", section);
			m->SetFloat("bottomStripHeight", spec.cardEdge ? 0.34f : kStripHeight);
			m->SetFloat("cutEndPitch", spec.cardEdge ? 0.44f : 0.58f);
		}
		m->SetFloat("paperMatte", kPaperMatte);
		m->SetFloat("paperTone", kPaperTone);
		if (border) {
			m->SetTexture("borderTex", border);
			m->SetFloat("borderWidth", kBorderWidth);
			m->SetFloat("borderSlice", kBorderSlice);
		}
	}
	moverMaterial = materialChache["Mover"];
	if (!HasTile(moverMaterial)) moverMaterial = nullptr;

	// uniform 값은 재질이 아니라 셰이더 프로그램에 남는다. Material::Use는 자기가 가진 uniform만 다시 보내므로,
	// 띠가 없는 재질(Wall 등)이 앞서 그린 재질(Paper)의 띠 높이를 그대로 물려받지 않게 Standard 재질 모두에 켜고 끄는 값(띠·테두리 폭, 무광)을 적어 둔다.
	for (auto& [name, m] : materialChache) {
		if (m == nullptr || m->shaderProgram != it->second) continue;
		if (m->floatUniforms.find("uvWorldTile") == m->floatUniforms.end()) m->SetFloat("uvWorldTile", 0.0f);
		if (m->floatUniforms.find("topStripHeight") == m->floatUniforms.end()) m->SetFloat("topStripHeight", 0.0f);
		if (m->floatUniforms.find("bottomStripHeight") == m->floatUniforms.end()) m->SetFloat("bottomStripHeight", 0.0f);
		if (m->floatUniforms.find("cutEndPitch") == m->floatUniforms.end()) m->SetFloat("cutEndPitch", 0.0f);
		if (m->floatUniforms.find("borderWidth") == m->floatUniforms.end()) m->SetFloat("borderWidth", 0.0f);
		if (m->floatUniforms.find("grassLipHeight") == m->floatUniforms.end()) m->SetFloat("grassLipHeight", 0.0f);
		if (m->floatUniforms.find("paperMatte") == m->floatUniforms.end()) m->SetFloat("paperMatte", 0.0f);
	}
}

bool HasTile(Material* material) {
	return material != nullptr && material->GetFloat("uvWorldTile") > 0.0f;
}

// 공용 재질이라 레벨을 열 때마다 낮의 기본값 또는 그 장의 종이 밝기를 다시 지정한다.
void SetLevelPaperTone(const string& theme, bool hasLitLamp) {
	float tone = kPaperTone;
	if (hasLitLamp && theme == "sunset") tone = 0.82f;
	if (hasLitLamp && theme == "night") tone = 0.69f;
	for (const TileSpec& spec : kTiles) {
		auto it = materialChache.find(spec.material);
		if (it != materialChache.end() && HasTile(it->second)) it->second->SetFloat("paperTone", tone);
	}
}

Material* MoverMaterial() {
	return moverMaterial;
}

string BackdropFolder(const string& theme) {
	// theme마다 쓸 폴더를 앞에서부터 찾는다. 폴더(그 안 sky.png)가 아직 없으면 다음 후보, 다 없으면 ""(배경판 없이 책장 크림색)
	//  sunset은 그림이 없으면 가장 가까운 afternoon으로, night은 밝은 낮 하늘이 어울리지 않아 배경 없이 둔다
	for (const string& name : ThemeCandidates(theme)) {
		string folder = "Backgrounds/" + name + "/";
		if (ifstream("Assets/" + folder + "sky.png").good()) return folder;
	}
	return "";
}

// ---------------- [비주얼 다듬기] 책 무대 그림 ----------------

bool Exists(const string& file) {
	return ifstream("Assets/" + file).good();
}

Texture* Optional(const string& file, bool sprite, GLint wrapS, GLint wrapT) {
	auto it = textureChache.find("Assets/" + file);
	if (it != textureChache.end()) return it->second;
	if (!Exists(file)) return nullptr;
	return Load(file, sprite, wrapS, wrapT);
}

void BookTexture(const string& name, Texture*& texture, glm::vec4& tint) {
	texture = nullptr;
	tint = glm::vec4(1.0f);
	for (const BookSpec& spec : kBookSpecs) {
		if (name != spec.name) continue;
		// 종이·책상은 넓게 비스듬히 보이므로 밉맵(Texture::Default). 단면 띠는 세로로 한 장이라 세로 CLAMP_TO_EDGE
		texture = Optional(spec.file, false, GL_REPEAT, spec.wrapT);
		if (!texture) {
			texture = Optional(spec.fallback, false, GL_REPEAT, GL_REPEAT);
			tint = spec.fallbackTint;
		}
		return;
	}
}

Texture* BookStitch() {
	return Optional("Textures/Book/stitch.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
}

Texture* ShadowTexture() {
	return Optional("Sprites/shadow_blob.png", true, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
}

string DecorFolder(const string& theme) {
	for (const string& name : ThemeCandidates(theme)) {
		string folder = "Sprites/Decor/" + name + "/";
		for (const char* file : kDecorFiles) {
			if (Exists(folder + file)) return folder;
		}
	}
	return "";
}

Texture* FrontStrip(const string& theme) {
	for (const string& name : ThemeCandidates(theme)) {
		Texture* tex = Optional("Backgrounds/" + name + "/front.png", false, GL_REPEAT, GL_CLAMP_TO_EDGE);
		if (tex) return tex;
	}
	return nullptr;
}

void PreloadDressing() {
	Texture* tex = nullptr;
	glm::vec4 tint;
	for (const BookSpec& spec : kBookSpecs) BookTexture(spec.name, tex, tint);
	BookStitch();
	ShadowTexture();
	for (const char* theme : { "day", "afternoon", "sunset", "night" }) {
		FrontStrip(theme);
		string folder = DecorFolder(theme);
		if (folder.empty()) continue;
		for (const char* file : kDecorFiles) Optional(folder + file, false, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE);
	}
}

}
