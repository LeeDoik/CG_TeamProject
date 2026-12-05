// Windows 문자 변환 헤더가 다른 헤더의 min/max와 충돌하지 않게 먼저 포함한다.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "LevelLoader.h"
#include "Object.h"
#include "Transform.h"
#include "Mesh.h"
#include "Material.h"
#include "MeshRenderer3D.h"
#include "Light.h"
#include "BoxCollider.h"
#include "PlayerController.h"
#include "MovingPlatform.h"
#include "Checkpoint.h"
#include "PageFragment.h"
#include "Spike.h"
#include "BookWorm.h"
#include "SpriteRenderer.h"
#include "LevelArt.h"
#include "ArtAssets.h"
#include "ViewTransition.h"
#include "BookStage.h"
#include <fstream>
#include <sstream>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <algorithm>

// 공용 메시와 재질 캐시
extern map<string, Mesh*> meshChache;
extern map<string, Material*> materialChache;

namespace {
	const char* kDefaultMaterial = "Paper";		// 재질을 생략하거나 찾지 못했을 때 쓸 종이 재질
	const size_t kAnyCount = SIZE_MAX;			// 단어 수가 정해지지 않은 문장


	// CP949 등 UTF-8이 아닌 레벨 입력을 걸러 낸다.
	bool IsUtf8(const string& s) {
		if (s.empty()) return true;
		return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0) > 0;
	}

	// UTF-8 레벨 문구를 엔진 로그와 같은 Windows 코드 페이지로 출력한다.
	string ToConsole(const string& utf8) {
		int wideLen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
		if (wideLen <= 0) return utf8;
		wstring wide(wideLen, L'\0');
		MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), wide.data(), wideLen);

		int len = WideCharToMultiByte(CP_ACP, 0, wide.data(), wideLen, nullptr, 0, nullptr, nullptr);
		string out(len, '\0');
		WideCharToMultiByte(CP_ACP, 0, wide.data(), wideLen, out.data(), len, nullptr, nullptr);
		return out;
	}

	// 줄 끝의 CR과 앞뒤 공백을 제거한다.
	string Trim(const string& s) {
		const char* spaces = " \t\r\n";
		size_t begin = s.find_first_not_of(spaces);
		if (begin == string::npos) return "";
		size_t end = s.find_last_not_of(spaces);
		return s.substr(begin, end - begin + 1);
	}

	// 앞의 count개 단어를 빼되 나머지 문장의 띄어쓰기는 보존한다.
	string TextAfterWords(const string& line, int count) {
		size_t pos = 0;
		for (int i = 0; i < count && pos != string::npos; ++i) {
			pos = line.find_first_not_of(" \t", pos);	// 단어 시작
			pos = line.find_first_of(" \t", pos);		// 단어 끝
		}
		if (pos == string::npos) return "";
		return Trim(line.substr(pos));
	}


	// 끝까지 읽힌 유한한 수만 허용한다.
	bool ToFloat(const string& s, float& out) {
		auto [end, ec] = from_chars(s.data(), s.data() + s.size(), out);
		return ec == errc{} && end == s.data() + s.size() && std::isfinite(out);
	}

	bool ToInt(const string& s, int& out) {
		auto [end, ec] = from_chars(s.data(), s.data() + s.size(), out);
		return ec == errc{} && end == s.data() + s.size();
	}

	// 값 개수가 틀리면 필요한 형식을 돌려준다.
	bool CheckCount(const vector<string>& args, size_t minCount, size_t maxCount, const string& usage, string& error) {
		if (args.size() >= minCount && args.size() <= maxCount) return true;
		error = "값 개수가 틀렸습니다(" + to_string(args.size()) + "개). 형식: " + usage;
		return false;
	}

	// 숫자 변환이 실패하면 해당 값의 위치를 알려 준다.
	bool ReadNumbers(const vector<string>& args, size_t first, size_t count, float* out, string& error) {
		for (size_t i = 0; i < count; ++i) {
			if (!ToFloat(args[first + i], out[i])) {
				error = to_string(first + i + 1) + "번째 값이 숫자가 아닙니다: " + ToConsole(args[first + i]);
				return false;
			}
		}
		return true;
	}

	// 충돌 상자와 메시에는 양수 크기만 허용한다.
	bool CheckSize(vec3 size, string& error) {
		if (size.x > 0.0f && size.y > 0.0f && size.z > 0.0f) return true;
		error = "크기 w h d는 0보다 커야 합니다";
		return false;
	}


	// 한 줄의 값을 모두 검사한 뒤 레벨에 추가한다.
	bool ParseLine(const string& line, int lineNo, LevelData& level, string& error) {
		if (!IsUtf8(line)) {
			error = "UTF-8이 아닌 글자가 있습니다. 파일을 UTF-8로 저장하세요";
			return false;
		}

		istringstream words{ line };
		string keyword;
		words >> keyword;
		vector<string> args;
		for (string word; words >> word; ) args.push_back(word);

		float v[10];	// mover 한 줄에 필요한 숫자는 최대 10개다.

		if (keyword == "name" || keyword == "subtitle") {
			// 키워드 뒤 전체가 문장
			if (!CheckCount(args, 1, kAnyCount, keyword + " 문장", error)) return false;
			if (keyword == "name") level.name = TextAfterWords(line, 1);
			else level.subtitle = TextAfterWords(line, 1);
		}
		else if (keyword == "page") {
			int page;
			if (!CheckCount(args, 1, 1, "page 번호", error)) return false;
			if (!ToInt(args[0], page)) {
				error = "page 값은 정수여야 합니다: " + ToConsole(args[0]);
				return false;
			}
			level.page = page;
		}
		else if (keyword == "next") {
			if (!CheckCount(args, 1, 1, "next 파일이름", error)) return false;
			level.next = args[0];
		}
		else if (keyword == "theme") {
			if (!CheckCount(args, 1, 1, "theme day|afternoon|sunset|night", error)) return false;
			const string& t = args[0];
			if (t != "day" && t != "afternoon" && t != "sunset" && t != "night") {
				error = "theme 값은 day, afternoon, sunset, night 중 하나여야 합니다: " + ToConsole(t);
				return false;
			}
			level.theme = t;
		}
		else if (keyword == "killY") {
			if (!CheckCount(args, 1, 1, "killY 높이", error) || !ReadNumbers(args, 0, 1, v, error)) return false;
			level.killY = v[0];
			level.hasKillY = true;
		}
		else if (keyword == "start") {
			if (!CheckCount(args, 3, 3, "start x y z", error) || !ReadNumbers(args, 0, 3, v, error)) return false;
			level.start = vec3(v[0], v[1], v[2]);
			level.hasStart = true;
		}
		else if (keyword == "block" || keyword == "spike") {
			// 일곱 번째 재질 이름은 생략할 수 있다.
			if (!CheckCount(args, 6, 7, keyword + " x y z w h d [재질]", error) || !ReadNumbers(args, 0, 6, v, error)) return false;
			LevelBox box{ vec3(v[0], v[1], v[2]), vec3(v[3], v[4], v[5]), args.size() == 7 ? args[6] : "", lineNo };
			if (!CheckSize(box.size, error)) return false;
			if (keyword == "block") level.blocks.push_back(box);
			else level.spikes.push_back(box);
		}
		else if (keyword == "mover") {
			// mover는 재질 이름 뒤에 진폭과 주기가 온다.
			if (!CheckCount(args, 11, 11, "mover x y z w h d 재질 ax ay az 주기", error)
				|| !ReadNumbers(args, 0, 6, v, error) || !ReadNumbers(args, 7, 4, v + 6, error)) return false;
			LevelMover mover{ vec3(v[0], v[1], v[2]), vec3(v[3], v[4], v[5]), args[6], vec3(v[6], v[7], v[8]), v[9], lineNo };
			if (!CheckSize(mover.size, error)) return false;
			if (mover.period <= 0.0f) {	// sin(2π t / 주기)에서 0으로 나누지 않게
				error = "주기는 0보다 커야 합니다";
				return false;
			}
			level.movers.push_back(mover);
		}
		else if (keyword == "worm") {
			if (!CheckCount(args, 5, 5, "worm x y z 범위 속도", error) || !ReadNumbers(args, 0, 5, v, error)) return false;
			level.worms.push_back({ vec3(v[0], v[1], v[2]), v[3], v[4], lineNo });
		}
		else if (keyword == "checkpoint" || keyword == "fragment") {
			if (!CheckCount(args, 3, 3, keyword + " x y z", error) || !ReadNumbers(args, 0, 3, v, error)) return false;
			LevelPoint point{ vec3(v[0], v[1], v[2]), lineNo };
			if (keyword == "checkpoint") level.checkpoints.push_back(point);
			else level.fragments.push_back(point);
		}
		else if (keyword == "lamp") {
			if (!CheckCount(args, 4, 4, "lamp x y z 밝기", error) || !ReadNumbers(args, 0, 4, v, error)) return false;
			level.lamps.push_back({ vec3(v[0], v[1], v[2]), v[3], lineNo });
		}
		else if (keyword == "hint") {
			// 숫자 2개 뒤는 모두 문장
			if (!CheckCount(args, 3, kAnyCount, "hint x시작 x끝 문장", error) || !ReadNumbers(args, 0, 2, v, error)) return false;
			level.hints.push_back({ v[0], v[1], TextAfterWords(line, 3), lineNo });
		}
		else {
			error = "알 수 없는 키워드입니다: " + ToConsole(keyword);
			return false;
		}
		return true;
	}


	// 씬을 순회하는 도중에도 불러올 수 있도록 새 오브젝트는 대기 목록에 둔다.
	Object* NewObject(AppContext& ctx, const string& name) {
		ctx.pendingHierarchy.push_back(make_unique<Object>(ctx, name));
		return ctx.pendingHierarchy.back().get();
	}

	// 원본 큐브의 한 변은 2이므로 필요한 크기를 메시 크기로 나눠 스케일을 구한다.
	Object* CreateBox(AppContext& ctx, const string& name, vec3 center, vec3 size, Material* material) {
		Object* obj = NewObject(ctx, name);
		Mesh* cube = meshChache["Cube"];

		Transform* tr = obj->GetComponent<Transform>();
		vec3 scale = size / (cube->maxPos - cube->minPos);
		tr->SetLocalPosition(center);
		tr->SetLocalScale(scale.x, scale.y, scale.z);

		obj->AddComponent<MeshRenderer3D>(cube, material);
		return obj;
	}

	// 소품 좌표는 발 기준이다. 상자 중심을 높이의 절반만큼 올린다.
	Object* CreateOnFloor(AppContext& ctx, const string& name, vec3 foot, vec3 size, Material* material) {
		return CreateBox(ctx, name, foot + vec3(0.0f, 0.5f * size.y, 0.0f), size, material);
	}

	// 재질을 찾지 못해도 해당 블록은 기본 재질로 만든다.
	Material* FindMaterial(const string& name, const LevelData& level, int line) {
		if (!name.empty()) {
			auto it = materialChache.find(name);
			if (it != materialChache.end()) return it->second;
			cout << level.file << ":" << line << ": 경고: 재질이 엔진에 없어 기본 재질(" << kDefaultMaterial
				<< ")을 씁니다: " << ToConsole(name) << endl;
		}
		return materialChache[kDefaultMaterial];
	}

	// 레벨의 start는 발 위치이므로 충돌 상자의 반높이를 더해 중심을 놓는다.
	void PlacePlayer(AppContext& ctx, const LevelData& level) {
		for (auto& obj : ctx.Hierarchy) {
			if (!obj->GetComponent<PlayerController>()) continue;

			Transform* tr = obj->GetComponent<Transform>();
			BoxCollider* box = obj->GetComponent<BoxCollider>();
			float footToCenter = 0.0f;
			if (box) footToCenter = (0.5f * box->size.y - box->center.y) * tr->scale.y;

			tr->SetLocalPosition(level.start + vec3(0.0f, footToCenter, 0.0f));
			return;
		}
		cout << "[레벨] 경고: PlayerController가 붙은 오브젝트가 없어 start를 쓰지 못했습니다" << endl;
	}

	// 불러온 레벨과 힌트를 콘솔에 표시한다.
	void PrintSummary(const LevelData& level, int skippedLines) {
		cout << "[레벨] " << level.file << ": " << ToConsole(level.name) << " / " << ToConsole(level.subtitle)
			<< " / page " << level.page << " / theme " << level.theme
			<< " / next " << (level.next.empty() ? "(엔딩)" : ToConsole(level.next)) << endl;
		cout << "[레벨] 발판 " << level.blocks.size() << ", 움직이는 발판 " << level.movers.size()
			<< ", 가시 " << level.spikes.size() << ", 책벌레 " << level.worms.size()
			<< ", 체크포인트 " << level.checkpoints.size() << ", 조각 " << level.fragments.size()
			<< ", 등불 " << level.lamps.size() << ", 힌트 " << level.hints.size()
			<< ", 건너뛴 줄 " << skippedLines << endl;
		for (const LevelHint& hint : level.hints) {
			cout << "[레벨] 힌트 x " << hint.xStart << "~" << hint.xEnd << ": " << ToConsole(hint.text) << endl;
		}
	}

	// 소품은 400픽셀이 월드 한 칸이다. 그림의 발 피벗을 상자 바닥 가운데에 맞춘다.

	const float kWormArtScale = 0.8f;	// 책벌레 그림의 더듬이 끝을 충돌 상자 높이에 맞춘다.

	// 텍스처가 있을 때만 소품 그림을 붙인다.
	SpriteRenderer* AddSprite(Object* obj, const string& file, vec2 worldSize, vec2 pivot) {
		Texture* tex = ArtAssets::Sprite(file);
		if (!tex) return nullptr;
		SpriteRenderer* sr = obj->AddComponent<SpriteRenderer>();
		sr->texture = tex;
		sr->worldSize = worldSize;
		sr->pivot = pivot;
		return sr;
	}

	// 충돌 범위가 메시 크기에 의존하므로 대체 상자는 렌더링만 끈다.
	void HideBox(Object* obj) {
		MeshRenderer3D* mr = obj->GetComponent<MeshRenderer3D>();
		if (mr) mr->isValid = false;
	}

	// 좌우 투명 여백을 빼고 가운데 400픽셀만 이어 가시 한 줄을 만든다.
	// 깊은 상자에는 뒤에서 앞 순서로 가시 줄을 세운다.
	void AddSpikeArt(Object* obj, const LevelBox& s) {
		int rows = std::max(1, static_cast<int>(std::lround(s.size.z / 0.5f)));
		bool any = false;
		for (int i = 0; i < rows; ++i) {
			SpriteRenderer* sr = AddSprite(obj, "spike.png", vec2(s.size.x, 0.64f), vec2(0.5f, 0.0625f));
			if (!sr) break;
			sr->depthPull2D = 0.0f;	// 접힌 책에서도 각 가시 줄이 앞벽에 가려지도록 실제 깊이에 그린다.
			sr->uvScale = vec2(s.size.x, 1.0f);
			sr->uvRect = vec4(56.0f / 512.0f, 0.0f, 400.0f / 512.0f, 1.0f);
			sr->offset = vec3(0.0f, 0.0f, -0.5f * s.size.z + (i + 0.5f) * s.size.z / rows);
			any = true;
		}
		if (any) HideBox(obj);
	}

	// 책벌레 그림의 발과 더듬이가 충돌 상자 높이에 맞도록 배율을 줄인다.
	SpriteRenderer* AddWormArt(Object* obj) {
		SpriteRenderer* sr = AddSprite(obj, "bookworm_walk_01.png", vec2(1.28f, 0.64f) * kWormArtScale, vec2(0.5f, 0.0625f));
		if (!sr) return nullptr;
		sr->paperRim = 0.020f;
		sr->depthPull2D = 0.0f;	// 앞벽이 뒷길의 책벌레를 가리도록 눌린 책의 실제 깊이를 쓴다.
		obj->AddComponent<BookWormArt>();
		HideBox(obj);
		return sr;
	}

	// 켜진 깃발과 꺼진 깃발은 같은 발 피벗을 쓴다.
	void AddFlagArt(Object* obj) {
		if (SpriteRenderer* flag = AddSprite(obj, "flag_off.png", vec2(1.52f), vec2(0.5f, 0.0625f))) {
			flag->paperRim = 0.002f; // 그림에 이미 흰 오림 여백이 있다.
			HideBox(obj);
		}
	}

	// 조각과 반짝이는 같은 충돌 상자 위에 겹쳐 그린다.
	void AddFragmentArt(Object* obj) {
		SpriteRenderer* page = AddSprite(obj, "fragment.png", vec2(0.8f), vec2(0.5f));
		if (!page) return;
		page->paperRim = 0.004f;
		AddSprite(obj, "fragment_sparkle_01.png", vec2(0.8f), vec2(0.5f));
		obj->AddComponent<FragmentArt>();
		HideBox(obj);
	}

	// 등불 그림과 점광원이 함께 펼쳐지도록 유리 가운데를 원점으로 삼는다.
	void AddLamp(AppContext& ctx, const LevelLamp& lamp) {
		Object* obj = NewObject(ctx, "lamp:" + to_string(lamp.line));
		const vec2 size(0.64f, 1.28f);
		const vec2 glassOffset(0.02f, 0.28f); // manifest의 발 pivot에서 유리 가운데까지
		Transform* tr = obj->GetComponent<Transform>();
		tr->SetLocalPosition(lamp.position + vec3(glassOffset, 0.0f));

		Light* light = obj->AddComponent<Light>();
		light->lightType = LightType::Point;
		light->lightColor = vec4(1.0f, 0.60f, 0.24f, 1.0f);
		light->intensity = std::max(lamp.brightness, 0.0f);
		light->radius = 5.0f;
		light->unfoldHalfWidth = 0.5f * size.x;

		vec2 glassPivot = vec2(0.5f, 0.21875f) + glassOffset / size;
		if (!AddSprite(obj, "lamp.png", size, glassPivot)) {
			tr->SetLocalScale(0.15f, 0.15f, 0.15f);
			obj->AddComponent<MeshRenderer3D>(meshChache["Cube"], materialChache["DarkYellow"]);
			light->unfoldHalfWidth = 0.15f;
			return;
		}
		SpriteRenderer* glow = AddSprite(obj, "lamp_glow.png", vec2(1.4f), vec2(0.5f));
		if (glow) {
			glow->offset.z = 0.01f;
			glow->additive = true;
			glow->depthWrite = false;
			glow->alphaCutoff = 0.004f;
			// 빛무리가 가운데 등불을 덮지 않게 가산광을 낮춘다.
			glow->tint = vec4(1.0f, 1.0f, 1.0f, 0.6f * std::clamp(lamp.brightness, 0.0f, 1.0f));
		}
	}

	// 3D에서는 배경판이 멀어져 작아 보이므로 확대하고 낮춘다.
	// 각 판의 아랫줄이 늘어나지 않도록 그림 아래를 잘라 낸다.
	struct BackdropSpec {
		const char* layer;
		float depth;			// 판 z
		float scroll;			// 가로 패럴럭스
		vec2 imageSize;			// 2D 그림 한 장 크기(칸). 원본 2048×1024 = 2:1
		float imageBottom;		// 2D 그림 아랫변 y
		float clipTop;			// 2D 사각형 윗변 y (clipBottom은 -1.6)
		float imageScale3D;		// 3D 그림 배율
		float imageBottom3D;	// 3D 그림 아랫변 y
		float clipBottom3D;		// 3D 사각형 아랫변 y
		float clipTop3D;		// 3D 사각형 윗변 y
	};
	const BackdropSpec kBackdrops[] = {
		// 하늘은 한 화면에 해가 하나만 보일 만큼 넓게 잡는다.
		{ "sky",  -26.0f, 0.05f, vec2(24.0f, 12.0f), -4.8f, 40.0f, 2.5f, -28.1f, -11.0f, 60.0f },
		{ "far",  -20.0f, 0.2f,  vec2(20.0f, 10.0f), -1.4f, 8.6f,  2.2f, -9.1f,  -9.1f,  12.9f },
		{ "near", -14.0f, 0.45f, vec2(16.0f, 8.0f),  -1.8f, 6.2f,  2.0f, -6.7f,  -6.7f,  9.3f },
	};
	const float kBackdropClipBottom = -1.6f;

	// Level을 스프라이트 중 먼저 그려 인형의 반투명 테두리 뒤로 배경이 비치게 한다.
	void AddLevelArt(Object* levelObj, const LevelData& level, const vector<pair<BookWorm*, SpriteRenderer*>>& wormArts) {
		levelObj->GetComponent<Transform>()->SetLocalPosition(vec3(0.0f, 0.0f, -100.0f));

		// 눌린 배경판이 뒷줄 발판을 가리지 않도록 책 바닥과 배경부터 펼친다.
		UnfoldLayer* unfold = levelObj->AddComponent<UnfoldLayer>();
		unfold->order = 0.0f;
		unfold->depthScale = 1.0f;

		// 책의 불투명한 면이 깊이를 먼저 기록한다. 뒤 이음새만 깊이를 쓰지 않아 그 위에 배경 그림이 이어진다.
		BookBase* book = levelObj->AddComponent<BookBase>();
		book->Build(level);
		string folder = ArtAssets::BackdropFolder(level.theme);
		if (!folder.empty()) {
			for (const BackdropSpec& spec : kBackdrops) {
				// 배경판은 가로로 반복하고 세로 끝은 고정한다.
				Texture* tex = ArtAssets::Backdrop(folder, spec.layer);
				if (!tex) continue;
				BackdropLayer* layer = levelObj->AddComponent<BackdropLayer>();
				layer->texture = tex;
				layer->layer = spec.layer;
				layer->depth = spec.depth;
				layer->scroll = spec.scroll;
				layer->imageSize = spec.imageSize;
				layer->imageBottom = spec.imageBottom;
				layer->clipBottom = kBackdropClipBottom;
				layer->clipTop = spec.clipTop;
				layer->imageScale3D = spec.imageScale3D;
				layer->imageBottom3D = spec.imageBottom3D;
				layer->clipBottom3D = spec.clipBottom3D;
				layer->clipTop3D = spec.clipTop3D;
				// 높은 곳에서도 하늘 윗줄이 늘어나지 않게 하늘판은 카메라 높이를 따라간다.
				if (layer->layer == "sky") layer->followY = 1.0f;
				else if (layer->layer == "far") layer->followY = 0.50f;
				else layer->followY = 0.25f; // 높은 기둥에서도 먼 언덕이 하늘 아래에 남는다.
				layer->depthPull2D = 0.0f;		// 접힌 책에서도 발판 뒤에 놓는다.
				layer->depthWrite = false;		// 가장 뒤의 판이라 깊이를 쓸 필요가 없다
				layer->alphaCutoff = 0.004f;	// 반투명 가장자리를 남긴다
			}
		}

		levelObj->AddComponent<FootShadow>();
		levelObj->AddComponent<StageDecor>()->Build(level, *book, ArtAssets::DecorFolder(level.theme));
		FrontBushes* front = levelObj->AddComponent<FrontBushes>();
		front->book = book;
		front->strip = ArtAssets::FrontStrip(level.theme);

		for (const auto& [worm, art] : wormArts) {
			auto* squash = levelObj->AddComponent<WormSquashFx>(worm, art);
			squash->depthPull2D = art->depthPull2D;
		}
	}
}

