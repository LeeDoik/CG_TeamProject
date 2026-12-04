#version 330 core
//Position: attribute index 0
//Color: attribute index 1

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vColor;
layout(location = 2) in vec3 vNormal;
layout(location = 3) in vec2 vTexCoord;

out vec3 out_Color;
out vec3 FragPos;
out vec3 Normal;
out vec3 drawnPos;
out vec3 drawnNormal;
out vec2 TexCoord;

//[타일] 레벨 블록에 타일 텍스처를 월드 크기 기준으로 되풀이해 입힐 때 쓴다 (ArtAssets가 레벨 재질에만 켠다)
//uvWorldTile이 0(기본)이면 쓰지 않고 TexCoord(메시 UV) 그대로 그린다.
//메시는 Default_Cube.obj처럼 -1 ~ 1인 상자로 보고, model 행렬의 축 길이를 상자 크기의 절반으로 쓴다.
uniform float uvWorldTile;
out vec3 BoxPos;			//상자 안 위치(월드 칸): 왼쪽(x)·아래(y)·뒤(z) 모서리에서 잰 거리
flat out vec3 BoxSize;		//상자 크기(월드 칸)
flat out vec3 BoxNormal;	//물체 공간 법선. 어느 면인지 고를 때 쓴다

//월드 변환 행렬
uniform mat4 model;

//뷰 변환 행렬
uniform mat4 view;

//투영 변환 행렬
uniform mat4 proj;

//[Game] 책 펼침 연출 눌림 행렬 (ViewTransition::GetUnfoldMatrix). 그릴 위치에만 곱해 깊이(z)를 기준면 쪽으로 누른다.
//방향광은 원래 model의 면 밝기를 유지하고, 점광원은 그려진 표면과 등불 사이의 거리를 쓴다.
uniform mat4 unfold = mat4(1.0);

uniform vec4 titleBounds; // 책 위에 보이는 반폭·반깊이, 솟는 높이 배율, 아래 절단면
out float gl_ClipDistance[5];
vec4 mountTitleStage(vec4 world) {
	world.y = -1.0 + (world.y+1.0)*titleBounds.z;
	gl_ClipDistance[0] = titleBounds.x + world.x;
	gl_ClipDistance[1] = titleBounds.x - world.x;
	gl_ClipDistance[2] = titleBounds.y + world.z;
	gl_ClipDistance[3] = titleBounds.y - world.z;
	gl_ClipDistance[4] = world.y - titleBounds.w;
	return world;
}

void main()
{
	//정점 위치에 월드, 눌림, 뷰, 투영 변환 행렬을 곱하여 최종 위치를 계산
	gl_Position = proj * view * unfold * model * vec4(vPos, 1.0f);
	if (titleBounds.x > 0.0) gl_Position = proj * view * mountTitleStage(unfold * model * vec4(vPos,1.0));
	out_Color = vColor;

	//월드 좌표계에서의 정점 위치를 계산
	FragPos = vec3(model * vec4(vPos, 1.0f));

	//부등스케일(non-uniform scale) 시 노말 찌그러짐 방지를 위해 역전치 행렬 사용
	Normal = mat3(transpose(inverse(model))) * vNormal;
	drawnPos = vec3(unfold * vec4(FragPos, 1.0));
	// unfold는 z 스케일과 이동뿐이다. 법선의 역전치에서는 z 성분만 그 배율로 나눈다.
	drawnNormal = vec3(Normal.xy, Normal.z / max(unfold[2][2], 0.0001));

	//텍스처 좌표 전달
	TexCoord = vTexCoord;

	//[타일] 물체 배율 = model 행렬 각 축의 길이. 블록이 움직여도(움직이는 발판) 무늬가 블록에 붙어 있게 물체 기준으로 잰다
	vec3 halfSize = vec3(length(model[0].xyz), length(model[1].xyz), length(model[2].xyz));
	BoxSize = 2.0 * halfSize;
	BoxPos = (vPos + 1.0) * halfSize;
	BoxNormal = vNormal;
}