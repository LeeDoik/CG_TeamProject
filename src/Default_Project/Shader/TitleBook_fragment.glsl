#version 330 core
in vec3 worldPosition;
in vec3 faceNormal;
in vec3 local;
in float topFace;
uniform sampler2D coverArt;
uniform sampler2D paperStock;
uniform int surface; // 0 책상, 1 뒤표지, 2 종이 단면, 3 책등, 4 앞표지, 5 속지
uniform vec2 coverSize;
uniform vec3 hinge; // 경첩의 x, y, 뚜껑 각도
out vec4 color;

float rectangle(vec2 p, vec2 halfSize, float blur) {
	vec2 d = abs(p) - halfSize;
	float distance = length(max(d, 0.0)) + min(max(d.x, d.y), 0.0);
	return 1.0 - smoothstep(-blur, blur, distance);
}

// 비스듬한 광선을 따라 앞표지의 네 모서리를 현재 종이 면으로 투영한다.
float lidShadow(vec3 p) {
	const vec2 slope = vec2(0.43, 0.34);
	float height = hinge.y - p.y;
	vec2 start = vec2(hinge.x, 0.0) + height * slope;
	vec2 span = coverSize.x * (vec2(cos(hinge.z), 0.0) + slope * sin(hinge.z));
	if (abs(span.x) < 0.02) return 0.0;
	float u = (p.x - start.x) / span.x;
	float gap = height + u * coverSize.x * sin(hinge.z);
	float softness = 0.16 + 0.13 * max(gap, 0.0);
	return smoothstep(0.01, 0.15, gap) * rectangle(vec2((u - 0.5)*abs(span.x),
		p.z - start.y - u*span.y), vec2(0.5*abs(span.x), coverSize.y*0.5), softness);
}

void main() {
	vec2 uv = vec2(local.x + 0.5, 0.5 - local.z);
	vec3 n = normalize(faceNormal);
	float stock = texture(paperStock, worldPosition.xz * 0.19).r;
	float grain = stock - 0.9;
	vec3 base;
	if (surface == 0) {
		base = vec3(0.895, 0.866, 0.792) + grain * 0.32;
		float contact = rectangle(worldPosition.xz - vec2(4.88, 0.20), vec2(4.95, 6.43), 0.36);
		float soft = rectangle(worldPosition.xz - vec2(5.15, 0.48), vec2(5.12, 6.54), 0.87);
		base *= 1.0 - 0.22*contact - 0.12*soft - 0.16*lidShadow(worldPosition);
	} else if (surface == 3) {
		float thread = 0.025*cos(local.z*950.0);
		base = vec3(0.59, 0.31, 0.145) + grain*0.24 + thread;
	} else if (surface == 2 && abs(topFace) < 0.5) {
		float line = 0.5 + 0.5*cos(115.0*local.y + 0.13*sin(30.0*local.x+12.0*local.z));
		base = mix(vec3(0.77,0.64,0.45), vec3(0.95,0.865,0.70), smoothstep(0.03,0.65,line));
	} else if (surface == 4 && topFace > 0.5) {
		float cloth = smoothstep(0.067,0.071,uv.x);
		base = mix(vec3(0.66,0.36,0.16)+grain*0.30, texture(coverArt,vec2((uv.x-0.069)/0.931,uv.y)).rgb,cloth);
		base *= 1.0 - 0.22*exp(-abs(uv.x-0.054)*540.0);
	} else if ((surface == 4 && topFace < -0.5) || surface == 2 || surface == 5) {
		base = vec3(0.968,0.91,0.765) + grain*0.38;
		base *= 1.0 - 0.095*exp(-abs(uv.x)*13.0);
		if (abs(topFace) > 0.5) {
			float margin = min(min(uv.x,1.0-uv.x),min(uv.y,1.0-uv.y)*1.30);
			float aa = max(fwidth(margin),0.0005);
			float rule = 1.0-smoothstep(0.0008,0.0008+aa,abs(margin-0.053));
			float inset = 1.0-smoothstep(0.0004,0.0004+aa,abs(margin-0.062));
			base *= 1.0 - 0.20*rule - 0.10*inset;
		}
		if (surface != 4) base *= 1.0 - 0.23*lidShadow(worldPosition);
	} else {
		base = vec3(0.085,0.27,0.24) + grain*0.23;
	}
	float light = surface == 0 ? 1.0 : 0.69 + 0.32*max(dot(n,normalize(vec3(-0.43,1.0,-0.34))),0.0);
	color = vec4(base*light,1.0);
}
