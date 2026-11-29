#pragma once
#include <GL/glew.h>
#include <string>

class Texture {
public:
	GLuint id = 0;
	int width = 0, height = 0, channels = 0;
	std::string path;

	Texture(const std::string& filePath);
	~Texture();

	// GPU 핸들 이중 해제(glDeleteTextures) 방지를 위한 복사 금지 및 이동 허용
	Texture(const Texture&) = delete;
	Texture& operator=(const Texture&) = delete;
	Texture(Texture&& other) noexcept;
	Texture& operator=(Texture&& other) noexcept;

	void Bind(GLuint unit = 0) const;
};