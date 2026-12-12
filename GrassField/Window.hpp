#pragma once

#include <Windows.h>
#include <string>

#define WINDOW_GET_X_LPARAM(lp) ((int)(short)LOWORD(lp))
#define WINDOW_GET_Y_LPARAM(lp) ((int)(short)HIWORD(lp))

class Window
{
public:
	HWND hwnd = nullptr;
	HINSTANCE hinstance = nullptr;

	bool keys[256] = {};
	int mousex = 0;
	int mousey = 0;
	bool mouseButtons[3] = {};
	int clientWidth = 1;  
	int clientHeight = 1;  

	static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

	void updateMouse(int x, int y);
	void create(int window_x, int window_y, int window_width, int window_height,
		const std::string& window_name, float zoom = 1.0f, bool window_fullscreen = false);
	void processMessages();
};