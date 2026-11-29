#version 330 core
in vec2 TexCoords;
in vec2 LocalUV;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform vec4 uColor;
uniform float uFillAmount; // Progress Bar 채움 비율 (0.0 ~ 1.0, 일반 UI는 1.0)
uniform bool uIsFont;      // true: 폰트 아틀라스의 R채널을 알파값으로 사용

void main()
{
    if (LocalUV.x > uFillAmount) discard;

    vec4 sampled = texture(uTexture, TexCoords);
    if (uIsFont) {
        FragColor = vec4(uColor.rgb, uColor.a * sampled.r);
    } else {
        FragColor = sampled * uColor;
    }
}