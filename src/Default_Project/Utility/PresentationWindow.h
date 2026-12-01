#pragma once

struct GLFWwindow;

class PresentationWindow {
public:
	static void FitToWorkArea(GLFWwindow* window);
	void ToggleFullscreen(GLFWwindow* window);
	static void SaveScreenshot(int width, int height);

private:
	int windowX = 0, windowY = 0, windowWidth = 0, windowHeight = 0;
	bool wasMaximized = false;
};
