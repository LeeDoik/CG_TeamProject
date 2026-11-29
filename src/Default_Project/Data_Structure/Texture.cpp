#define _CRT_SECURE_NO_WARNINGS
#define STB_IMAGE_IMPLEMENTATION

#pragma warning(push, 0)
#include "stb_image.h"
#pragma warning(pop)

#include "Texture.h"
#include <iostream>
#include <utility>

Texture::Texture(const std::string& filePath) : path(filePath) {
	stbi_set_flip_vertically_on_load(true); // OpenGL UV 좌표계(좌하단 원점)에 맞춤
	unsigned char* data = stbi_load(("Assets/" + filePath).c_str(), &width, &height, &channels, 0);

	if (data) {
		GLenum internalFormat = GL_RGBA8;
		GLenum dataFormat = GL_RGBA;

		if (channels == 4) {
			internalFormat = GL_RGBA8;
			dataFormat = GL_RGBA;
		}
		else if (channels == 3) {
			internalFormat = GL_RGB8;
			dataFormat = GL_RGB;
		}
		else if (channels == 1) {
			internalFormat = GL_R8;
			dataFormat = GL_RED;
		}

		glGenTextures(1, &id);
		glBindTexture(GL_TEXTURE_2D, id);

		// 가로 크기가 4의 배수가 아닌 RGB/단일 채널 이미지도 안전하게 업로드
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, dataFormat, GL_UNSIGNED_BYTE, data);
		glGenerateMipmap(GL_TEXTURE_2D);

		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glBindTexture(GL_TEXTURE_2D, 0);

		stbi_image_free(data);
	}
	else {
		std::cout << "텍스처 로드 실패: " << filePath << " (" << stbi_failure_reason() << ")" << std::endl;
	}
}

Texture::~Texture() {
	if (id != 0) glDeleteTextures(1, &id);
}

Texture::Texture(Texture&& other) noexcept
	: id(other.id), width(other.width), height(other.height), channels(other.channels), path(std::move(other.path)) {
	other.id = 0;
}

Texture& Texture::operator=(Texture&& other) noexcept {
	if (this != &other) {
		if (id != 0) glDeleteTextures(1, &id);
		id = other.id;
		width = other.width;
		height = other.height;
		channels = other.channels;
		path = std::move(other.path);
		other.id = 0;
	}
	return *this;
}

void Texture::Bind(GLuint unit) const {
	glActiveTexture(GL_TEXTURE0 + unit);
	glBindTexture(GL_TEXTURE_2D, id);
}