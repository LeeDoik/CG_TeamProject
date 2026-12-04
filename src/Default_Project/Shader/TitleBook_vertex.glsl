#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
uniform mat4 model;
uniform mat4 viewProjection;
out vec3 worldPosition;
out vec3 faceNormal;
out vec3 local;
out float topFace;
void main() {
	vec4 world = model * vec4(position, 1.0);
	worldPosition = world.xyz;
	faceNormal = normalize(transpose(inverse(mat3(model))) * normal);
	local = position;
	topFace = normal.y;
	gl_Position = viewProjection * world;
}
