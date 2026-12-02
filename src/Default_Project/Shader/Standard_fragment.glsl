#version 330 core
in vec3 out_Color;
in vec3 FragPos;
in vec3 Normal;
in vec3 drawnPos;
in vec3 drawnNormal;
in vec2 TexCoord;

uniform vec4 tColor;				
uniform vec3 viewPos;

uniform sampler2D mainTex;
uniform bool useTexture;

//[타일] 레벨 블록 타일 (ArtAssets::SetupTileMaterials가 레벨 재질에만 켠다. 모두 0이면 전과 같다)
in vec3 BoxPos;
flat in vec3 BoxSize;
flat in vec3 BoxNormal;
uniform float uvWorldTile;			//> 0: mainTex 한 장 = 월드 uvWorldTile칸. 상자 면마다 월드 크기 기준으로 되풀이 (큰 블록에서 늘어나지 않게)
uniform sampler2D topPaperTex;		// 넓은 윗면에 두 방향으로 반복하는 펠트 종이
uniform float topPaperTile;			// 한 장의 월드 폭. 0이면 윗면도 mainTex를 쓴다
uniform sampler2D bottomStripTex;	//옆면 아래 가장자리 띠 (골판지 단면)
uniform float cutEndPitch;       // 잘린 좌우 끝 한 겹의 높이(칸). 지형에만 켠다
uniform float bottomStripHeight;	//> 0이면 켠다

// 앞면 끝으로 늘어진 둥근 펠트 띠.
uniform sampler2D grassLipTex;
uniform float grassLipHeight;		//> 0이면 켠다. 띠 높이(월드 칸)

//[오림 테두리] 옆면 둘레에 흰 오림 여백 + 점선 (paper_cut_border.png, 9-slice). 0이면 전과 같다 (2026-12-01 비주얼 다듬기)
uniform sampler2D borderTex;
uniform float borderWidth;			//> 0이면 켠다. 테두리 폭(월드 칸)
uniform float borderSlice;			//그림 한쪽 테두리 칸이 그림에서 차지하는 비율(UV)

//[오림 테두리] 면 위 거리 p(0 ~ len, 월드 칸) → 9-slice 그림 좌표.
//양 끝 borderWidth 안은 그림의 가장자리 칸을 그대로, 가운데는 그림 가운데 칸을 같은 배율로 되풀이한다(점선 간격이 블록 크기와 상관없이 같다)
float SliceCoord(float p, float len)
{
	float w = min(borderWidth, 0.5 * len);
	if (p < w) return p / w * borderSlice;
	if (p > len - w) return 1.0 - (len - p) / w * borderSlice;
	float mid = 1.0 - 2.0 * borderSlice;
	float period = borderWidth * mid / borderSlice;
	return borderSlice + fract((p - w) / period) * mid;
}

