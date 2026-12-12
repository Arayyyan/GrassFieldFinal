#pragma once

#include <Windows.h>
#include "Maths.h"
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>

// Data-driven level loading: everything placed in the world comes from a small text file
// (Levels/field.level) rather than being written into the C++. One command per line:
//   command arg arg ... | text shown to the player
struct LevelTree { float x, z, scale, yaw; };
struct LevelTask { std::string type; std::vector<float> values; std::string text; };

class Level
{
public:
	std::string terrainAlbedo, terrainNormal;
	std::string treeModel;
	std::vector<LevelTree> trees;
	std::string shrubModel;
	int shrubCount = 0;
	unsigned int shrubSeed = 1;
	std::string npcModel;
	std::vector<Vec3> patrol;
	std::map<std::string, std::string> npcAnimations; // state name -> animation name
	std::string ambience;
	std::string weaponModel;
	float weaponScale = 1.0f;
	Vec3 weaponRightGrip, weaponLeftGrip;
	Vec3 spawn;
	float spawnYaw = 0.0f;
	std::vector<LevelTask> tasks;
	std::map<std::string, std::vector<std::string>> dialogue; // topic -> lines

	static float radians(float degrees) { return degrees * M_PI / 180.0f; }

	bool load(const std::string& filename)
	{
		std::ifstream file(filename);
		if (!file.is_open())
		{
			OutputDebugStringA(("Failed to open level file: " + filename + "\n").c_str());
			return false;
		}
		std::string line;
		int lineNumber = 0;
		while (std::getline(file, line))
		{
			lineNumber++;
			// Split off the player-facing text after '|', then drop comments
			std::string text;
			size_t bar = line.find('|');
			if (bar != std::string::npos)
			{
				text = trim(line.substr(bar + 1));
				line = line.substr(0, bar);
			}
			size_t hash = line.find('#');
			if (hash != std::string::npos) line = line.substr(0, hash);
			std::istringstream in(line);
			std::string command;
			if (!(in >> command)) continue; // blank line

			if (command == "terrain") in >> terrainAlbedo >> terrainNormal;
			else if (command == "treemodel") in >> treeModel;
			else if (command == "tree")
			{
				LevelTree t;
				in >> t.x >> t.z >> t.scale >> t.yaw;
				t.yaw = radians(t.yaw);
				trees.push_back(t);
			}
			else if (command == "shrubs") in >> shrubModel >> shrubCount >> shrubSeed;
			else if (command == "npc") in >> npcModel;
			else if (command == "ambience") in >> ambience;
			else if (command == "weapon") in >> weaponModel >> weaponScale;
			else if (command == "weapongrips")
			{
				in >> weaponRightGrip.x >> weaponRightGrip.y >> weaponRightGrip.z;
				in >> weaponLeftGrip.x >> weaponLeftGrip.y >> weaponLeftGrip.z;
			}
			else if (command == "patrol")
			{
				float x, z;
				in >> x >> z;
				patrol.push_back(Vec3(x, 0.0f, z));
			}
			else if (command == "npcanimation")
			{
				std::string state, name;
				in >> state;
				std::getline(in, name); // the animation name can contain spaces
				npcAnimations[state] = trim(name);
			}
			else if (command == "spawn")
			{
				in >> spawn.x >> spawn.z >> spawnYaw;
				spawnYaw = radians(spawnYaw);
			}
			else if (command == "task")
			{
				LevelTask t;
				in >> t.type;
				float v;
				while (in >> v) t.values.push_back(v);
				t.text = text;
				tasks.push_back(t);
			}
			else if (command == "say")
			{
				std::string topic;
				in >> topic;
				dialogue[topic].push_back(text);
			}
			else
			{
				OutputDebugStringA((filename + " line " + std::to_string(lineNumber) + ": unknown command '" + command + "'\n").c_str());
			}
		}
		return true;
	}

private:
	static std::string trim(const std::string& s)
	{
		size_t a = s.find_first_not_of(" \t\r\n");
		if (a == std::string::npos) return "";
		size_t b = s.find_last_not_of(" \t\r\n");
		return s.substr(a, b - a + 1);
	}
};
