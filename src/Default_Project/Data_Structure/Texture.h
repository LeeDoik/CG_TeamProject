#pragma once
#include <GL/glew.h>
#include <string>

class Texture {
public:
	GLuint id = 0;
	int width = 0, height = 0, channels = 0;
	std::string path;

	// 메시는 밉맵과 반복 래핑을 쓰고, 스프라이트는 선형 필터로 가장자리에서 자른다.
	enum Usage { Default, Sprite };

	Texture() = default; // 화면 복사 같은 렌더 타깃은 파일 없이 GPU 텍스처를 소유한다.
	Texture(const std::string& filePath, Usage usage = Default);
	~Texture();

	// GPU 핸들 이중 해제(glDeleteTextures) 방지를 위한 복사 금지 및 이동 허용
	Texture(const Texture&) = delete;
	Texture& operator=(const Texture&) = delete;
	Texture(Texture&& other) noexcept;
	Texture& operator=(Texture&& other) noexcept;

	void Bind(GLuint unit = 0) const;
};