//[타일] 상자 면에 맞춰 그림 색을 고른다. 면은 물체 공간 법선으로 가린다(면 하나 안에서는 같은 값이라 분기가 갈리지 않는다)
vec4 TileColor()
{
	vec3 n = abs(BoxNormal);

	//[오림 테두리] 밉맵 단계는 되풀이(fract)로 끊기지 않는 면 좌표의 기울기로 고른다 → 가운데 칸 이음매에 선이 생기지 않는다.
	//면마다 갈리는 분기 밖(여기)에서 미분해야 면 경계 픽셀에서도 값이 정해진다
	vec2 faceCoord = vec2((n.z > 0.5) ? BoxPos.x : BoxPos.z, BoxPos.y) * (borderSlice / max(borderWidth, 1e-4));
	vec2 faceDx = dFdx(faceCoord), faceDy = dFdy(faceCoord);

	//윗면·아랫면 (x·z 평면)
	if (n.y > 0.5) {
		vec3 paper;
		if (BoxNormal.y > 0.0 && topPaperTile > 0.0) {
			vec2 st = BoxPos.xz / topPaperTile;
			paper = texture(topPaperTex, st).rgb;
			if (grassLipHeight > 0.0) {
				// 같은 펠트를 다른 배율로 겹쳐 긴 바닥에서도 같은 얼룩이 줄지어 보이지 않게 한다.
				paper = mix(paper, texture(topPaperTex, st.yx * 0.61 + vec2(0.23, 0.57)).rgb, 0.27);
			}
		} else paper = texture(mainTex, BoxPos.xz / uvWorldTile).rgb;
		if (BoxNormal.y > 0.0 && cutEndPitch > 0.0) {
			// 윗장의 얇은 오림 단면. 앞뒤 모서리가 보여 넓은 바닥에서도 깊이를 읽을 수 있다.
			vec2 edge = min(BoxPos.xz, BoxSize.xz - BoxPos.xz);
			float d = min(edge.x, edge.y);
			float aa = max(fwidth(d), 0.003);
			paper = mix(vec3(0.94, 0.85, 0.64), paper, smoothstep(0.032-aa, 0.032+aa, d));
		}
		return vec4(paper, 1.0);
	}

	//옆면: 가로는 앞뒤 면이면 x, 좌우 면이면 z. 세로는 윗면에서 아래로 잰다 → 윗면이 언제나 타일 경계라 블록 높이가 달라도 윗줄이 같다
	float across = (n.z > 0.5) ? BoxPos.x : BoxPos.z;
	float fromTop = BoxSize.y - BoxPos.y;
	float faceW = (n.z > 0.5) ? BoxSize.x : BoxSize.z;
	bool wallpaper = cutEndPitch > 0.0 && grassLipHeight == 0.0;
	float printOffset = wallpaper ? 0.5 * max(uvWorldTile - faceW, 0.0) : 0.0;
	vec3 color = texture(mainTex, vec2(across + printOffset, -fromTop) / uvWorldTile).rgb;

	//아래 띠: 그림 아랫줄이 블록 바닥에 온다. 띠 밖은 섞지 않는다(step)
	if (bottomStripHeight > 0.0) {
		float h = bottomStripHeight;
		float y = BoxPos.y - (grassLipHeight > 0.0 ? 0.10 : 0.0); // 흰 밑단 위로 물결 구멍이 온전히 보인다.
		vec4 strip = texture(bottomStripTex, vec2(across / (4.0 * h), clamp(y / h, 0.0, 1.0)));
		color = mix(color, strip.rgb, strip.a * step(y, h));
	}
	// 끝면은 양 모서리에서만 속지를 드러낸다. 키 큰 기둥의 옆판에는 앞판처럼 종이 결이 남는다.
	if (cutEndPitch > 0.0 && n.x > 0.5 && min(across, BoxSize.z - across) < 0.19) {
		float v = abs(mod(fromTop / cutEndPitch, 2.0) - 1.0);
		color = texture(bottomStripTex, vec2(across / (4.0 * cutEndPitch), v)).rgb;
	}
	if (borderWidth > 0.0) {
		vec2 st = vec2(SliceCoord(across, faceW), SliceCoord(BoxPos.y, BoxSize.y));
		vec4 cut = textureGrad(borderTex, st, faceDx, faceDy);
		color = mix(color, cut.rgb, cut.a);
	}
	if (grassLipHeight > 0.0) {
		vec4 lip = texture(grassLipTex, vec2(across / (8.0 * grassLipHeight),
			clamp(1.0 - fromTop / grassLipHeight, 0.0, 1.0)));
		color = mix(color, lip.rgb, lip.a * step(fromTop, grassLipHeight));
	}
	if (wallpaper) {
		// 판정과 외곽은 사각형 그대로 두고, 꽃종이 안쪽 모서리만 둥글게 오린다.
		vec2 inset = min(vec2(across, BoxPos.y), vec2(faceW - across, fromTop));
		float radius = min(0.15, 0.5 * min(faceW, BoxSize.y));
		float d = radius - length(max(vec2(radius) - inset, 0.0));
		color = mix(vec3(0.96, 0.88, 0.71), color, smoothstep(0.0, 0.028, d));
	}
	return vec4(color, 1.0);
}

//다중 광원을 받기 위한 구조체 정의
struct Light {
    int type; // 0: Directional, 1: Point, 2: Spot
    vec3 position;
    vec3 direction;
    vec3 color;

    float radius;
    
    float cutOff;
    float outerCutOff;
};

#define MAX_LIGHTS 10
uniform Light lights[MAX_LIGHTS]; // 빛 정보 배열
uniform int numLights;            // 현재 씬에 존재하는 활성화된 빛의 개수

//[종이 무광] 지형(레벨 블록) 재질만 켠다(ArtAssets::SetupTileMaterials). 0이면 전과 같다 (2026-12-01 비주얼 다듬기)
//빛 방향에 따른 밝기 차이를 (1 - paperMatte)만 남기고 나머지는 고른 밝기 paperTone으로 당긴다 → 블록 앞면·옆면이 회색으로 어두워지지 않는다
uniform float paperMatte;
uniform float paperTone;

out vec4 FragColor;

