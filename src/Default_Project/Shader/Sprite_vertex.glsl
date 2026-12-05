#version 330 core
// 그림 UV의 원점은 왼쪽 아래다.

layout(location = 0) in vec3 vPos;
layout(location = 1) in vec2 vUV;

out vec2 uv;

uniform mat4 model;
uniform mat4 view;
uniform mat4 proj;

// 왼쪽을 볼 때 가로 UV를 뒤집는다.
uniform bool flipX;

// 깊이 검사에 쓰는 카메라 거리 배율. 1이면 실제 깊이다.
uniform float depthScale;

// 가시와 배경판의 UV 반복 및 스크롤
uniform vec2 uvScale;
uniform vec2 uvOffset;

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
	vec4 viewPos = view * model * vec4(vPos, 1.0);
	if (titleBounds.x > 0.0) viewPos = view * mountTitleStage(model * vec4(vPos,1.0));
	gl_Position = proj * viewPos;

	// 클립 좌표의 z만 당겨 화면 위치와 크기를 유지한다.
	if (depthScale < 1.0) {
		vec4 pulled = proj * vec4(viewPos.xy, viewPos.z * depthScale, 1.0);
		gl_Position.z = pulled.z / pulled.w * gl_Position.w;
	}

	uv = vec2(flipX ? 1.0 - vUV.x : vUV.x, vUV.y) * uvScale + uvOffset;
}
