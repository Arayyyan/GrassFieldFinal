#include "Window.hpp"
#include <cstdlib>

Window* window = nullptr;

LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg)
	{
	case WM_DESTROY:
	case WM_CLOSE:
	{
		PostQuitMessage(0);
		std::exit(0);
		return 0;
	}
	case WM_SIZE:
	{
		if (window && LOWORD(lParam) > 0 && HIWORD(lParam) > 0)
		{
			window->clientWidth = LOWORD(lParam);
			window->clientHeight = HIWORD(lParam);
		}
		return 0;
	}
	case WM_KEYDOWN:
	{
		if (window) window->keys[(unsigned int)wParam] = true;
		return 0;
	}
	case WM_KEYUP:
	{
		if (window) window->keys[(unsigned int)wParam] = false;
		return 0;
	}
	case WM_LBUTTONDOWN:
	{
		if (window)
		{
			window->updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
			window->mouseButtons[0] = true;
		}
		return 0;
	}
	case WM_LBUTTONUP:
	{
		if (window)
		{
			window->updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
			window->mouseButtons[0] = false;
		}
		return 0;
	}
	case WM_MOUSEMOVE:
	{
		if (window)
		{
			window->updateMouse(WINDOW_GET_X_LPARAM(lParam), WINDOW_GET_Y_LPARAM(lParam));
		}
		return 0;
	}
	default:
	{
		return DefWindowProc(hwnd, msg, wParam, lParam);
	}
	}
}

void Window::updateMouse(int x, int y)
{
	mousex = x;
	mousey = y;
}

void Window::create(int window_x, int window_y, int window_width, int window_height,
	const std::string& window_name, float zoom, bool window_fullscreen)
{
	window = this;
	clientWidth = window_width;
	clientHeight = window_height;
	hinstance = GetModuleHandle(NULL);

	WNDCLASSEX wc = {};
	wc.cbSize = sizeof(WNDCLASSEX);
	wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
	wc.lpfnWndProc = WndProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = 0;
	wc.hInstance = hinstance;
	wc.hIcon = LoadIcon(NULL, IDI_WINLOGO);
	wc.hIconSm = wc.hIcon;
	wc.hCursor = LoadCursor(NULL, IDC_ARROW);
	wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
	wc.lpszMenuName = NULL;

	std::wstring wname(window_name.begin(), window_name.end());
	wc.lpszClassName = wname.c_str();
	RegisterClassEx(&wc);

	DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;

	// window_width/height are the drawable (client) size; grow the window to fit the title bar and borders
	RECT rect = { 0, 0, window_width, window_height };
	AdjustWindowRect(&rect, style, FALSE);

	hwnd = CreateWindowEx(WS_EX_APPWINDOW, wname.c_str(), wname.c_str(), style,
		window_x, window_y, rect.right - rect.left, rect.bottom - rect.top, NULL, NULL, hinstance, this);
}

void Window::processMessages()
{
	MSG msg;
	ZeroMemory(&msg, sizeof(MSG));
	while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
	{
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
}