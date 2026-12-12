#include "Window.hpp"
#include "core.h"
#include "Game.h"

extern "C" {
	_declspec (dllexport) DWORD NvOptimusEnablement = 0x00000001;
}

int WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PSTR lpCmdLine, int nCmdShow)
{
	const int width = 1280;
	const int height = 720;

	Window win;
	win.create(100, 100, width, height, "Grass Field");

	Core* core = new Core();
	core->init(win.hwnd, width, height);

	// The game owns everything that holds GPU resources, so it's deleted before the Core.
	// (It's on the heap because it's large: bone matrices, glyph tables, etc.)
	Game* game = new Game();
	int result = 0;
	if (game->init(&win, core, "Levels/field.level"))
	{
		game->run();
	}
	else
	{
		OutputDebugStringA("The game failed to load - see the messages above\n");
		result = -1;
	}
	core->flushGraphicsQueue();
	delete game;
	delete core;
	return result;
}
