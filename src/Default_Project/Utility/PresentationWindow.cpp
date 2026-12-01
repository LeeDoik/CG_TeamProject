#include "PresentationWindow.h"
#define NOMINMAX
#include <windows.h>
#include <gl/glew.h>
#include <gl/glfw3.h>
#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
	// 프로젝터가 보조 모니터일 수도 있으므로 창이 가장 많이 걸쳐 있는 화면을 고른다.
	GLFWmonitor* WindowMonitor(int x, int y, int w, int h) {
		GLFWmonitor* best = glfwGetPrimaryMonitor();
		int count = 0, largest = 0;
		GLFWmonitor** monitors = glfwGetMonitors(&count);
		for (int i = 0; i < count; ++i) {
			const GLFWvidmode* mode = glfwGetVideoMode(monitors[i]);
			if (!mode) continue;
			int mx, my;
			glfwGetMonitorPos(monitors[i], &mx, &my);
			const int overlapW = std::max(0, std::min(x + w, mx + mode->width) - std::max(x, mx));
			const int overlapH = std::max(0, std::min(y + h, my + mode->height) - std::max(y, my));
			if (overlapW * overlapH > largest) { largest = overlapW * overlapH; best = monitors[i]; }
		}
		return best;
	}
}

void PresentationWindow::FitToWorkArea(GLFWwindow* window) {
	GLFWmonitor* monitor = glfwGetPrimaryMonitor();
	if (!monitor) return;
	int x, y, workW, workH, left, top, right, bottom, w, h;
	glfwGetMonitorWorkarea(monitor, &x, &y, &workW, &workH);
	glfwGetWindowFrameSize(window, &left, &top, &right, &bottom);
	glfwGetWindowSize(window, &w, &h);
	// 제목 표시줄과 작업 표시줄을 포함해 작은 노트북에도 처음 창이 다 들어가게 한다.
	const float scale = std::min({1.0f, float(workW - left - right) / w, float(workH - top - bottom) / h});
	if (scale <= 0.0f) return;
	w = std::max(1, static_cast<int>(w * scale));
	h = std::max(1, static_cast<int>(h * scale));
	glfwSetWindowSize(window, w, h);
	glfwSetWindowPos(window, x + left + (workW - left - right - w) / 2, y + top + (workH - top - bottom - h) / 2);
}

void PresentationWindow::ToggleFullscreen(GLFWwindow* window) {
	if (glfwGetWindowMonitor(window)) {
		glfwSetWindowMonitor(window, nullptr, windowX, windowY, windowWidth, windowHeight, GLFW_DONT_CARE);
		// 모니터 모드가 복구된 뒤의 DPI로 원래 클라이언트 위치와 크기를 맞춘다.
		glfwSetWindowPos(window, windowX, windowY);
		glfwSetWindowSize(window, windowWidth, windowHeight);
		if (wasMaximized) glfwMaximizeWindow(window);
		return;
	}
	glfwGetWindowPos(window, &windowX, &windowY);
	glfwGetWindowSize(window, &windowWidth, &windowHeight);
	GLFWmonitor* monitor = WindowMonitor(windowX, windowY, windowWidth, windowHeight);
	const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : nullptr;
	if (!mode) return;
	wasMaximized = glfwGetWindowAttrib(window, GLFW_MAXIMIZED) == GLFW_TRUE;
	if (wasMaximized) {
		// 최대화하기 전의 창 크기까지 보존해야 나중에 '이전 크기로'가 동작한다.
		glfwRestoreWindow(window);
		glfwGetWindowPos(window, &windowX, &windowY);
		glfwGetWindowSize(window, &windowWidth, &windowHeight);
	}
	glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
}

void PresentationWindow::SaveScreenshot(int width, int height) {
	std::error_code ec;
	const std::filesystem::path folder("Screenshots");
	std::filesystem::create_directories(folder, ec);
	if (ec) { std::cerr << "Screenshots: " << ec.message() << std::endl; return; }
	SYSTEMTIME now;
	GetLocalTime(&now);
	const auto path = folder / std::format("popupbook-{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}.bmp",
		now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
	std::ofstream file(path, std::ios::binary);
	if (!file) { std::cerr << "Cannot open " << path << std::endl; return; }

	// BMP와 OpenGL은 모두 아래쪽 줄부터 시작한다. BMP의 BGR·4바이트 줄 경계로 직접 읽는다.
	const size_t stride = (static_cast<size_t>(width) * 3 + 3) & ~size_t(3);
	std::vector<unsigned char> pixels(stride * height);
	GLint oldPack, oldBuffer;
	glGetIntegerv(GL_PACK_ALIGNMENT, &oldPack);
	glGetIntegerv(GL_READ_BUFFER, &oldBuffer);
	glPixelStorei(GL_PACK_ALIGNMENT, 4);
	glReadBuffer(GL_BACK);
	glReadPixels(0, 0, width, height, GL_BGR, GL_UNSIGNED_BYTE, pixels.data());
	glPixelStorei(GL_PACK_ALIGNMENT, oldPack);
	glReadBuffer(oldBuffer);

	BITMAPINFOHEADER info{};
	info.biSize = sizeof(info);
	info.biWidth = width;
	info.biHeight = height;
	info.biPlanes = 1;
	info.biBitCount = 24;
	info.biCompression = BI_RGB;
	info.biSizeImage = static_cast<DWORD>(pixels.size());
	BITMAPFILEHEADER header{};
	header.bfType = 0x4d42;
	header.bfOffBits = sizeof(header) + sizeof(info);
	header.bfSize = header.bfOffBits + info.biSizeImage;
	file.write(reinterpret_cast<const char*>(&header), sizeof(header));
	file.write(reinterpret_cast<const char*>(&info), sizeof(info));
	file.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
	if (!file) std::cerr << "Cannot write " << path << std::endl;
}
