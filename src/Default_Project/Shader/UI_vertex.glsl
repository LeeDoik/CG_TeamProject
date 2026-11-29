#version 330 core
layout (location = 0) in vec4 aVertex; // xy: 로컬 좌표(0~1), zw: UV(0~1)

out vec2 TexCoords;
out vec2 LocalUV;

uniform mat4 uProjection;
uniform mat4 uModel;
uniform vec4 uUVRect; // 기본값 (0.0, 0.0, 1.0, 1.0) -> 폰트 아틀라스 조각 영역 지정용

void main()
{
    LocalUV = aVertex.zw;
    TexCoords = uUVRect.xy + aVertex.zw * uUVRect.zw;
    gl_Position = uProjection * uModel * vec4(aVertex.xy, 0.0, 1.0);
}