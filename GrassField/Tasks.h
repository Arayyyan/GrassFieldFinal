#pragma once

#include "Level.h"
#include "Maths.h"
#include <string>
#include <vector>
#include <set>
#include <cmath>

// The player's to-do list, built from the "task" lines in the level file. Types:
//   talk          talk to the soldier (he hands out the rest of the list)
//   visit x z r   stand within r metres of (x, z)
//   flowers n     pick flowers from n different shrubs
//   sunset s      look at the sun for s seconds in a row
//   report        talk to the soldier again once everything else is done
struct Task
{
	std::string type;
	std::vector<float> values;
	std::string text;
	bool done = false;
};

class Tasks
{
public:
	std::vector<Task> list;
	bool given = false;          // the soldier has handed out the list
	std::set<int> picked;        // shrubs already picked from (each counts once)
	float sunsetTimer = 0.0f;
	bool watchingSunset = false; // the player is looking at the sun right now

	void load(const std::vector<LevelTask>& tasks)
	{
		for (const LevelTask& t : tasks)
		{
			Task task;
			task.type = t.type;
			task.values = t.values;
			task.text = t.text;
			list.push_back(task);
		}
	}

	Task* find(const std::string& type)
	{
		for (Task& t : list) if (t.type == type) return &t;
		return nullptr;
	}

	bool isDone(const std::string& type) { Task* t = find(type); return t == nullptr || t->done; }

	bool allDone()
	{
		for (const Task& t : list) if (!t.done) return false;
		return true;
	}

	// Everything apart from the final report is finished
	bool readyToReport()
	{
		for (const Task& t : list) if (!t.done && t.type != "report") return false;
		return true;
	}

	int flowersNeeded() { Task* t = find("flowers"); return (t && !t->values.empty()) ? (int)t->values[0] : 0; }
	float sunsetNeeded() { Task* t = find("sunset"); return (t && !t->values.empty()) ? t->values[0] : 0.0f; }
	bool wantsFlowers() { return given && !isDone("flowers"); }

	void complete(const std::string& type) { Task* t = find(type); if (t) t->done = true; }

	// Returns true if this shrub hadn't been picked from yet
	bool pickFlower(int shrub)
	{
		if (!wantsFlowers() || picked.count(shrub)) return false;
		picked.insert(shrub);
		if ((int)picked.size() >= flowersNeeded()) complete("flowers");
		return true;
	}

	// feet: the player's position on the ground. view: the direction they're looking. sun: towards the sun
	void update(float dt, Vec3 feet, Vec3 view, Vec3 sun)
	{
		watchingSunset = false;
		if (!given) return;
		for (Task& t : list)
		{
			if (t.done) continue;
			if (t.type == "visit" && t.values.size() >= 3)
			{
				float dx = feet.x - t.values[0], dz = feet.z - t.values[1];
				if (sqrtf((dx * dx) + (dz * dz)) < t.values[2]) t.done = true;
			}
			else if (t.type == "sunset")
			{
				// Looking at the sun: the angle between the view direction and the sun direction is
				// under ~12 degrees, i.e. their dot product (both unit length) is over cos(12 degrees)
				if (view.normalize().dot(sun.normalize()) > 0.978f)
				{
					watchingSunset = true;
					sunsetTimer += dt;
					if (sunsetTimer >= sunsetNeeded()) t.done = true;
				}
				else
				{
					sunsetTimer = 0.0f; // has to be one unbroken look
				}
			}
		}
	}

	// The line shown in the checklist, with progress where it helps
	std::string label(const Task& t)
	{
		if (t.type == "flowers") return t.text + " (" + std::to_string((int)picked.size()) + "/" + std::to_string(flowersNeeded()) + ")";
		if (t.type == "sunset" && !t.done && sunsetTimer > 0.0f)
		{
			int tenths = (int)(sunsetTimer * 10.0f);
			return t.text + " (" + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + "s)";
		}
		return t.text;
	}

	// Which conversation the soldier should have next
	std::string conversationTopic()
	{
		if (!isDone("talk")) return "intro";
		if (allDone()) return "done";
		if (readyToReport()) return "report";
		return "busy";
	}
};
