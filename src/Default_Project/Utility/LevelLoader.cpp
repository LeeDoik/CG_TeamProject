// windows.h는 UTF-8 글자를 콘솔 글자로 바꾸는 데(MultiByteToWideChar)만 쓴다.
// 다른 헤더의 using namespace std, min/max와 부딪히지 않도록 맨 먼저, 필요한 부분만 넣는다.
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

// main.cpp에서 만든 메시·재질 캐시 (MeshRenderer3D.cpp와 같은 방식)
extern map<string, Mesh*> meshChache;
extern map<string, Material*> materialChache;

namespace {
	const char* kDefaultMaterial = "Paper";		// 재질을 안 적었거나 엔진에 없는 이름일 때. 기획서 5.3의 기본 고정 발판이 종이 발판이다
	const size_t kAnyCount = SIZE_MAX;			// name, hint처럼 문장이라 단어 수가 정해지지 않은 경우

	// ---------------- 글자 ----------------

	// 레벨 파일은 UTF-8로 읽는다. 메모장에서 ANSI(CP949)로 저장한 한글 줄은 여기서 걸러진다.
	bool IsUtf8(const string& s) {
		if (s.empty()) return true;
		return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0) > 0;
	}

	// 파일의 UTF-8 글자를 콘솔에 찍을 글자로 바꾼다.
	// 엔진 소스의 한글 문자열은 컴파일할 때 시스템 코드 페이지(한국어 Windows는 CP949)로 바뀌므로,
	// 레벨 파일에서 온 글자도 같은 코드 페이지로 맞춰야 한 줄 안에서 깨지지 않는다.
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

	// 앞뒤 공백·탭과 줄 끝의 \r(Windows 줄바꿈)을 지운다
	string Trim(const string& s) {
		const char* spaces = " \t\r\n";
		size_t begin = s.find_first_not_of(spaces);
		if (begin == string::npos) return "";
		size_t end = s.find_last_not_of(spaces);
		return s.substr(begin, end - begin + 1);
	}

	// 줄에서 앞 단어 count개를 건너뛴 나머지. 문장 안의 띄어쓰기는 그대로 둔다
	string TextAfterWords(const string& line, int count) {
		size_t pos = 0;
		for (int i = 0; i < count && pos != string::npos; ++i) {
			pos = line.find_first_not_of(" \t", pos);	// 단어 시작
			pos = line.find_first_of(" \t", pos);		// 단어 끝
		}
		if (pos == string::npos) return "";
		return Trim(line.substr(pos));
	}

	// ---------------- 값 검사 ----------------

	// "1.5", "-7", "2e3"만 숫자로 본다. "1.5m", "0,5", inf, nan은 숫자가 아니다
	bool ToFloat(const string& s, float& out) {
		auto [end, ec] = from_chars(s.data(), s.data() + s.size(), out);
		return ec == errc{} && end == s.data() + s.size() && std::isfinite(out);
	}

	bool ToInt(const string& s, int& out) {
		auto [end, ec] = from_chars(s.data(), s.data() + s.size(), out);
		return ec == errc{} && end == s.data() + s.size();
	}

	// 값 개수 검사. 틀리면 올바른 형식(usage)을 error에 적는다
	bool CheckCount(const vector<string>& args, size_t minCount, size_t maxCount, const string& usage, string& error) {
		if (args.size() >= minCount && args.size() <= maxCount) return true;
		error = "값 개수가 틀렸습니다(" + to_string(args.size()) + "개). 형식: " + usage;
		return false;
	}

	// args[first]부터 count개를 숫자로 읽는다. 틀리면 몇 번째 값인지 error에 적는다
	bool ReadNumbers(const vector<string>& args, size_t first, size_t count, float* out, string& error) {
		for (size_t i = 0; i < count; ++i) {
			if (!ToFloat(args[first + i], out[i])) {
				error = to_string(first + i + 1) + "번째 값이 숫자가 아닙니다: " + ToConsole(args[first + i]);
				return false;
			}
		}
		return true;
	}

	// 크기가 0 이하이면 scale이 0이나 음수가 되어 그리기·충돌이 망가진다
	bool CheckSize(vec3 size, string& error) {
		if (size.x > 0.0f && size.y > 0.0f && size.z > 0.0f) return true;
		error = "크기 w h d는 0보다 커야 합니다";
		return false;
	}

	// ---------------- 한 줄 읽기 ----------------

	// 키워드마다 값 개수와 숫자를 검사하고 LevelData에 넣는다.
	// 틀리면 이유를 error에 적고 false를 돌려준다. 이때 LevelData는 바뀌지 않는다.
	bool ParseLine(const string& line, int lineNo, LevelData& level, string& error) {
		if (!IsUtf8(line)) {
			error = "UTF-8이 아닌 글자가 있습니다. 파일을 UTF-8로 저장하세요";
			return false;
		}

		// 첫 단어가 키워드, 나머지는 공백으로 나눈 값
		istringstream words{ line };
		string keyword;
		words >> keyword;
		vector<string> args;
		for (string word; words >> word; ) args.push_back(word);

		float v[10];	// 숫자를 잠시 담는 곳 (mover가 숫자 10개로 가장 많다)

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
			// 재질은 적어도 되고 안 적어도 된다 → 값 6개 또는 7개
			if (!CheckCount(args, 6, 7, keyword + " x y z w h d [재질]", error) || !ReadNumbers(args, 0, 6, v, error)) return false;
			LevelBox box{ vec3(v[0], v[1], v[2]), vec3(v[3], v[4], v[5]), args.size() == 7 ? args[6] : "", lineNo };
			if (!CheckSize(box.size, error)) return false;
			if (keyword == "block") level.blocks.push_back(box);
			else level.spikes.push_back(box);
		}
		else if (keyword == "mover") {
			// 7번째 값이 재질(반드시 적음), 그 뒤에 진폭 3개와 주기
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

	// ---------------- 장면 만들기 ----------------

	// 장면에 빈 오브젝트를 하나 만든다.
	// Hierarchy가 아니라 pendingHierarchy에 넣는다. 이유는 LevelLoader.h 맨 위 설명(게임 도중 다음 레벨 불러오기)
	Object* NewObject(AppContext& ctx, const string& name) {
		ctx.pendingHierarchy.push_back(make_unique<Object>(ctx, name));
		return ctx.pendingHierarchy.back().get();
	}

	// 중심 center, 크기 size인 큐브. Default_Cube.obj는 -1~1(한 변 2칸)이라 scale = size / 메시 크기.
	// SceneLoader처럼 Transform을 먼저 정하고 컴포넌트를 붙인다.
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

	// worm·checkpoint·fragment·lamp처럼 위치만 적는 줄은 y가 바닥(발) 기준이다(start와 같은 규칙).
	// 상자 높이의 절반만큼 올려서 그 바닥 위에 서게 한다.
	Object* CreateOnFloor(AppContext& ctx, const string& name, vec3 foot, vec3 size, Material* material) {
		return CreateBox(ctx, name, foot + vec3(0.0f, 0.5f * size.y, 0.0f), size, material);
	}

	// 재질 이름으로 엔진 Material(main.cpp의 materialChache)을 찾는다.
	// 안 적었으면 기본 재질, 엔진에 없는 이름이면 경고를 찍고 기본 재질을 쓴다(그 줄은 살린다).
	Material* FindMaterial(const string& name, const LevelData& level, int line) {
		if (!name.empty()) {
			auto it = materialChache.find(name);
			if (it != materialChache.end()) return it->second;
			cout << level.file << ":" << line << ": 경고: 재질이 엔진에 없어 기본 재질(" << kDefaultMaterial
				<< ")을 씁니다: " << ToConsole(name) << endl;
		}
		return materialChache[kDefaultMaterial];
	}

	// start(발 위치)에 플레이어를 놓는다.
	// 플레이어 Transform 위치는 충돌 상자의 중심이므로, 발에서 중심까지(상자 높이의 절반)만큼 올린다.
	// 플레이어에는 메시가 없어 상자 높이 = 1 × size.y × scale.y이다 (BoxCollider::RecalculateCollision 참고).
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

	// 불러온 결과를 콘솔에 한 번 보여 준다. 한글(name, hint)이 깨지지 않았는지 여기서 볼 수 있다.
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

	// ---------------- 그림 (PR #11 아트 연결) ----------------
	// 크기·pivot은 Assets/Sprites/manifest.json 값이다. 400px = 1칸이고, world_size_cells는 투명 여백까지 넣은 캔버스 크기다.
	// pivot은 manifest의 pivot_uv_bottom_left(그림 왼쪽 아래 기준 UV). SpriteRenderer는 이 점을 충돌 상자 바닥 가운데(anchor)에 놓는다.
	// 그림만 붙이고 충돌 상자·게임 스크립트는 그대로다. 레벨 오브젝트 수도 그대로다(자동 검사가 장면 오브젝트 수를 센다).

	const float kWormArtScale = 0.8f;	// 책벌레 그림 배율. 아래 AddWormArt 설명

	// 소품 그림 한 장을 오브젝트에 붙인다. 그림을 읽지 못하면 붙이지 않고 nullptr
	SpriteRenderer* AddSprite(Object* obj, const string& file, vec2 worldSize, vec2 pivot) {
		Texture* tex = ArtAssets::Sprite(file);
		if (!tex) return nullptr;
		SpriteRenderer* sr = obj->AddComponent<SpriteRenderer>();
		sr->texture = tex;
		sr->worldSize = worldSize;
		sr->pivot = pivot;
		return sr;
	}

	// 임시 상자를 감춘다(그리지만 않는다). MeshRenderer3D는 지우지 않는다:
	//  BoxCollider가 같은 오브젝트의 메시 크기(-1 ~ 1)로 충돌 범위를 정하므로, 지우면 충돌 상자가 절반으로 줄어든다
	void HideBox(Object* obj) {
		MeshRenderer3D* mr = obj->GetComponent<MeshRenderer3D>();
		if (mr) mr->isValid = false;
	}

	// 가시: 붉은 종이 가시 띠를 상자 폭만큼 가로로 되풀이한다.
	//  그림 한 장(512×256)의 가운데 400px(가시 3개, 1칸)만 잇는다(uvRect). 좌우 56px는 투명 여백이라 그대로 되풀이하면 틈이 생긴다.
	//  3D에서 가시 바닥 전체가 위험해 보이게, 상자 깊이를 약 0.5칸 간격으로 나눠 줄마다 한 장씩 세운다(뒤 → 앞 순서로 그린다).
	//  2D에서는 줄이 모두 겹쳐 한 줄로 보인다. 충돌 상자(높이 0.5)와 그림 높이(0.45칸)는 거의 같다.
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

	// 책벌레: 걷기 4장(BookWormArt가 넘긴다), 처치되면 Level 오브젝트의 WormSquashFx가 납작한 그림을 잠깐 보여 준다.
	//  manifest 캔버스 1.28×0.64칸, 발 pivot (256,240). 그대로 쓰면 몸통 폭 0.88칸·더듬이 끝 0.5칸으로 충돌 상자(0.6×0.4)보다 크다.
	//  충돌 상자는 그대로 두고 그림을 0.8배로 줄였다: 몸통 폭 0.70칸(상자보다 양쪽 0.05칸 넓음), 더듬이 끝 0.40칸 = 상자 윗면,
	//  동그란 몸통 윗면 0.29칸. 옆에서 닿는 판정은 그림보다 조금 안쪽이라 억울하게 맞는 일은 없다.
	SpriteRenderer* AddWormArt(Object* obj) {
		SpriteRenderer* sr = AddSprite(obj, "bookworm_walk_01.png", vec2(1.28f, 0.64f) * kWormArtScale, vec2(0.5f, 0.0625f));
		if (!sr) return nullptr;
		sr->paperRim = 0.020f;
		sr->depthPull2D = 0.0f;	// 앞벽이 뒷길의 책벌레를 가리도록 눌린 책의 실제 깊이를 쓴다.
		obj->AddComponent<BookWormArt>();
		HideBox(obj);
		return sr;
	}

	// 체크포인트 깃발: 꺼짐 그림. 저장되면 Checkpoint::SetActive가 켜짐 그림으로 바꾼다.
	//  두 그림의 황동 핀과 접힌 받침은 같은 발 pivot을 쓴다. 판정은 원래 상자에 둔다.
	void AddFlagArt(Object* obj) {
		if (SpriteRenderer* flag = AddSprite(obj, "flag_off.png", vec2(1.52f), vec2(0.5f, 0.0625f))) {
			flag->paperRim = 0.002f; // 그림에 이미 흰 오림 여백이 있다.
			HideBox(obj);
		}
	}

	// 페이지 조각: 조각 그림 + 반짝이 4장(10fps). 가운데 pivot이라 FragmentArt가 충돌 상자 가운데(바닥 + 0.2)로 올리고 살짝 흔든다.
	//  manifest 캔버스 0.64칸이면 보이는 조각이 0.5×0.34칸이라 크림색 배경에서 잘 안 띈다. 목표물이라 1.25배(0.62×0.42칸)로 키웠다.
	//  충돌 상자(0.4칸)보다 조금 크지만 닿는 판정은 그대로다
	void AddFragmentArt(Object* obj) {
		SpriteRenderer* page = AddSprite(obj, "fragment.png", vec2(0.8f), vec2(0.5f));
		if (!page) return;
		page->paperRim = 0.004f;
		AddSprite(obj, "fragment_sparkle_01.png", vec2(0.8f), vec2(0.5f));
		obj->AddComponent<FragmentArt>();
		HideBox(obj);
	}

	// 레벨 좌표는 등불 아래 끝이다. 그림의 유리 중심을 오브젝트 원점으로 삼아 점광원과 그림이 함께 펼쳐지게 한다.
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
			// 더해서 섞으면 가운데가 하얗게 날아가 등불 그림이 묻히므로 진하기를 밝기의 0.6배로 둔다
			glow->tint = vec4(1.0f, 1.0f, 1.0f, 0.6f * std::clamp(lamp.brightness, 0.0f, 1.0f));
		}
	}

	// 배경판 3겹 (theme → Assets/Backgrounds/<폴더>/sky·far·near.png). 숫자는 화면을 보며 맞춘 값이다(바닥 윗면 y 0 기준).
	//  2D(직교, 세로 11.2칸): 바닥 뒤로 덤불, 그 위로 언덕, 화면 위쪽 1/3에 하늘과 해가 오게 했다.
	//   y -1.6(바닥 블록 아래) 밑은 그리지 않는다 → 그 아래는 책 무대(BookStage)의 둥근 종이 가장자리·책장 단면·표지가 덮는다.
	//  3D(원근, 40° 내려다봄): 카메라가 바닥에서 9칸 위, 판까지 24 ~ 36칸이다. 화면 위 끝(아래로 16°)이 판의 y 2 ~ -1 근처를 보고
	//   판이 2D보다 2 ~ 3배 작게 보이므로, 그림을 2 ~ 2.5배로 키우고 내려서 위에서부터 하늘(해) → 언덕 → 덤불이 오고
	//   덤불이 바닥 뒤 끝(z -5) 높이까지 내려오게 했다. 하늘 그림 폭 60칸 > 3D 화면 폭(약 55칸)이라 해는 한 번만 보인다.
	//   3D에서는 판마다 그림 아랫변에서 자른다. 그 아래로 늘이면 맨 아랫줄이 세로 줄무늬로 늘어나 보인다.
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
		// 하늘: 2D에서도 해가 한 화면에 하나만 보이게 그림 폭(24칸)을 2D 화면 폭(약 20칸)보다 넓게. 위로는 맨 윗줄 하늘색이 이어진다
		//  3D 아랫변 -11은 언덕·덤불 판 뒤에 숨는 높이다(그 아래로 하늘이 보이지 않게).
	//  하늘판만 세로로 카메라를 따라간다(followY = 1, 아래 AddLevelArt). 위 숫자는 바닥(y 0)에 섰을 때 값이다
		{ "sky",  -26.0f, 0.05f, vec2(24.0f, 12.0f), -4.8f, 40.0f, 2.5f, -28.1f, -11.0f, 60.0f },
		{ "far",  -20.0f, 0.2f,  vec2(20.0f, 10.0f), -1.4f, 8.6f,  2.2f, -9.1f,  -9.1f,  12.9f },
		{ "near", -14.0f, 0.45f, vec2(16.0f, 8.0f),  -1.8f, 6.2f,  2.0f, -6.7f,  -6.7f,  9.3f },
	};
	const float kBackdropClipBottom = -1.6f;

	// Level 오브젝트에 붙이는 그림: 책, 배경판(뒤 → 앞), 그림자·장식·앞 수풀, 밟힌 책벌레.
	//  Level에 SpriteRenderer가 붙으므로 main.cpp DrawScene에서 스프라이트 묶음(불투명 물체 다음)에 들어간다.
	//  그 묶음은 z가 작은 것부터 그리므로 Level을 z -100에 두어 배경판을 다른 스프라이트(캐릭터 등)보다 먼저 그린다.
	//  나중에 그리면 캐릭터 가장자리의 반투명 픽셀이 이미 깊이를 써서, 그 뒤 배경이 빠지고 크림색 테두리가 남는다.
	//  Level의 위치는 이 순서에만 쓰인다(LevelInfo는 위치를 쓰지 않는다).
	void AddLevelArt(Object* levelObj, const LevelData& level, const vector<pair<BookWorm*, SpriteRenderer*>>& wormArts) {
		levelObj->GetComponent<Transform>()->SetLocalPosition(vec3(0.0f, 0.0f, -100.0f));

		// 책 펼침 연출(UnfoldLayer): 배경판과 책 바닥은 가장 먼저 펼치고 가장 늦게 접는다(order 0), 실제 깊이까지 편다(depthScale 1).
		//  기본 규칙(플레이어와 x로 가까운 것부터)에서는 순서가 판 사각형 위치에 따라 정해지므로 명시한다.
		//  늦게 펼치면 아직 눌려 있는 판(플레이어 깊이 근처)이 먼저 펼쳐진 안쪽 줄 발판(z -6)을 가리는 순간이 생긴다.
		//  같은 오브젝트의 밟힌 책벌레 그림(WormSquashFx)도 이 값을 따른다(0.5초짜리라 전환과 거의 겹치지 않고, 2D·3D 끝 모습은 같다)
		UnfoldLayer* unfold = levelObj->AddComponent<UnfoldLayer>();
		unfold->order = 0.0f;
		unfold->depthScale = 1.0f;

		// 책의 불투명한 면이 깊이를 먼저 기록한다. 뒤 이음새만 깊이를 쓰지 않아 그 위에 배경 그림이 이어진다.
		BookBase* book = levelObj->AddComponent<BookBase>();
		book->Build(level);
		string folder = ArtAssets::BackdropFolder(level.theme);
		if (!folder.empty()) {
			for (const BackdropSpec& spec : kBackdrops) {
				// 가로 REPEAT · 세로 CLAMP_TO_EDGE, 밉맵 없는 GL_LINEAR (manifest). main.cpp 시작 때 미리 읽어 두었다(ArtAssets::PreloadBackdrops)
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
				// 하늘판은 세로로 카메라를 따라간다. 월드에 고정하면 카메라가 높을 때(기둥·선반 위) 그림 위 끝을 넘어
				// 맨 윗줄이 세로 줄무늬로 늘어나 보인다. 아주 먼 하늘이라 따라가도 어색하지 않다
				if (layer->layer == "sky") layer->followY = 1.0f;
				else if (layer->layer == "far") layer->followY = 0.50f;
				else layer->followY = 0.25f; // 높은 기둥에서도 먼 언덕이 하늘 아래에 남는다.
				layer->depthPull2D = 0.0f;		// 2D에서도 실제 깊이 → 언제나 발판 뒤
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
	// ifstream은 글자를 바꾸지 않고 바이트 그대로 읽는다 → 한글은 UTF-8 그대로 LevelData에 들어간다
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
		// 메모장에서 "UTF-8(BOM)"으로 저장하면 첫 줄 앞에 EF BB BF 3바이트가 붙는다
		if (lineNo == 1 && raw.starts_with("\xEF\xBB\xBF")) raw.erase(0, 3);

		// 빈 줄과 #으로 시작하는 줄은 건너뛴다. 줄 중간의 #은 주석이 아니다 (형식 규칙)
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
	size_t firstNew = ctx.pendingHierarchy.size();	// 이번 Build가 만드는 오브젝트는 pendingHierarchy의 이 자리부터 쌓인다

	// 고정 발판·벽: 큐브 + BoxCollider. Game_Scene.json의 Ground와 같은 구성이라 충돌은 엔진 그대로다
	for (const LevelBox& b : level.blocks) {
		Object* obj = CreateBox(ctx, "block:" + to_string(b.line), b.center, b.size, FindMaterial(b.material, level, b.line));
		obj->AddComponent<BoxCollider>();
	}

	// 움직이는 발판: 고정 발판 + MovingPlatform(이동만). 위에 탄 플레이어도 같이 옮긴다(PlayerController::RideAlong, 기획서 4.3)
	for (const LevelMover& m : level.movers) {
		// [아트] 재질이 타일 그림이 없는 임시 색(Orange 등)이면 움직이는 발판 종이(mover_paper)로 그린다. 충돌·움직임은 같다
		Material* moverMat = FindMaterial(m.material, level, m.line);
		if (!ArtAssets::HasTile(moverMat) && ArtAssets::MoverMaterial()) moverMat = ArtAssets::MoverMaterial();
		Object* obj = CreateBox(ctx, "mover:" + to_string(m.line), m.center, m.size, moverMat);
		obj->AddComponent<BoxCollider>();
		obj->AddComponent<MovingPlatform>(m.center, m.amplitude, m.period);
	}

	// ---- 아래 소품은 모두 플레이어를 막지 않는다(막는 충돌체가 없거나 트리거) ----
	//  [아트] 상자 모양은 충돌 범위를 정하는 데만 남기고 감춘 뒤 그림(SpriteRenderer)을 붙인다(아래 Add...Art). 그림을 못 읽으면 상자가 그대로 보인다

	// 가시: 주황 상자 + 트리거 충돌 상자 + Spike 표시. 적힌 재질은 LevelData에만 남긴다
	//  트리거라서 플레이어를 막지 않는다(PlayerController::GetSolids가 뺀다). 상자는 닿음 판정에 쓸 범위(minPos/maxPos)만 준다.
	//  3D → 2D 전환 검사(PlayerController::OverlapsAny2D)에서는 Spike 표시를 보고 벽처럼 센다.
	//  닿으면 PlayerHealth가 HP -1, 마지막 체크포인트로 보낸다(기획서 4.4)
	for (const LevelBox& s : level.spikes) {
		Object* obj = CreateBox(ctx, "spike:" + to_string(s.line), s.center, s.size, materialChache["Orange"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		obj->AddComponent<Spike>();
		AddSpikeArt(obj, s);
	}

	// 책벌레: 납작한 보라 상자 + 트리거 충돌 상자 + BookWorm(x ± range를 speed로 왕복, 기획서 5.2)
	//  밟기·피해 판정은 PlayerHealth가 한다(기획서 4.4)
	vector<pair<BookWorm*, SpriteRenderer*>> wormArts;	// 밟힌 그림(WormSquashFx)을 Level 오브젝트에 붙일 때 쓴다
	for (const LevelWorm& w : level.worms) {
		Object* obj = CreateOnFloor(ctx, "worm:" + to_string(w.line), w.position, vec3(0.6f, 0.4f, 0.4f), materialChache["Purple"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		BookWorm* worm = obj->AddComponent<BookWorm>(w.range, w.speed);
		SpriteRenderer* art = AddWormArt(obj);
		if (art) wormArts.push_back({ worm, art });
	}

	// 체크포인트: 가는 초록 기둥 (기획서 4.4)
	//  닿음 판정에 쓸 범위(minPos/maxPos)를 주려고 트리거 충돌 상자를 붙인다. 트리거라서 플레이어를 막지 않는다(PlayerController::GetSolids가 뺀다).
	//  닿으면 PlayerHealth가 위치를 저장하고 Checkpoint가 색을 바꾼다
	for (const LevelPoint& c : level.checkpoints) {
		Object* obj = CreateOnFloor(ctx, "checkpoint:" + to_string(c.line), c.position, vec3(0.15f, 1.0f, 0.15f), materialChache["Green"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		obj->AddComponent<Checkpoint>(c.position);
		AddFlagArt(obj);
	}

	// 페이지 조각: 작은 주황 상자 (기획서 3.3·5.3)
	//  체크포인트와 같이 닿음 판정에 쓸 트리거 충돌 상자를 붙인다. 트리거라서 플레이어를 막지 않는다.
	//  닿으면 StageFlow가 조각을 숨기고 스테이지를 클리어한다
	for (const LevelPoint& f : level.fragments) {
		Object* obj = CreateOnFloor(ctx, "fragment:" + to_string(f.line), f.position, vec3(0.4f), materialChache["Orange"]);
		obj->AddComponent<BoxCollider>()->isTrigger = true;
		obj->AddComponent<PageFragment>();
		AddFragmentArt(obj);
	}

	for (const LevelLamp& lamp : level.lamps) AddLamp(ctx, lamp);
	bool hasLitLamp = std::any_of(level.lamps.begin(), level.lamps.end(), [](const LevelLamp& lamp) { return lamp.brightness > 0.0f; });
	ArtAssets::SetLevelPaperTone(level.theme, hasLitLamp);

	// hint, killY, theme, page, next, name, subtitle은 장면에 보이는 것이 없어 LevelInfo에만 둔다
	// killY는 PlayerHealth가, page·next·name·subtitle은 StageFlow가 읽는다(기획서 3.3·4.4)
	// [연결 지점] 힌트 구간 → 창 제목 (기획서 5.3)

	if (level.hasStart) PlacePlayer(ctx, level);
	else cout << "[레벨] 경고: " << level.file << "에 start가 없어 플레이어를 Game_Scene.json 위치에 둡니다" << endl;

	Object* levelObj = NewObject(ctx, "Level");
	LevelInfo* info = levelObj->AddComponent<LevelInfo>();
	info->data = level;
	AddLevelArt(levelObj, level, wormArts);	// [아트] 배경판 3겹(theme), 밟힌 책벌레 그림

	// 이번 Build가 만든 오브젝트를 적어 둔다. NewObject가 pendingHierarchy 끝에 차례로 넣었으므로 firstNew부터 끝까지가 모두 이번 것이다.
	// 다음 레벨로 갈 때 StageFlow가 이 목록만 지우고 카메라·조명·플레이어는 남긴다.
	for (size_t i = firstNew; i < ctx.pendingHierarchy.size(); ++i) info->objects.push_back(ctx.pendingHierarchy[i].get());
}
