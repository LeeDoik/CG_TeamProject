# CG_TeamProject

2026-2 컴퓨터 그래픽스 최종 프로젝트 — **3D Interactive Program**

> 3차원에서 사용자와 프로그램이 상호작용하는 프로그램(게임) 만들기 (2인 팀)

## 팀원

| 이름 | GitHub |
|------|--------|
| 이도익 | [@LeeDoik](https://github.com/LeeDoik) |
| 임성진 | [@FakeZero00](https://github.com/FakeZero00) |

## 요구사항 요약

- 객체 표현: 육면체·구 등 간단한 객체 (OBJ 파일 사용 가능)
- 애니메이션: 시간에 따라 화면 내용 변화
- 키보드/마우스 입력에 따른 상황 변화 (게임 규칙, 화면 전환)
- 특정 조건에서 프로그램 종료
- 추가 학습 내용 반영: 조명, 텍스처 매핑, 반투명(알파)
- **3차원 효과를 최대한 반영**

## 일정

| 항목 | 날짜 |
|------|------|
| 제안서 제출 + 팀 면담 | 11/10(화) 또는 11/11(수) — A4 3~4장 출력 + e-class 제출 |
| 최종 제출 (e-class, 팀원 각자) | 12/6(일) 23:59 |
| 최종 발표 (3~5분 + 데모) | 1·3반 12/9(수), 2반 12/8(화) |

최종 제출물: 최종 보고서(4장 이상), 발표 자료, 프로젝트 파일(소스·셰이더·리소스·솔루션, Release 실행파일, 추가 라이브러리), 유튜브 영상 링크(제목에 `[2026-2 컴퓨터 그래픽스 최종 프로젝트]`).

## 폴더 구조

```
CG_TeamProject/
├─ docs/   제안서, 보고서, 발표 자료
└─ src/    소스 코드, 셰이더, 리소스
```

## 빌드·실행

- Visual Studio 2026: `src/Default_Project/Default_Project.slnx`를 열고 **Release / x64**로 빌드한다. GLEW·GLFW·GLM·stb는 `dependencies` 폴더에 들어 있어 따로 설치하지 않는다.
- Visual Studio 2022: `src/Default_Project/Default_Project.sln`을 열고, 솔루션 대상 변경(Retarget)에서 플랫폼 도구 집합을 **v143**으로 바꾼 뒤 빌드한다.
- 빌드하면 `x64/Release`에 실행 파일과 셰이더·리소스가 모인다. Release는 콘솔 창 없이 뜨고, Debug는 로그용 콘솔이 같이 뜬다.
- Release 폴더에서 `.\Default_Project.exe --level stage2`처럼 실행하면 해당 장을 즉시 조작할 수 있다. 기본 실행은 타이틀에서 시작하며, 조각을 모으면 책장이 넘어가고 새 장의 소개가 끝난 뒤 조작을 이어 간다. 메뉴는 방향키·WASD와 Enter·Space 또는 마우스로 조작하고, 플레이 중 ESC로 일시정지한다.

## 협업 규칙

1. `main`은 항상 빌드되는 상태로 유지한다.
2. 작업은 브랜치에서 한다: `feature/기능이름`, `fix/버그이름`
3. 작업 끝나면 Pull Request → 팀원이 확인 후 merge
4. 작업 시작 전에 항상 `git pull` 로 최신 상태 받기
5. 커밋 메시지 예: `feat: 플레이어 이동 구현`, `fix: 텍스처 로딩 오류 수정`, `docs: 제안서 수정`

```bash
git clone https://github.com/LeeDoik/CG_TeamProject.git
git checkout -b feature/player-move
# ... 작업 ...
git add .
git commit -m "feat: 플레이어 이동 구현"
git push -u origin feature/player-move
# GitHub에서 Pull Request 생성
```
