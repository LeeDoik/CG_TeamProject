#include "Common.h"
using namespace std;

/////////////씬 임포트/////////////
#include "Default_Scene.h"
#include "Game_Scene.h"
#include "GameScreens.h"
#include "PresentationWindow.h"
#include <array>
#include <filesystem>
#include <optional>
#include <utility>
#include "ArtAssets.h"
#include "Audio.h"
///////////////////////////////////

void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);
void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
void CursorPosCallback(GLFWwindow* window, double xpos, double ypos);
void StepWorld(AppContext& ctx, ColliderManager& colliderManager);
void DrawScene(GLFWwindow* window);
Object* Instantiate(AppContext& ctx, string name);
Object* FindObject(AppContext& ctx, string name);

map<string, GLuint> vertexShaders;
map<string, GLuint> fragmentShaders;
map<string, GLuint> shaders;

//스크린 사이즈 설정
ScreenSize screenSize{ 1920, 1080 };

//Mesh, Material 객체 캐시
map<string, Mesh*> meshChache;
map<string, Material*> materialChache;
map<string, Texture*> textureChache;
map<string, Font*> fontChache;

int main(int argc, char** argv) {
	// --level stage2 / stage2.txt / Levels/stage2.txt 로 원하는 장을 바로 열 수 있다.
	// Release에 함께 복사한 데모 실행 파일은 자막을 끈 상태로 연다.
	bool hintsEnabled = _wcsicmp(std::filesystem::path(argv[0]).stem().c_str(), L"PopupBook-Demo") != 0;
	string requestedLevel;
	for (int i = 1; i < argc; ++i) {
		const string option = argv[i];
		if (option == "--no-hints") { hintsEnabled = false; continue; }
		if (option != "--level") continue;
		if (++i == argc) { cerr << "Usage: --level <name>" << endl; return 1; }
		std::filesystem::path path(argv[i]);
		if (!path.has_extension()) path += ".txt";
		if (!path.has_parent_path()) path = std::filesystem::path("Levels") / path;
		if (!std::filesystem::is_regular_file(path)) { cerr << "Level not found: " << path << endl; return 1; }
		requestedLevel = path.generic_string();
	}
	//GLFW 초기화
	if (!glfwInit()) {
		cerr << "GLFW 초기화 실패" << endl;
		return -1;
	}

	//OpenGL 버전 설정
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_STENCIL_BITS, 8);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	//윈도우 생성. 제목 "팝업북"은 UTF-8 바이트로 적는다(이 파일은 CP949라 한글을 그대로 쓰면 제목이 깨진다)
	GLFWwindow* window = glfwCreateWindow(screenSize.width, screenSize.height, "\xED\x8C\x9D\xEC\x97\x85\xEB\xB6\x81", nullptr, nullptr);
	if (!window) {
		cerr << "윈도우 생성 실패" << endl;
		glfwTerminate();
		return -1;
	}

	PresentationWindow presentation;
	presentation.FitToWorkArea(window);

	//컨텍스트 설정
	glfwMakeContextCurrent(window);

	//GLEW 초기화
	glewExperimental = GL_TRUE;	//최신 기능 사용
	if (glewInit() != GLEW_OK) {
		cerr << "GLEW 초기화 실패" << endl;
		glfwTerminate();
		return -1;
	}

	//은면 제거 활성화(Z-Buffer)
	glEnable(GL_DEPTH_TEST);

	//Back Face Culling 활성화
	glEnable(GL_CULL_FACE);
	//glCullFace(GL_BACK);
	//glFrontFace(GL_CW);

	//////////////////////셰이더 초기화/////////////////////

	make_vertexShaders(vertexShaders, "Debug_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Debug_fragment.glsl");
	make_shaderProgram("Debug", shaders, vertexShaders["Debug_vertex.glsl"], fragmentShaders["Debug_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "Spline_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Spline_fragment.glsl");
	make_shaderProgram("Spline", shaders, vertexShaders["Spline_vertex.glsl"], fragmentShaders["Spline_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "Standard_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Standard_fragment.glsl");
	make_shaderProgram("Standard", shaders, vertexShaders["Standard_vertex.glsl"], fragmentShaders["Standard_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "LocalPosColor_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "LocalPosColor_fragment.glsl");
	make_shaderProgram("LocalPosColor", shaders, vertexShaders["LocalPosColor_vertex.glsl"], fragmentShaders["LocalPosColor_fragment.glsl"]);

	make_vertexShaders(vertexShaders, "UI_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "UI_fragment.glsl");
	make_shaderProgram("UI", shaders, vertexShaders["UI_vertex.glsl"], fragmentShaders["UI_fragment.glsl"]);

	//[Sprite] 종이 스프라이트(텍스처 사각형)용. SpriteRenderer가 쓴다
	make_vertexShaders(vertexShaders, "Sprite_vertex.glsl");
	make_fragmentShaders(fragmentShaders, "Sprite_fragment.glsl");
	make_shaderProgram("Sprite", shaders, vertexShaders["Sprite_vertex.glsl"], fragmentShaders["Sprite_fragment.glsl"]);

	//////////////////Mesh, Material 캐시 초기화//////////////////

	//Mesh 데이터
	meshChache["Cube"] = new Mesh("Default_Cube.obj");
	meshChache["Pyramid"] = new Mesh("Default_Pyramid.obj");
	meshChache["Sphere"] = new Mesh("Default_Sphere.obj");
	meshChache["Torus"] = new Mesh("Default_Torus.obj");
	meshChache["SpotLight"] = new Mesh("Default_SpotLight.obj");

	//Texture 데이터
	//캐릭터 그림은 Texture::Sprite로 읽는다(밉맵 없는 GL_LINEAR·CLAMP_TO_EDGE). 밉맵을 쓰면 크게 줄여 그릴 때 윤곽이 뭉개진다
	textureChache["idle"] = new Texture("Characters/PaperChild/paper_child_idle_right.png", Texture::Sprite);
	textureChache["walk_01"] = new Texture("Characters/PaperChild/paper_child_walk_01_right.png", Texture::Sprite);
	textureChache["walk_02"] = new Texture("Characters/PaperChild/paper_child_walk_02_right.png", Texture::Sprite);
	textureChache["walk_03"] = new Texture("Characters/PaperChild/paper_child_walk_03_right.png", Texture::Sprite);
	textureChache["walk_04"] = new Texture("Characters/PaperChild/paper_child_walk_04_right.png", Texture::Sprite);
	textureChache["jump_rise"] = new Texture("Characters/PaperChild/paper_child_jump_rise_right.png", Texture::Sprite);
	textureChache["jump_fall"] = new Texture("Characters/PaperChild/paper_child_jump_fall_right.png", Texture::Sprite);
	textureChache["hurt"] = new Texture("Characters/PaperChild/paper_child_hurt_right.png", Texture::Sprite);
	textureChache["clear"] = new Texture("Characters/PaperChild/paper_child_clear_right.png", Texture::Sprite);

	//Material 데이터
	Material* darkGreen = new Material(shaders["Standard"]);
	darkGreen->SetVec4("tColor", vec4(0.29f, 0.31f, 0.29f, 1.0f));
	Material* darkGray = new Material(shaders["Standard"]);
	darkGray->SetVec4("tColor", vec4(0.1f, 0.1f, 0.1f, 1.0f));
	Material* lightGray = new Material(shaders["Standard"]);
	lightGray->SetVec4("tColor", vec4(0.34f, 0.34f, 0.39f, 1.0f));
	Material* darkYellow = new Material(shaders["Standard"]);
	darkYellow->SetVec4("tColor", vec4(0.72f, 0.66f, 0.24f, 1.0f));
	Material* black = new Material(shaders["Standard"]);
	black->SetVec4("tColor", vec4(0.0f, 0.0f, 0.0f, 1.0f));
	Material* red = new Material(shaders["Standard"]);
	red->SetVec4("tColor", vec4(1.0f, 0.0f, 0.0f, 1.0f));
	Material* green = new Material(shaders["Standard"]);
	green->SetVec4("tColor", vec4(0.0f, 1.0f, 0.0f, 1.0f));
	Material* blue = new Material(shaders["Standard"]);
	blue->SetVec4("tColor", vec4(0.0f, 0.0f, 1.0f, 1.0f));
	Material* orange = new Material(shaders["Standard"]);
	orange->SetVec4("tColor", vec4(1.0f, 0.5f, 0.0f, 1.0f));
	Material* purple = new Material(shaders["Standard"]);
	purple->SetVec4("tColor", vec4(0.5f, 0.0f, 1.0f, 1.0f));

	materialChache["LocalPosColor"] = new Material(shaders["LocalPosColor"]);
	materialChache["DarkGreen"] = darkGreen;
	materialChache["DarkGray"] = darkGray;
	materialChache["LightGray"] = lightGray;
	materialChache["DarkYellow"] = darkYellow;
	materialChache["Black"] = black;
	materialChache["Red"] = red;
	materialChache["Green"] = green;
	materialChache["Blue"] = blue;
	materialChache["Orange"] = orange;
	materialChache["Purple"] = purple;

	//[Level] 기획서 5.3의 레벨 재질 (레벨 파일 block·mover의 재질 이름). 그림이 정해질 때까지 쓰는 임시 색
	Material* paper = new Material(shaders["Standard"]);
	paper->SetVec4("tColor", vec4(0.80f, 0.72f, 0.56f, 1.0f));		//종이 발판(기본 재질)
	Material* card = new Material(shaders["Standard"]);
	card->SetVec4("tColor", vec4(0.74f, 0.57f, 0.38f, 1.0f));		//골판지 기둥·발판(밝음)
	Material* cardDark = new Material(shaders["Standard"]);
	cardDark->SetVec4("tColor", vec4(0.50f, 0.36f, 0.23f, 1.0f));	//골판지(어두움). 밝기로 깊이를 구분
	Material* wall = new Material(shaders["Standard"]);
	wall->SetVec4("tColor", vec4(0.47f, 0.55f, 0.62f, 1.0f));		//벽지 무늬 벽
	materialChache["Paper"] = paper;
	materialChache["Card"] = card;
	materialChache["CardDark"] = cardDark;
	materialChache["Wall"] = wall;

	//[아트] 레벨 재질에 타일 그림(Assets/Textures/Tiles)을 입히고 움직이는 발판 재질(Mover)을 만든다. 위 임시 색은 그림이 없을 때만 쓰인다
	//배경판 그림(Assets/Backgrounds)도 여기서 미리 읽는다(레벨이 바뀔 때 멈추지 않게)
	ArtAssets::Setup();
	Audio::Init();

	//Font 데이터(폰트 기본 크기는 48.0f로 설정)
	fontChache["Pixeloid"] = new Font("pixeloid/PixeloidSans.ttf", 48.0f);

	//////////////////사용자 정의 초기화////////////////////

	//외부 입력 콜백 함수 설정
	glfwSetKeyCallback(window, KeyCallback);
	glfwSetMouseButtonCallback(window, MouseButtonCallback);
	glfwSetCursorPosCallback(window, CursorPosCallback);

	//윈도우 크기 변경 시 screenSize를 동기화해 주는 콜백
	glfwSetFramebufferSizeCallback(window, [](GLFWwindow* window, int width, int height) {
		screenSize.width = width;
		screenSize.height = height;
		});

	//컨텍스트 변수 생성, 윈도우 객체에 연결
	AppContext ctx;
	glfwSetWindowUserPointer(window, &ctx);
	ctx.bgColor = { 0.2f, 0.2f, 0.2f, 1.0f }; //배경색 설정

	ColliderManager colliderManager(ctx);

	// 최초 프레임도 실제 출력 픽셀 크기에 맞춘다.
	glfwGetFramebufferSize(window, &screenSize.width, &screenSize.height);

	/////////////////////////씬 로드/////////////////////////

	//Default_Scene defaultScene{screenSize};
	//defaultScene.LoadScene(ctx);
	Game_Scene gameScene{ screenSize };
	if (!requestedLevel.empty()) gameScene.levelFile = requestedLevel;
	gameScene.LoadScene(ctx);
	GameScreens* screens = GameScreens::Attach(ctx, !requestedLevel.empty(), hintsEnabled);
	if (!screens) glfwSetWindowShouldClose(window, GLFW_TRUE);
	double lastTick = glfwGetTime();

	////////////////////////메인 루프////////////////////////

	while (!glfwWindowShouldClose(window)) {
		//시간 계산
		double currentTime = glfwGetTime();
		ctx.deltaTime = currentTime - lastTick;
		ctx.deltaTime = std::min(ctx.deltaTime, 0.05); //델타타임 제한(너무 큰 값 방지)
		lastTick = currentTime;

		//입력 처리
		ctx.inputManager.Update();

		//이벤트 처리
		glfwPollEvents();

		if (ctx.inputManager.GetKeyDown(GLFW_KEY_F11)) {
			presentation.ToggleFullscreen(window);
			glfwGetFramebufferSize(window, &screenSize.width, &screenSize.height);
		}
		// 장 바로 가기는 --level과 같은 새 연습 장면으로 연다. 메뉴나 책장 넘김 중에도 쓸 수 있다.
		constexpr std::array<const char*, 4> chapters = {
			"Levels/tutorial.txt", "Levels/stage1.txt", "Levels/stage2.txt", "Levels/stage3.txt"
		};
		const char* jump = nullptr;
		for (int key = GLFW_KEY_F1; key <= GLFW_KEY_F4; ++key) {
			if (ctx.inputManager.GetKeyDown(key)) { jump = chapters[key - GLFW_KEY_F1]; break; }
		}
		const MenuCommand command = jump ? MenuCommand::None : screens->HandleInput(ctx.inputManager);
		if (command == MenuCommand::Quit) break;
		if (jump || command == MenuCommand::Title) {
			// 새 책은 첫 장부터 시작한다. 지난 장의 포인터 목록도 함께 비운다.
			InputManager held = std::move(ctx.inputManager);
			ctx = AppContext{};
			ctx.inputManager = std::move(held);
			gameScene.levelFile = jump ? jump : chapters.front();
			gameScene.LoadScene(ctx);
			screens = GameScreens::Attach(ctx, jump != nullptr, hintsEnabled);
			if (!screens) break;
			lastTick = glfwGetTime();
		}
		screens->AdvancePage(static_cast<float>(ctx.deltaTime));
		if (screens->RunsWorld()) {
			// 새 장을 초기화하는 틱에는 메뉴에서 누르고 있던 이동·점프가 전달되지 않는다.
			std::optional<InputManager> heldInput;
			if (screens->IsPrimingPage()) heldInput.emplace(std::exchange(ctx.inputManager, InputManager{}));
			ctx.time += ctx.deltaTime;
			StepWorld(ctx, colliderManager);
			if (heldInput) ctx.inputManager = std::move(*heldInput);
			screens->AfterWorldUpdate();
		}
		else ctx.deltaTime = 0.0;

		//화면 렌더링
		DrawScene(window);
	}

	/////////////////////////루프 종료/////////////////////////
	const int exitCode = screens ? 0 : 1;
	//장면의 GPU 버퍼는 OpenGL 컨텍스트가 살아 있을 때 정리한다.
	ctx = AppContext{};

	//리소스 해제
	Audio::Shutdown();
	glfwDestroyWindow(window);
	glfwTerminate();
	return exitCode;
}

void KeyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));
	if (!ctx) return;
	
	if (key == GLFW_KEY_M && action == GLFW_PRESS) Audio::ToggleMute();
	if (action == GLFW_PRESS) ctx->inputManager.SetKey(key, true);
	else if (action == GLFW_RELEASE) ctx->inputManager.SetKey(key, false);
}

void MouseButtonCallback(GLFWwindow* window, int button, int action, int mods)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));
	if (!ctx) return;

	if (action == GLFW_PRESS) ctx->inputManager.SetKey(button, true);
	else if (action == GLFW_RELEASE) ctx->inputManager.SetKey(button, false);
}

