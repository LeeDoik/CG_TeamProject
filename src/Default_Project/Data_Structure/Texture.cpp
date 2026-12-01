#define _CRT_SECURE_NO_WARNINGS
#define STB_IMAGE_IMPLEMENTATION

#pragma warning(push, 0)
#include <stb/stb_image.h>
#pragma warning(pop)

#include "Texture.h"
#include <iostream>
#include <utility>
#include <vector>
#include <cstring>

namespace {
	// 투명 텍셀(알파 0)의 RGB를 가장 가까운 불투명 텍셀 색으로 채운다 (alpha bleeding).
	//  PNG의 투명 부분 RGB가 검정(0,0,0)이라 GL_LINEAR 보간·밉맵 축소가 가장자리에 검정을 섞어 테두리가 어두워진다.
	//  알파는 그대로 두므로 투명한 곳은 여전히 안 보인다. 밉맵 단계가 커져도 되게 투명 영역 전체를 채운다(BFS, 한 번만 훑음).
	void BleedTransparentColor(unsigned char* rgba, int width, int height) {
		const int n = width * height;
		std::vector<unsigned char> filled(n, 0);
		std::vector<int> queue;
		queue.reserve(n);
		for (int i = 0; i < n; ++i) if (rgba[i * 4 + 3] > 0) { filled[i] = 1; queue.push_back(i); }
		const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
		for (size_t q = 0; q < queue.size(); ++q) {
			int i = queue[q], x = i % width, y = i / width;
			for (int k = 0; k < 4; ++k) {
				int nx = x + dx[k], ny = y + dy[k];
				if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
				int j = ny * width + nx;
				if (filled[j]) continue;
				filled[j] = 1;
				std::memcpy(rgba + j * 4, rgba + i * 4, 3);	// RGB만 복사, 알파는 0 그대로
				queue.push_back(j);
			}
		}
	}
}

Texture::Texture(const std::string& filePath, Usage usage) : path(filePath) {
	stbi_set_flip_vertically_on_load(true); // OpenGL UV 좌표계(좌하단 원점)에 맞춤
	unsigned char* data = stbi_load(("Assets/" + filePath).c_str(), &width, &height, &channels, 0);

	if (data) {
		if (channels == 4) BleedTransparentColor(data, width, height);	// 스프라이트·UI 그림 가장자리가 어두워지지 않게 (9bb2092까지 있던 처리)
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

		// Sprite는 9bb2092까지처럼 밉맵 없이 GL_LINEAR·CLAMP_TO_EDGE로 올린다.
		//  384×512 캐릭터 그림을 화면에서 100px 남짓으로 줄여 그리면 밉맵 단계가 섞여 눈·단추·종이 질감이 뭉개진다.
		const bool sprite = (usage == Sprite);
		const GLint wrap = sprite ? GL_CLAMP_TO_EDGE : GL_REPEAT;
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, sprite ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

		glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, dataFormat, GL_UNSIGNED_BYTE, data);
		if (!sprite) glGenerateMipmap(GL_TEXTURE_2D);	// Sprite는 밉맵을 쓰지 않으므로 만들지 않는다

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