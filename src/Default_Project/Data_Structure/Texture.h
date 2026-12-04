#pragma once
#include <GL/glew.h>
#include <string>

class Texture {
public:
	GLuint id = 0;
	int width = 0, height = 0, channels = 0;
	std::string path;

	// 로드 방식. 따로 적지 않으면 Default
	//  Default: 밉맵(GL_LINEAR_MIPMAP_LINEAR) + GL_REPEAT (메시·UI 텍스처)
	//  Sprite : 밉맵 없는 GL_LINEAR + GL_CLAMP_TO_EDGE (캐릭터 같은 스프라이트. 크게 줄여 그려도 윤곽이 뭉개지지 않게)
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