void CursorPosCallback(GLFWwindow* window, double xpos, double ypos)
{
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));
	if (!ctx) return;

	//마우스 좌표를 OpenGL 좌표계로 변환
	int width, height;
	glfwGetWindowSize(window, &width, &height);
	if (width <= 0 || height <= 0) return;

	float glX = (xpos / width) * 2.0f - 1.0f;
	float glY = 1.0f - (ypos / height) * 2.0f; //Y축 반전
	ctx->inputManager.SetMousePosition(glX, glY);
}

void StepWorld(AppContext& ctx, ColliderManager& colliderManager)
{
	//Start 처리
	for (auto& obj : ctx.Hierarchy) {
		if (obj->isValid && !obj->isStarted) {
			obj->isStarted = true;
			obj->Start();
		}
	}

	//Update 처리
	for (auto& obj : ctx.Hierarchy) {
		if (obj->isValid) obj->Update(ctx.deltaTime);
	}

	//충돌 감지
	colliderManager.Update();

	//추가할 오브젝트가 있다면 Hierarchy에 추가
	if (!ctx.pendingHierarchy.empty()) {
		for (auto& newObj : ctx.pendingHierarchy) {
			ctx.Hierarchy.push_back(move(newObj));
		}
		ctx.pendingHierarchy.clear();
	}

	//추가할 충돌 감지 콜리전이 있다면 CollisionObjects에 추가
	if (!ctx.pendingCollisionObjects.empty()) {
		for (auto& newCol : ctx.pendingCollisionObjects) {
			ctx.CollisionObjects.push_back(newCol);
		}
		ctx.pendingCollisionObjects.clear();
	}

	// UI 부품도 Start에서 등록을 신청하므로 같은 프레임 끝에 그리기 목록으로 옮긴다.
	ctx.uiComponents.insert(ctx.uiComponents.end(), ctx.pendingUIComponents.begin(), ctx.pendingUIComponents.end());
	ctx.pendingUIComponents.clear();

	//추가할 카메라가 있다면 cameras에 추가
	if (!ctx.pendingCameras.empty()) {
		for (auto& newCam : ctx.pendingCameras) {
			ctx.cameras.push_back(newCam);
		}
		ctx.pendingCameras.clear();
	}

	//제거할 오브젝트가 있다면 Hierarchy에서 제거
	if (!ctx.pendingDestroyObjects.empty()) {
		for (auto& targetObj : ctx.pendingDestroyObjects) {
			//CollisionObjects에서도 제거
			auto& collist = ctx.CollisionObjects;
			collist.erase(remove_if(collist.begin(), collist.end(),
				[targetObj](Collider* col) {
					return col->gameObject == targetObj;
				}),
				collist.end());

			//cameras에서도 제거
			auto& camlist = ctx.cameras;
			camlist.erase(remove_if(camlist.begin(), camlist.end(),
				[targetObj](Camera* cam) {
					return cam->gameObject == targetObj;
				}),
				camlist.end());

			std::erase_if(ctx.uiComponents, [targetObj](UIComponent* ui) { return ui->gameObject == targetObj; });

			//부모 자식 관계 정리
			Transform* targetTr = targetObj->GetComponent<Transform>();
			if (targetTr && targetTr->parent != nullptr) {
				auto& siblings = targetTr->parent->children;
				siblings.erase(remove(siblings.begin(), siblings.end(), targetTr), siblings.end());
			}

			//Hierarchy에서 제거
			auto& hierarchy = ctx.Hierarchy;
			hierarchy.erase(remove_if(hierarchy.begin(), hierarchy.end(),
				[targetObj](const unique_ptr<Object>& obj) { return obj.get() == targetObj; }),
				hierarchy.end());
		}
		ctx.pendingDestroyObjects.clear();
	}
}