vec3 PointLighting(Light light, vec3 paper)
{
	vec3 toLight = light.position - drawnPos;
	float d2 = dot(toLight, toLight);
	float r2 = light.radius * light.radius;
	if (d2 >= r2) return vec3(0.0);

	float d = sqrt(d2);
	vec3 L = toLight / max(d, 0.0001);
	vec3 N = length(drawnNormal) > 0.0 ? normalize(drawnNormal) : vec3(0.0, 1.0, 0.0);
	vec3 V = normalize(viewPos - drawnPos);
	float diffuse = max(dot(N, L), 0.0);
	float specular = diffuse > 0.0 ? pow(max(dot(V, reflect(-L, N)), 0.0), 32.0) : 0.0;

	// 상수·1차·2차 거리 감쇠에 반경 끝에서 0이 되는 곡선을 곱한다.
	float q = d2 / r2;
	float edge = 1.0 - q * q;
	float attenuation = edge * edge / (1.0 + 0.28 * d + 0.14 * d2);
	// 정면에서 본 종이에도 등불색이 남도록 근처의 산란광을 더하고, 종이의 반사광은 약하게 둔다.
	return light.color * attenuation * ((paper + 0.1) * (0.44 + 0.70 * diffuse) + 0.08 * specular);
}

void main()
{
	vec4 baseColor = tColor;
	if (useTexture) {
		if (uvWorldTile > 0.0) baseColor *= TileColor();	//[타일] 레벨 블록
		else baseColor *= texture(mainTex, TexCoord);
	}

	vec3 norm = length(Normal) > 0.0 ? normalize(Normal) : vec3(0.0, 1.0, 0.0);
	vec3 viewDir = normalize(viewPos - FragPos);
	
	vec3 finalAmbientDiffuse = vec3(0.0); // 누적할 최종 조명 색상
	vec3 finalSpecular = vec3(0.0); // 누적할 최종 정반사광 색상
	vec3 pointColor = vec3(0.0);

	// 씬에 존재하는 모든 빛을 순회하며 조명 값 합산
	int count = min(numLights, MAX_LIGHTS);
	for(int i = 0; i < count; i++) {
		if (lights[i].type == 1) {
			pointColor += PointLighting(lights[i], baseColor.rgb);
			continue;
		}
		
		// 1. Ambient (환경광)
		float ambientStrength = 0.2f;
		vec3 ambient = ambientStrength * lights[i].color;

		vec3 lightDirNormalized;
		float attenuation = 1.0;
		float spotIntensity = 1.0;

		if (lights[i].type == 0) {
			// Directional Light
			lightDirNormalized = normalize(-lights[i].direction);
		} else {
			vec3 lightToFrag = FragPos - lights[i].position;
			float distance = length(lightToFrag);
			lightDirNormalized = normalize(lightToFrag);

			// 거리 감쇠 (Attenuation)
			attenuation = 0.0;
			if (distance < lights[i].radius) {
				// 거리 비율 (0.0 ~ 1.0)
				float d = distance / lights[i].radius;
				
				// 반경 끝에서 빛이 부드럽게 0이 되도록 깎아주는 윈도우 함수
				float falloff = clamp(1.0 - (d * d * d * d), 0.0, 1.0);
				
				// 최종 감쇠 = 역제곱 법칙 * 윈도우 함수
				attenuation = (falloff * falloff) / (distance * distance + 1.0);
			}

			// 스팟 원뿔 각도 (Spotlight CutOff)
			if (lights[i].type == 2) {
				// 💡 핵심: 스팟 라이트일 때만 direction 벡터를 반대로(-lights[i].direction) 뒤집어 내적합니다.
				float theta = dot(lightDirNormalized, normalize(-lights[i].direction));
				float epsilon = lights[i].cutOff - lights[i].outerCutOff;
				spotIntensity = clamp((theta - lights[i].outerCutOff) / epsilon, 0.0, 1.0);
			}
		}

		// 2. Diffuse (난반사광)
		float diff = max(dot(norm, -lightDirNormalized), 0.0f);
		vec3 diffuse = diff * lights[i].color;

		// 3. Specular (정반사광)
		float shiness = 32.0;
		vec3 reflectDir = reflect(lightDirNormalized, norm);  
		float spec = pow(max(dot(viewDir, reflectDir), 0.0f), shiness);
		vec3 specular = spec * lights[i].color;

		diffuse *= attenuation * spotIntensity;
		specular *= attenuation * spotIntensity;

		// 누적
		finalAmbientDiffuse += (ambient + diffuse);
		finalSpecular += specular;
	}

	//[종이 무광]
	if (paperMatte > 0.0) finalAmbientDiffuse = mix(finalAmbientDiffuse, vec3(paperTone), paperMatte);

	vec3 result = (finalAmbientDiffuse * vec3(baseColor)) + (finalAmbientDiffuse * 0.1) + finalSpecular;
	FragColor = vec4(result + pointColor, baseColor.a);
}