bool LevelLoader::Load(AppContext& ctx, const string& file) {
	LevelData level;
	if (!Parse(file, level)) return false;

	Build(ctx, level);
	PrintSummary(level, skippedLines);
	return true;
}

bool LevelLoader::Parse(const string& file, LevelData& level) {
	// 파일에서 읽은 UTF-8은 LevelData에 그대로 보관한다.
	ifstream in{ file };
	if (!in) {
		cout << "[레벨] 파일을 열지 못했습니다: " << file << endl;
		return false;
	}

	level = LevelData{};
	level.file = file;
	skippedLines = 0;

	string raw;
	for (int lineNo = 1; getline(in, raw); ++lineNo) {
		// 첫 줄에는 UTF-8 BOM이 올 수 있다.
		if (lineNo == 1 && raw.starts_with("\xEF\xBB\xBF")) raw.erase(0, 3);

		// 첫 글자가 #일 때만 주석이다. 문장 안의 #은 보존한다.
		string line = Trim(raw);
		if (line.empty() || line[0] == '#') continue;

		string error;
		if (!ParseLine(line, lineNo, level, error)) {
			cout << file << ":" << lineNo << ": " << error << endl;
			++skippedLines;
		}
	}
	return true;
}

void LevelLoader::Build(AppContext& ctx, const LevelData& level) {
	size_t firstNew = ctx.pendingHierarchy.size();	// 이번 장의 첫 오브젝트가 들어갈 위치

	// 고정 지형은 보이는 큐브와 같은 크기의 충돌 상자를 쓴다.
	for (const LevelBox& b : level.blocks) {
		Object* obj = CreateBox(ctx, "block:" + to_string(b.line), b.center, b.size, FindMaterial(b.material, level, b.line));
		obj->AddComponent<BoxCollider>();
	}

	// 이동 발판은 위에 선 플레이어를 함께 옮긴다.
	for (const LevelMover& m : level.movers) {
		// 타일이 없는 발판 재질은 전용 종이 텍스처로 대체한다.
		Material* moverMat = FindMaterial(m.material, level, m.line);
		if (!ArtAssets::HasTile(moverMat) && ArtAssets::MoverMaterial()) moverMat = ArtAssets::MoverMaterial();
		Object* obj = CreateBox(ctx, "mover:" + to_string(m.line), m.center, m.size, moverMat);
		obj->AddComponent<BoxCollider>();
		obj->AddComponent<MovingPlatform>(m.center, m.amplitude, m.period);
	}

	// 소품 텍스처가 없으면 충돌 상자 크기의 메시를 대신 그린다.

	// 가시는 이동을 막지 않지만 2D 전환 때는 벽처럼 겹침을 검사한다.
	for (const LevelBox& s : level.spikes) {
		Object* obj = CreateBox(ctx, "spike:" + to_string(s.line), s.center, s.size, materialChache["Orange"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		obj->AddComponent<Spike>();
		AddSpikeArt(obj, s);
	}

	// 책벌레의 순찰은 BookWorm이, 밟기와 피격은 PlayerHealth가 맡는다.
	vector<pair<BookWorm*, SpriteRenderer*>> wormArts;	// 밟힌 그림을 Level에서 그릴 때 쓸 원본
	for (const LevelWorm& w : level.worms) {
		Object* obj = CreateOnFloor(ctx, "worm:" + to_string(w.line), w.position, vec3(0.6f, 0.4f, 0.4f), materialChache["Purple"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		BookWorm* worm = obj->AddComponent<BookWorm>(w.range, w.speed);
		SpriteRenderer* art = AddWormArt(obj);
		if (art) wormArts.push_back({ worm, art });
	}

	// 체크포인트 깃발은 통과할 수 있는 트리거다.
	for (const LevelPoint& c : level.checkpoints) {
		Object* obj = CreateOnFloor(ctx, "checkpoint:" + to_string(c.line), c.position, vec3(0.15f, 1.0f, 0.15f), materialChache["Green"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		obj->AddComponent<Checkpoint>(c.position);
		AddFlagArt(obj);
	}

	// 조각 트리거에 닿으면 StageFlow가 장을 끝낸다.
	for (const LevelPoint& f : level.fragments) {
		Object* obj = CreateOnFloor(ctx, "fragment:" + to_string(f.line), f.position, vec3(0.4f), materialChache["Orange"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		obj->AddComponent<PageFragment>();
		AddFragmentArt(obj);
	}

	for (const LevelLamp& lamp : level.lamps) AddLamp(ctx, lamp);
	bool hasLitLamp = std::any_of(level.lamps.begin(), level.lamps.end(), [](const LevelLamp& lamp) { return lamp.brightness > 0.0f; });
	ArtAssets::SetLevelPaperTone(level.theme, hasLitLamp);

	// 화면에 직접 놓지 않는 힌트와 장 진행 정보는 LevelInfo에 보관한다.

	if (level.hasStart) PlacePlayer(ctx, level);
	else cout << "[레벨] 경고: " << level.file << "에 start가 없어 플레이어를 Game_Scene.json 위치에 둡니다" << endl;

	Object* levelObj = NewObject(ctx, "Level");
	LevelInfo* info = levelObj->AddComponent<LevelInfo>();
	info->data = level;
	AddLevelArt(levelObj, level, wormArts);

	// 다음 장에서 이번 오브젝트만 지울 수 있도록 대기 목록의 추가 구간을 저장한다.
	for (size_t i = firstNew; i < ctx.pendingHierarchy.size(); ++i) info->objects.push_back(ctx.pendingHierarchy[i].get());
}
