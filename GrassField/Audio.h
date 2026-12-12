#pragma once

#include <Windows.h>
#include <mmsystem.h>
#include <string>
#pragma comment(lib, "winmm.lib")

// Background ambience: one WAV looping quietly behind the game, using Windows' built-in PlaySound
// (no extra libraries). SND_ASYNC returns straight away and plays in the background; SND_LOOP repeats
// it until stopped. The WAV is made to loop seamlessly by Tools/make_ambience.py.
class Ambience
{
public:
	std::string file;
	bool playing = false;

	void play(const std::string& filename)
	{
		file = filename;
		if (file.empty()) return;
		playing = PlaySoundA(file.c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_LOOP | SND_NODEFAULT) != FALSE;
		if (!playing) OutputDebugStringA(("Couldn't play ambience: " + file + "\n").c_str());
	}

	void stop()
	{
		PlaySoundA(NULL, NULL, 0);
		playing = false;
	}

	void toggle()
	{
		if (playing) stop(); else play(file);
	}

	~Ambience() { stop(); }
};