void DrawScene(GLFWwindow* window)
{
	if (screenSize.width <= 0 || screenSize.height <= 0) return;
	AppContext* ctx = static_cast<AppContext*>(glfwGetWindowUserPointer(window));

	//버퍼 초기화
	/*glClearColor(ctx->bgColor.r, ctx->bgColor.g, ctx->bgColor.b, ctx->bgColor.a);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);*/

	//활성화 되어 있는 카메라 추출
	vector<Camera*> activeCameras;
	for (Camera* cam : ctx->cameras) {
		if (cam && cam->gameObject && cam->gameObject->isValid) activeCameras.push_back(cam);
	}

	glStencilMask(GameScreens::gaugeStencilBit);
	//카메라가 없으면 배경색을 지우고 UI를 그린다
	if (activeCameras.empty()) {
		glClearColor(ctx->bgColor.r, ctx->bgColor.g, ctx->bgColor.b, ctx->bgColor.a);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	}

	//카메라 우선순위에 따라 정렬
	stable_sort(activeCameras.begin(), activeCameras.end(), [](Camera* a, Camera* b) {
		return a->priority < b->priority;
	});

	//렌더링 큐 생성
	vector<Object*> renderQueue;
	renderQueue.reserve(ctx->Hierarchy.size());
	for (auto& obj : ctx->Hierarchy) {
		renderQueue.push_back(obj.get());
	}

	//렌더링 큐 정렬 (Z값 기준. Z값이 클 수록 나중에 렌더링)
	stable_sort(renderQueue.begin(), renderQueue.end(),
		[](Object* a, Object* b) {
			Transform* trA = a->GetComponent<Transform>();
			Transform* trB = b->GetComponent<Transform>();
			if (trA && trB) {
				return trA->worldPosition.z < trB->worldPosition.z;
			}
			return false;
		});

	//[Sprite] 반투명 종이 스프라이트(SpriteRenderer)는 불투명 물체를 다 그린 뒤에 그린다.
	//먼저 그리면 가장자리 반투명 픽셀이 깊이를 써서 나중에 그리는 뒤쪽 물체가 그 자리에 안 그려진다.
	//각 묶음 안에서는 위의 Z 순서를 그대로 유지한다.
	stable_partition(renderQueue.begin(), renderQueue.end(),
		[](Object* obj) { return obj->GetComponent<SpriteRenderer>() == nullptr; });

	//[벽 반투명] 3D에서 카메라를 가리는 블록(MeshRenderer3D::alpha < 1, Script/WallFade가 정한다)은 따로 빼 두었다가
	//스프라이트까지 다 그린 뒤에 그린다. 반투명 블록은 깊이를 쓰지 않아서, 먼저 그리면 그 뒤에 있는 캐릭터·책벌레가 블록 위에 덮어 그려진다.
	//가리는 블록이 없으면(2D에서는 언제나) 빼는 것이 없어 그리는 순서가 전과 같다.
	auto fadedBegin = stable_partition(renderQueue.begin(), renderQueue.end(),
		[](Object* obj) {
			MeshRenderer3D* mr = obj->GetComponent<MeshRenderer3D>();
			return !(mr && mr->alpha < 1.0f);
		});
	vector<Object*> fadedQueue(fadedBegin, renderQueue.end());
	renderQueue.erase(fadedBegin, renderQueue.end());

	//각 카메라 시점별 렌더링
	for (Camera* cam : activeCameras) {
		int vpX = static_cast<GLint>(cam->viewportRect.x * screenSize.width);
		int vpY = static_cast<GLint>(cam->viewportRect.y * screenSize.height);
		int vpW = static_cast<GLsizei>(cam->viewportRect.z * screenSize.width);
		int vpH = static_cast<GLsizei>(cam->viewportRect.w * screenSize.height);

		if (vpW <= 0 || vpH <= 0) continue;

		cam->aspectRatio = static_cast<float>(vpW) / static_cast<float>(vpH);

		glViewport(vpX, vpY, vpW, vpH);

		glEnable(GL_SCISSOR_TEST);
		glScissor(vpX, vpY, vpW, vpH);

		GLbitfield clearFlags = 0;
		if (cam->clearColorBuffer) {
			glClearColor(cam->backgroundColor.r, cam->backgroundColor.g, cam->backgroundColor.b, cam->backgroundColor.a);
			clearFlags |= GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT;
		}
		if (cam->clearDepthBuffer) {
			clearFlags |= GL_DEPTH_BUFFER_BIT;
		}
		if (clearFlags != 0) glClear(clearFlags);

		glDisable(GL_SCISSOR_TEST);

		// 현재 그리려는 카메라 객체를 전달하여 렌더링
		// 깊이 검사를 통과해 실제로 보인 인형·위험물·이동 발판만 게이지보다 앞에 남긴다.
		glEnable(GL_STENCIL_TEST);
		glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
		for (auto& obj : renderQueue) {
			if (!obj->isValid) continue;
			glStencilFunc(GL_ALWAYS, GameScreens::InFrontOfGauge(*obj), GameScreens::gaugeStencilBit);
			obj->Render(cam);
		}
		glDisable(GL_STENCIL_TEST);
		//GameScreens::MarkPlatformEdges(*ctx, *cam, vec4(vpX, vpY, vpW, vpH));

		//[벽 반투명] 반투명 블록은 카메라에서 먼 것부터 그린다(먼 것이 먼저 깔려야 가까운 것이 그 위에 섞인다).
		//깊이 쓰기 끄기와 섞기는 MeshRenderer3D::Render가 alpha를 보고 한다
		if (!fadedQueue.empty()) {
			Transform* camTr = cam->gameObject->GetComponent<Transform>();
			vec3 eye = camTr ? camTr->worldPosition : vec3(0.0f);
			auto dist2 = [&eye](Object* obj) {
				vec3 d = obj->GetComponent<Transform>()->worldPosition - eye;
				return dot(d, d);
			};
			stable_sort(fadedQueue.begin(), fadedQueue.end(),
				[&dist2](Object* a, Object* b) { return dist2(a) > dist2(b); });
			for (auto& obj : fadedQueue) {
				if (obj->isValid) obj->Render(cam);
			}
		}
	}

	// 3D 카메라 루프가 모두 끝난 뒤 최상단 2D UI 렌더링
	glViewport(0, 0, screenSize.width, screenSize.height);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	mat4 uiProj = ortho(0.0f, static_cast<float>(screenSize.width), 0.0f, static_cast<float>(screenSize.height));

	stable_sort(ctx->uiComponents.begin(), ctx->uiComponents.end(),
		[](UIComponent* a, UIComponent* b) { return a->layer < b->layer; });

	for (UIComponent* ui : ctx->uiComponents) {
		if (ui && ui->gameObject && ui->gameObject->isValid) {
			ui->RenderUI(uiProj);
		}
	}

	glDisable(GL_BLEND);
	glEnable(GL_CULL_FACE);
	glEnable(GL_DEPTH_TEST);

	// HUD까지 다 그린 뒤 이번 프레임을 저장한다.
	if (ctx->inputManager.GetKeyDown(GLFW_KEY_F12)) PresentationWindow::SaveScreenshot(screenSize.width, screenSize.height);

	//버퍼 스왑
	glfwSwapBuffers(window);
}