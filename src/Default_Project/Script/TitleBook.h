#pragma once

#include <gl/glew.h>
#include <memory>
#include <gl/glm/glm.hpp>

class Texture;

// 타이틀 책은 그리기 자원만 가진다. 튜토리얼의 충돌·오브젝트 목록에는 넣지 않는다.
class TitleBook {
  public:
	static constexpr float duration = 2.67f;
	static constexpr float stageStart = 1.12f;
	static constexpr float pageY = -1.0f;
	struct Framing {
		glm::vec3 focus, toEye;
		float distance, halfHeight, shiftX;
	};

	TitleBook();
	TitleBook(const TitleBook&) = delete;
	TitleBook& operator=(const TitleBook&) = delete;
	~TitleBook();
	void Load();
	static Framing Frame(float time, float idle, float aspect);
	static float Tableau(float time);
	void Draw(const glm::mat4& viewProjection, float time, float idle) const;
	void SetStageBounds(float time) const;
	void ClearStageBounds() const;
	void Capture(int width, int height);
	Texture* Captured() const { return captured.get(); }

  private:
	std::unique_ptr<Texture> captured;
	GLuint vao = 0, vbo = 0, program = 0;
	GLsizei vertices = 0;
	GLint modelLoc = -1, vpLoc = -1, surfaceLoc = -1, hingeLoc = -1;
	GLuint stagePrograms[2]{};
	GLint boundsLoc[2]{};
	Texture *cover = nullptr, *paper = nullptr;
};
