#pragma once

#include <Windows.h>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>
#include <fstream>

// Performance measurement for the report.
// Opens a console window next to the game and, once a second, prints the frame rate over that second,
// the average and worst frame time, where the player is and what's happening. The same rows go into
// fps_log.csv (open it in Excel to graph), and a summary of the whole session goes to fps_summary.txt
// when the game closes.
//
// FPS = frames / seconds. Frame time (ms) is the more useful number: averages hide stutters, so the
// worst frame in each second is logged too. A steady game has worst close to average.
// Note: with vsync on, the GPU waits for the monitor, so FPS sits at the refresh rate (e.g. 60);
// turn vsync off (V) to measure what the game really costs.
class FrameStats
{
public:
	float interval = 1.0f;            // seconds per reading
	std::vector<float> window;        // frame times (seconds) in the current reading
	std::vector<float> allFrames;     // every frame time this session, for the summary
	std::vector<float> readings;      // FPS of each reading
	float windowTime = 0.0f;
	float sessionTime = 0.0f;
	std::ofstream csv;

	void open()
	{
		// A console window for this process; printf output is redirected into it.
		// (AllocConsole fails if there is one already, e.g. a Console-subsystem build: keep using it.)
		AllocConsole();
		FILE* stream = nullptr;
		freopen_s(&stream, "CONOUT$", "w", stdout);
		SetConsoleTitleA("Grass Field - performance");
		printf("Grass Field performance log: one line per second (also written to fps_log.csv)\n");
		printf("Keys: V = vsync on/off, F = on-screen FPS counter\n\n");
		csv.open("fps_log.csv");
		csv << "time_s,screen,fps,avg_frame_ms,worst_frame_ms,best_frame_ms,player_x,player_z,soldier_state,vsync\n";
	}

	void loaded(float seconds)
	{
		printf("Loading took %.2f s\n\n", seconds);
	}

	// Called once per frame with the real (unclamped) frame time
	void frame(float seconds, const std::string& screen, float x, float z, const std::string& soldierState, bool vsync)
	{
		window.push_back(seconds);
		allFrames.push_back(seconds);
		windowTime += seconds;
		sessionTime += seconds;
		if (windowTime < interval) return;

		float fps = window.size() / windowTime;
		float worst = 0.0f, best = 1e9f;
		for (float t : window)
		{
			if (t > worst) worst = t;
			if (t < best) best = t;
		}
		float average = windowTime / window.size();
		readings.push_back(fps);
		printf("%7.1f s  %-8s %7.1f FPS   avg %6.2f ms  worst %6.2f ms   at (%6.1f, %6.1f)  soldier: %-7s vsync %s\n",
			sessionTime, screen.c_str(), fps, average * 1000.0f, worst * 1000.0f, x, z, soldierState.c_str(), vsync ? "on" : "off");
		csv << sessionTime << "," << screen << "," << fps << "," << average * 1000.0f << "," << worst * 1000.0f << ","
			<< best * 1000.0f << "," << x << "," << z << "," << soldierState << "," << (vsync ? 1 : 0) << "\n";
		csv.flush();
		window.clear();
		windowTime = 0.0f;
	}

	// The last reading, for the on-screen counter
	float currentFPS() const { return readings.empty() ? 0.0f : readings.back(); }

	void writeSummary()
	{
		if (allFrames.empty()) return;
		float total = 0.0f, worst = 0.0f;
		int over33 = 0; // frames slower than 30 FPS would allow: these are visible stutters
		for (float t : allFrames)
		{
			total += t;
			if (t > worst) worst = t;
			if (t > 1.0f / 30.0f) over33++;
		}
		float mean = total / allFrames.size();
		float variance = 0.0f;
		for (float t : allFrames) variance += (t - mean) * (t - mean);
		float deviation = sqrtf(variance / allFrames.size());
		float lowest = 1e9f, highest = 0.0f;
		for (float r : readings)
		{
			if (r < lowest) lowest = r;
			if (r > highest) highest = r;
		}
		std::ofstream out("fps_summary.txt");
		out << "Grass Field performance summary\n";
		out << "Session length:          " << sessionTime << " s, " << allFrames.size() << " frames\n";
		out << "Average FPS:             " << allFrames.size() / total << "\n";
		out << "Average frame time:      " << mean * 1000.0f << " ms\n";
		out << "Frame time std. dev.:    " << deviation * 1000.0f << " ms (lower = steadier)\n";
		out << "Worst single frame:      " << worst * 1000.0f << " ms\n";
		if (!readings.empty())
		{
			out << "Lowest / highest second: " << lowest << " / " << highest << " FPS\n";
		}
		out << "Frames over 33.3 ms:     " << over33 << " (" << (100.0f * over33 / allFrames.size()) << "%)\n";
		out << "(Each second's numbers are in fps_log.csv)\n";
	}
};
