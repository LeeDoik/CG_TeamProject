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

// 레벨 블록의 타일 재질
in vec3 BoxPos;
flat in vec3 BoxSize;
flat in vec3 BoxNormal;
uniform float uvWorldTile;			// 타일 한 장의 월드 길이(칸)
uniform sampler2D topPaperTex;		// 넓은 윗면에 두 방향으로 반복하는 펠트 종이
uniform float topPaperTile;			// 한 장의 월드 폭. 0이면 윗면도 mainTex를 쓴다
uniform sampler2D bottomStripTex;	//옆면 아래 가장자리 띠 (골판지 단면)
uniform float cutEndPitch;       // 잘린 좌우 끝 한 겹의 높이(칸). 지형에만 켠다
uniform float bottomStripHeight;	// 아래 띠의 높이. 0이면 생략한다.

// 앞면 끝으로 늘어진 둥근 펠트 띠.
uniform sampler2D grassLipTex;
uniform float grassLipHeight;		// 앞면 펠트 띠의 높이(칸)

// 옆면의 흰 오림선과 점선에 쓸 9-slice 텍스처
uniform sampler2D borderTex;
uniform float borderWidth;			// 테두리 폭(칸). 0이면 생략한다.
uniform float borderSlice;			// 텍스처에서 테두리 한쪽이 차지하는 비율

// 양끝 폭을 고정하고 가운데만 반복해 블록이 길어져도 점선 간격을 유지한다.
float SliceCoord(float p, float len)
{
	float w = min(borderWidth, 0.5 * len);
	if (p < w) return p / w * borderSlice;
	if (p > len - w) return 1.0 - (len - p) / w * borderSlice;
	float mid = 1.0 - 2.0 * borderSlice;
	float period = borderWidth * mid / borderSlice;
	return borderSlice + fract((p - w) / period) * mid;
}

// 로컬 법선으로 상자 면을 구분해 텍스처를 고른다.
vec4 TileColor()
{
	vec3 n = abs(BoxNormal);

	// 반복 이음매의 밉맵이 튀지 않도록 분기와 fract 전에 원래 좌표의 기울기를 구한다.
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

	// 옆면의 세로 UV는 블록 높이에 관계없이 윗변부터 잰다.
	float across = (n.z > 0.5) ? BoxPos.x : BoxPos.z;
	float fromTop = BoxSize.y - BoxPos.y;
	float faceW = (n.z > 0.5) ? BoxSize.x : BoxSize.z;
	bool wallpaper = cutEndPitch > 0.0 && grassLipHeight == 0.0;
	float printOffset = wallpaper ? 0.5 * max(uvWorldTile - faceW, 0.0) : 0.0;
	vec3 color = texture(mainTex, vec2(across + printOffset, -fromTop) / uvWorldTile).rgb;

	// 아래 띠의 아랫줄은 블록 바닥에 맞춘다.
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
		// 꽃무늬 안쪽만 둥글게 잘라 사각 외곽을 유지한다.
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

// 무광 종이는 면마다 밝기가 지나치게 달라지지 않도록 paperTone에 가깝게 맞춘다.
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
		if (uvWorldTile > 0.0) baseColor *= TileColor();	// 레벨 블록에만 타일을 입힌다.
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

	// 무광 종이의 밝기 보정
	if (paperMatte > 0.0) finalAmbientDiffuse = mix(finalAmbientDiffuse, vec3(paperTone), paperMatte);

	vec3 result = (finalAmbientDiffuse * vec3(baseColor)) + (finalAmbientDiffuse * 0.1) + finalSpecular;
	FragColor = vec4(result + pointColor, baseColor.a);
}