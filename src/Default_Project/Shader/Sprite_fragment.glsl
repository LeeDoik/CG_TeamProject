#version 330 core
//종이 스프라이트(텍스처 사각형)용 프래그먼트 셰이더
//straight alpha 그림을 GL_SRC_ALPHA / GL_ONE_MINUS_SRC_ALPHA로 섞는다 (블렌딩 설정은 SpriteRenderer)

in vec2 uv;

uniform sampler2D spriteTex;	//텍스처 유닛 0
uniform vec4 tint;				//그림 색에 곱하는 색 (기본 흰색 = 그림 그대로)
uniform float alphaCutoff;		//이보다 투명한 픽셀은 버린다

//[아트 연결] 그림 안 일부 영역만 되풀이 (SpriteRenderer::uvRect = (u, v, 폭, 높이))
//가로는 그 영역을 되풀이하고(fract), 세로는 한 번만 펼친다. 가시 그림의 좌우 투명 여백을 빼고 이어 붙일 때 쓴다
//픽셀마다 fract를 해야 이음매에서 보간이 섞이지 않으므로 여기서 한다
uniform vec4 uvRect;
uniform bool useRect;
uniform bool paperEdge;		// 종이를 옆에서 볼 때 그리는 단면

// x는 원본 높이에 대한 오림 여백 폭, y가 양수이면 깊이를 쓰지 않는 그림자 패스다.
uniform vec2 paperCut;
out vec4 FragColor;

void main()
{
	vec2 st = uv;
	if (useRect) st = vec2(uvRect.x + fract(uv.x) * uvRect.z, uvRect.y + clamp(uv.y, 0.0, 1.0) * uvRect.w);
	vec2 dx = dFdx(st), dy = dFdy(st);
	if (paperCut.y > 0.0) {
		// 화면 오른쪽 아래로 밀려난 알파 실루엣. 세 점만 섞어 종이 사이의 좁은 반그림자를 낸다.
		vec2 center = st - 3.6 * dx + 4.2 * dy;
		vec2 blur = 1.35 * (dx + dy);
		float a = 0.5 * textureGrad(spriteTex, center, dx, dy).a
			+ 0.25 * (textureGrad(spriteTex, center - blur, dx, dy).a + textureGrad(spriteTex, center + blur, dx, dy).a);
		a *= paperCut.y * tint.a;
		if (a < 0.006) discard;
		FragColor = vec4(0.22, 0.13, 0.075, a);
		return;
	}
	vec4 color;
	if (paperEdge) {
		// 옆에서 보면 같은 높이의 종이가 한 줄로 겹친다. 벌어진 두 발도 남도록 가로로 알파를 훑는다.
		float alpha = 0.0;
		for (int i = 0; i < 12; ++i) {
			float u = (float(i) + 0.5) / 12.0;
			alpha = max(alpha, texture(spriteTex, vec2(u, st.y)).a);
		}
		color = vec4(1.0, 0.98, 0.92, alpha);
	}
	else {
		color = texture(spriteTex, st);
		if (paperCut.x > 0.0 && color.a < 0.995) {
			vec2 size = vec2(textureSize(spriteTex, 0));
			vec2 r = paperCut.x * vec2(size.y / size.x, 1.0);
			float rim = max(max(textureGrad(spriteTex, st + vec2(r.x, 0), dx, dy).a,
				textureGrad(spriteTex, st - vec2(r.x, 0), dx, dy).a),
				max(textureGrad(spriteTex, st + vec2(0, r.y), dx, dy).a,
				textureGrad(spriteTex, st - vec2(0, r.y), dx, dy).a));
			float a = max(color.a, rim);
			color.rgb = mix(vec3(1.0, 0.95, 0.80), color.rgb, color.a / max(a, 0.0001));
			color.a = a;
		}
	}
	color *= tint;

	//알파 테스트: 거의 투명한 픽셀은 색도 깊이도 쓰지 않는다.
	//버리지 않으면 투명한 사각형 부분이 깊이 버퍼에 남아 뒤에 그려지는 물체를 가린다.
	if (color.a < alphaCutoff) discard;

	FragColor = color;
}
