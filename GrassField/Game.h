#pragma once

#include "Window.hpp"
#include "core.h"
#include "Maths.h"
#include "Mesh.h"
#include "Shaders.h"
#include "PSOManager.h"
#include "Primitives.h"
#include "Texture.h"
#include "Terrain.h"
#include "Camera.h"
#include "Lighting.h"
#include "Grass.h"
#include "InstancedModel.h"
#include "AnimatedModel.h"
#include "NPC.h"
#include "Weapon.h"
#include "Collision.h"
#include "Level.h"
#include "Tasks.h"
#include "UI.h"
#include "FrameStats.h"
#include "Audio.h"
#include <chrono>
#include <vector>
#include <string>
#include <functional>

// The whole game: three screens (loading -> title -> playing), the world, and the HUD.
class Game
{
public:
	enum Screen { LoadingScreen, TitleScreen, Playing };

	Window* win = nullptr;
	Core* core = nullptr;
	Screen screen = LoadingScreen;
	bool quit = false;

	Shaders shaders;
	PSOManager psos;
	TextureManager textures;
	UI ui;
	Level level;
	Lighting lighting;
	Sphere skySphere;
	Terrain terrain;
	Grass grass;
	InstancedModel trees;
	InstancedModel shrubs;
	AnimatedModel soldierModel;
	NPC soldier;
	Weapon rifle;
	bool hasRifle = false;
	Camera camera;
	Tasks tasks;
	std::vector<AABB> treeColliders;
	int dirtTextures = -1;
	Matrix projection;
	float time = 0.0f;

	// Input: what was down last frame, so presses can be told apart from holds
	bool keysLastFrame[256] = {};
	bool mouseLastFrame = false;

	// Dialogue
	std::string topic;
	std::vector<std::string> lines;
	int line = -1; // -1 = no dialogue open

	std::string message;   // short notice in the middle of the screen
	float messageTime = 0.0f;
	float titleAngle = 0.0f;

	FrameStats stats;
	Ambience ambience;
	bool showFPS = false;

	bool init(Window* window, Core* c, const std::string& levelFile)
	{
		win = window;
		core = c;
		stats.open();
		auto loadStart = std::chrono::high_resolution_clock::now();
		projection = Matrix::perspective(60.0f * M_PI / 180.0f, UI::Width / UI::Height, 0.1f, 1000.0f);
		lighting.sunset();

		// The UI comes first so the loading screen can be drawn while everything else loads
		if (!shaders.load(core, "UI", "UIVS.hlsl", "UIPS.hlsl")) return false;
		psos.createPSO(core, "UI", shaders.find("UI")->vs, shaders.find("UI")->ps, UI::layout(), true);
		ui.init(core, &textures, "Models/Fonts");
		drawLoading(0.0f, "Reading the level");
		if (!level.load(levelFile)) return false;

		// Each step draws the loading screen before it starts, so the bar moves as things load
		std::vector<std::pair<std::string, std::function<bool()>>> steps = {
			{ "Compiling shaders", [&]() { return loadShaders(); } },
			{ "Shaping the terrain", [&]() { terrain.init(core); skySphere.init(core, 32, 48, 1.0f); return true; } },
			{ "Laying the dirt", [&]() {
				textures.load(core, level.terrainAlbedo, TextureType::Colour); // albedo then normal map: neighbours in the heap
				textures.load(core, level.terrainNormal, TextureType::Data);
				dirtTextures = textures.find(level.terrainAlbedo);
				return true; } },
			{ "Growing the grass", [&]() { grass.init(core); return true; } },
			{ "Planting the acacias", [&]() { return loadTrees(); } },
			{ "Waking the soldier", [&]() { return loadSoldier(); } },
			{ "Handing him his rifle", [&]() { return loadWeapon(); } },
			{ "Scattering flowers", [&]() { return loadShrubs(); } },
		};
		for (size_t i = 0; i < steps.size(); i++)
		{
			drawLoading((float)i / steps.size(), steps[i].first);
			if (!steps[i].second())
			{
				OutputDebugStringA(("Loading failed at: " + steps[i].first + "\n").c_str());
				return false;
			}
		}
		drawLoading(1.0f, "Ready");

		tasks.load(level.tasks);
		camera.spawn(level.spawn, level.spawnYaw);
		screen = TitleScreen;
		stats.loaded(std::chrono::duration<float>(std::chrono::high_resolution_clock::now() - loadStart).count());
		ambience.play(level.ambience);
		return true;
	}

	void run()
	{
		auto lastTime = std::chrono::high_resolution_clock::now();
		while (!quit)
		{
			core->beginFrame();
			win->processMessages();
			auto now = std::chrono::high_resolution_clock::now();
			float dt = std::chrono::duration<float>(now - lastTime).count();
			lastTime = now;
			stats.frame(dt, screen == TitleScreen ? "title" : "playing", camera.feet().x, camera.feet().z, soldier.stateName(), core->vsync);
			if (dt > 0.1f) dt = 0.1f; // avoid a huge jump after a stall (e.g. dragging the window)
			update(dt);

			core->beginRenderPass();
			Matrix view;
			Vec3 eye;
			sceneCamera(view, eye);
			Matrix vp = projection * view;
			drawScene(vp, eye);
			ui.begin();
			if (screen == TitleScreen) drawTitle(); else drawHUD();
			if (showFPS) drawFPS();
			ui.end(core, &psos, &shaders, &textures);
			core->finishFrame();

			for (int k = 0; k < 256; k++) keysLastFrame[k] = win->keys[k];
			mouseLastFrame = win->mouseButtons[0];
		}
		core->flushGraphicsQueue();
		ambience.stop();
		stats.writeSummary();
	}

private:
	void drawFPS()
	{
		std::string text = std::to_string((int)(stats.currentFPS() + 0.5f)) + " FPS" + (core->vsync ? "  (vsync)" : "");
		float w = ui.textWidth(text, 20) + 24;
		float y = (screen == Playing && tasks.allDone()) ? 116.0f : 20.0f; // below the "all done" banner
		ui.rect(UI::Width - 20 - w, y, w, 34, UIColour(20, 12, 24, 0.65f));
		ui.text(text, UI::Width - 32, y + 6, 20, UIColour(255, 240, 225), UI::Right, true);
	}

	// ---------- Loading ----------

	bool loadShaders()
	{
		struct ShaderSet { const char* name; const char* vs; const char* ps; const D3D12_INPUT_LAYOUT_DESC* layout; };
		ShaderSet sets[] = {
			{ "Terrain", "VS.hlsl", "TerrainPS.hlsl", &VertexLayoutCache::getStaticLayout() },
			{ "Sky", "SkyVS.hlsl", "SkyPS.hlsl", &VertexLayoutCache::getStaticLayout() },
			{ "Grass", "GrassVS.hlsl", "GrassPS.hlsl", &VertexLayoutCache::getGrassLayout() },
			{ "Animated", "AnimatedVS.hlsl", "AnimatedPS.hlsl", &VertexLayoutCache::getAnimatedLayout() },
			{ "Instanced", "InstancedVS.hlsl", "InstancedPS.hlsl", &VertexLayoutCache::getStaticInstancedLayout() },
			{ "Prop", "VS.hlsl", "PropPS.hlsl", &VertexLayoutCache::getStaticLayout() },
		};
		for (const ShaderSet& s : sets)
		{
			if (!shaders.load(core, s.name, s.vs, s.ps)) return false;
			psos.createPSO(core, s.name, shaders.find(s.name)->vs, shaders.find(s.name)->ps, *s.layout);
		}
		return true;
	}

	bool loadTrees()
	{
		if (level.trees.empty()) return true;
		trees.load(core, level.treeModel, &textures, TextureType::Colour);
		// Each tree's collision box is its trunk: the model's vertices in the bottom metre
		// (100 model units), so the player can still walk under the canopy
		AABB trunk = AABB::aroundVerticesBelow(trees.model.positions, 100.0f);
		std::vector<Matrix> worlds;
		for (const LevelTree& t : level.trees)
		{
			Matrix w = Matrix::translation(Vec3(t.x, Terrain::height(t.x, t.z), t.z)) * Matrix::rotateY(t.yaw)
				* Matrix::scaling(Vec3(t.scale, t.scale, t.scale));
			worlds.push_back(w);
			treeColliders.push_back(trunk.transformed(w));
		}
		trees.setInstances(core, worlds);
		return true;
	}

	bool loadSoldier()
	{
		soldierModel.load(core, level.npcModel, &textures);
		const char* states[NPC::StateCount] = { "Patrol", "Wait", "Notice", "Talk", "Bumped" };
		for (int s = 0; s < NPC::StateCount; s++)
		{
			auto it = level.npcAnimations.find(states[s]);
			if (it != level.npcAnimations.end()) soldier.animations[s] = it->second;
		}
		soldier.init(&soldierModel, level.patrol);
		return true;
	}

	bool loadWeapon()
	{
		if (level.weaponModel.empty()) return true; // the level doesn't give him one
		rifle.load(core, level.weaponModel, &textures);
		rifle.scale = level.weaponScale;
		rifle.rightGrip = level.weaponRightGrip;
		rifle.leftGrip = level.weaponLeftGrip;
		hasRifle = soldier.hasHands();
		return true;
	}

	// Called after the soldier's animation has been updated this frame
	void attachRifle()
	{
		if (hasRifle) rifle.attach(soldier.world(), soldier.rightHandPosition(), soldier.leftHandPosition());
	}

	// Scatter the shrubs with a fixed random seed (the same field every run), keeping clear of
	// the trees, the spawn point and the soldier's patrol route
	bool loadShrubs()
	{
		shrubs.load(core, level.shrubModel, &textures, TextureType::AlphaTested); // petals are cut-outs
		shrubs.translucency = 0.5f;
		struct Clearing { Vec3 centre; float radius; };
		std::vector<Clearing> clearings = { { level.spawn, 3.0f } };
		for (size_t i = 0; i < level.trees.size(); i++) clearings.push_back({ Vec3(level.trees[i].x, 0, level.trees[i].z), i == 0 ? 4.0f : 3.0f });
		for (size_t i = 0; i < level.patrol.size(); i++)
		{
			Vec3 next = level.patrol[(i + 1) % level.patrol.size()];
			clearings.push_back({ level.patrol[i], 3.0f });
			clearings.push_back({ (level.patrol[i] + next) * 0.5f, 3.0f });
		}
		unsigned int state = level.shrubSeed;
		auto random = [&state]() { // LCG: next = a * state + c (mod 2^32), top bits -> [0, 1)
			state = (state * 1664525u) + 1013904223u;
			return (float)(state >> 8) / 16777216.0f;
		};
		std::vector<Matrix> worlds;
		int attempts = 0;
		while ((int)worlds.size() < level.shrubCount && attempts < level.shrubCount * 50)
		{
			attempts++;
			// A third of the shrubs near the spawn point, the rest across the field
			bool closeToSpawn = ((int)worlds.size() < level.shrubCount / 3);
			float radius = closeToSpawn ? (5.0f + (random() * 20.0f)) : (25.0f + (random() * 65.0f));
			float angle = random() * 2.0f * M_PI;
			float x = level.spawn.x + cosf(angle) * radius;
			float z = level.spawn.z + sinf(angle) * radius;
			if (!terrain.inside(x, z, 3.0f)) continue;
			bool blocked = false;
			for (const Clearing& c : clearings)
			{
				if (Vec3(x - c.centre.x, 0.0f, z - c.centre.z).length() < c.radius) blocked = true;
			}
			if (blocked) continue;
			float scale = 2.5f + (random() * 1.0f); // ~1.4-2 m across, knee high, so they show above the grass
			float yaw = random() * 2.0f * M_PI;
			// Sink the base slightly so it doesn't float where the ground slopes under it
			worlds.push_back(Matrix::translation(Vec3(x, Terrain::height(x, z) - 0.05f, z)) * Matrix::rotateY(yaw)
				* Matrix::scaling(Vec3(scale, scale, scale)));
		}
		shrubs.setInstances(core, worlds);
		return true;
	}

	// One frame of the loading screen. It waits for the GPU at the end: loading reuses the same
	// command allocator to upload data, which mustn't be reset while the GPU is still drawing with it.
	void drawLoading(float progress, const std::string& label)
	{
		core->beginFrame();
		win->processMessages(); // keeps the window responsive (and stops "Not Responding")
		core->beginRenderPass();
		ui.begin();
		ui.rect(0, 0, UI::Width, UI::Height, UIColour(28, 20, 30));
		ui.text("GRASS FIELD", UI::Width * 0.5f, 230, 72, UIColour(255, 200, 150), UI::Centre, true);
		float barW = 560.0f, barX = (UI::Width - barW) * 0.5f, barY = 380.0f;
		ui.outline(barX - 4, barY - 4, barW + 8, 30, 2, UIColour(255, 200, 150, 0.8f));
		ui.rect(barX, barY, barW * progress, 22, UIColour(240, 150, 90));
		ui.text(label + "...", UI::Width * 0.5f, barY + 46, 22, UIColour(230, 220, 210), UI::Centre);
		ui.text(std::to_string((int)(progress * 100.0f + 0.5f)) + "%", UI::Width * 0.5f, barY + 80, 18, UIColour(180, 170, 160), UI::Centre);
		ui.end(core, &psos, &shaders, &textures);
		core->finishFrame();
		core->flushGraphicsQueue();
	}

	// ---------- Update ----------

	bool pressed(int key) { return win->keys[key] && !keysLastFrame[key]; }
	bool clicked() { return win->mouseButtons[0] && !mouseLastFrame; }
	// Mouse position on the UI's 1280 x 720 virtual screen, whatever size the window is
	float mouseX() { return win->mousex * UI::Width / (float)win->clientWidth; }
	float mouseY() { return win->mousey * UI::Height / (float)win->clientHeight; }

	void update(float dt)
	{
		// Keys that work on every screen
		if (pressed('V')) core->vsync = !core->vsync;
		if (pressed('F')) showFPS = !showFPS;
		if (pressed('M')) ambience.toggle();
		time += dt;
		if (messageTime > 0.0f) messageTime -= dt;
		if (screen == TitleScreen)
		{
			titleAngle += dt * 0.06f;
			// On the title screen the soldier just patrols: the "player" is somewhere far away
			soldier.update(dt, Vec3(1000.0f, 0.0f, 1000.0f));
			attachRifle();
			if (pressed(VK_RETURN)) startGame();
		}
		else if (screen == Playing)
		{
			updatePlaying(dt);
		}
	}

	void startGame()
	{
		screen = Playing;
		camera.dragging = false;
	}

	void updatePlaying(float dt)
	{
		std::vector<AABB> obstacles = treeColliders;
		obstacles.push_back(soldier.bounds());
		camera.update(win, dt, &terrain, obstacles);
		Vec3 feet = camera.feet();
		soldier.update(dt, feet);
		attachRifle();
		tasks.update(dt, feet, camera.forward(), Vec3(lighting.sunDirection.x, lighting.sunDirection.y, lighting.sunDirection.z));

		// If he stopped talking (the player walked off), close the dialogue
		if (line >= 0 && !soldier.isTalking()) closeDialogue(false);
		soldier.speaking = (line >= 0);

		if (pressed('E'))
		{
			int shrub = nearestShrub(feet);
			if (line >= 0) advanceDialogue();
			else if (soldier.canTalk(feet)) openDialogue();
			else if (shrub >= 0 && tasks.pickFlower(shrub))
			{
				showMessage("Picked a flower (" + std::to_string((int)tasks.picked.size()) + "/" + std::to_string(tasks.flowersNeeded()) + ")");
			}
		}

		// Escape only ends the game once every task is done
		if (pressed(VK_ESCAPE))
		{
			if (tasks.allDone()) quit = true;
			else showMessage("Finish all your tasks first - then Escape will end the game");
		}
	}

	// Index of an unpicked shrub within reach, or -1
	int nearestShrub(Vec3 feet)
	{
		if (!tasks.wantsFlowers()) return -1;
		int best = -1;
		float bestDistance = 2.2f;
		for (int i = 0; i < (int)shrubs.instances.size(); i++)
		{
			if (tasks.picked.count(i)) continue;
			Vec3 d = shrubs.position(i) - feet;
			d.y = 0.0f;
			if (d.length() < bestDistance) { bestDistance = d.length(); best = i; }
		}
		return best;
	}

	void showMessage(const std::string& text) { message = text; messageTime = 2.5f; }

	void openDialogue()
	{
		topic = tasks.conversationTopic();
		lines = level.dialogue[topic];
		if (lines.empty()) return;
		if (topic == "intro")
		{
			tasks.complete("talk");
			tasks.given = true;
		}
		line = 0;
		soldier.startTalking();
	}

	void advanceDialogue()
	{
		line++;
		if (line >= (int)lines.size()) closeDialogue(true);
	}

	void closeDialogue(bool finished)
	{
		if (finished && topic == "report")
		{
			tasks.complete("report");
			messageTime = 0.0f; // clear any old notice so the "all done" banner is the news
		}
		line = -1;
		soldier.stopTalking();
	}

	// ---------- Drawing ----------

	void sceneCamera(Matrix& view, Vec3& eye)
	{
		if (screen == TitleScreen)
		{
			// A slow orbit around the big tree
			Vec3 centre = level.trees.empty() ? Vec3() : Vec3(level.trees[0].x, 0.0f, level.trees[0].z);
			eye = centre + Vec3(sinf(titleAngle) * 15.0f, 0.0f, -cosf(titleAngle) * 15.0f);
			eye.y = Terrain::height(eye.x, eye.z) + 2.5f;
			Vec3 target = centre + Vec3(0.0f, Terrain::height(centre.x, centre.z) + 3.0f, 0.0f);
			view = Matrix::lookAt(eye, target, Vec3(0, 1, 0));
		}
		else
		{
			eye = camera.position;
			view = camera.view();
		}
	}

	void drawScene(Matrix& vp, Vec3 eye)
	{
		// Sky first: a big sphere that follows the camera, so it never gets closer
		Matrix skyWorld = Matrix::translation(eye) * Matrix::scaling(Vec3(500.0f, 500.0f, 500.0f));
		psos.bind(core, "Sky");
		shaders.updateConstantVS("Sky", "staticMeshBuffer", "W", &skyWorld);
		shaders.updateConstantVS("Sky", "staticMeshBuffer", "VP", &vp);
		lighting.apply(&shaders, "Sky");
		shaders.apply(core, "Sky");
		skySphere.mesh.draw(core);

		// Terrain
		Matrix identity;
		psos.bind(core, "Terrain");
		shaders.updateConstantVS("Terrain", "staticMeshBuffer", "W", &identity);
		shaders.updateConstantVS("Terrain", "staticMeshBuffer", "VP", &vp);
		lighting.apply(&shaders, "Terrain");
		shaders.apply(core, "Terrain");
		shaders.updateTexturePS(core, "Terrain", "albedoTex", dirtTextures);
		terrain.draw(core);

		// Grass: one instanced draw call per level-of-detail layer
		Vec3 playerFeet = (screen == Playing) ? camera.feet() : Vec3(1000.0f, 0.0f, 1000.0f);
		grass.draw(core, &psos, &shaders, vp, eye, time, playerFeet, soldier.position, &lighting);

		// Shrubs and acacias: one instanced draw call each
		shrubs.draw(core, &psos, &shaders, &textures, vp, grass.wind, time, eye, &lighting);
		trees.draw(core, &psos, &shaders, &textures, vp, grass.wind, time, eye, &lighting);

		// The soldier (skinned on the GPU) and his rifle
		soldier.draw(core, &psos, &shaders, &textures, vp, &lighting);
		if (hasRifle) rifle.draw(core, &psos, &shaders, &textures, vp, &lighting);
	}

	bool button(const std::string& label, float x, float y, float w, float h)
	{
		bool hover = mouseX() >= x && mouseX() <= x + w && mouseY() >= y && mouseY() <= y + h;
		ui.rect(x, y, w, h, hover ? UIColour(240, 150, 90, 0.9f) : UIColour(30, 22, 34, 0.7f));
		ui.outline(x, y, w, h, 2, UIColour(255, 200, 150, 0.9f));
		ui.text(label, x + w * 0.5f, y + (h - 30) * 0.5f, 30, UIColour(255, 240, 225), UI::Centre, true);
		return hover && clicked();
	}

	void drawTitle()
	{
		ui.rect(0, 0, 660, UI::Height, UIColour(20, 12, 24, 0.45f));
		ui.rect(660, 0, 60, UI::Height, UIColour(20, 12, 24, 0.2f)); // softer edge
		ui.text("GRASS FIELD", 80, 170, 80, UIColour(255, 205, 155), UI::Left, true);
		ui.text("A walk at sunset", 84, 268, 28, UIColour(240, 225, 210));
		if (button("Start", 80, 360, 260, 60)) startGame();
		if (button("Quit", 80, 440, 260, 60)) quit = true;
		ui.text("Click Start or press Enter", 84, 520, 18, UIColour(210, 195, 185));
		ui.text("WASD: move     Hold left mouse: look around     E: talk / pick", UI::Width * 0.5f, 660, 20, UIColour(240, 230, 220), UI::Centre);
		ui.text("M: sound on/off     V: vsync on/off     F: FPS counter     (frame rate log in the console window)", UI::Width * 0.5f, 688, 16, UIColour(210, 195, 185), UI::Centre);
	}

	void drawHUD()
	{
		Vec3 feet = camera.feet();

		// Task checklist (only "talk to the soldier" until he hands out the rest)
		std::vector<Task*> shown;
		for (Task& t : tasks.list) if (tasks.given || t.type == "talk") shown.push_back(&t);
		float panelH = 50.0f + shown.size() * 34.0f;
		ui.rect(20, 20, 470, panelH, UIColour(20, 12, 24, 0.65f));
		ui.text("Tasks", 36, 30, 24, UIColour(255, 205, 155), UI::Left, true);
		for (size_t i = 0; i < shown.size(); i++)
		{
			float y = 66.0f + i * 34.0f;
			UIColour colour = shown[i]->done ? UIColour(150, 225, 120) : UIColour(245, 235, 225);
			ui.outline(36, y + 3, 18, 18, 2, colour);
			if (shown[i]->done) ui.rect(40, y + 7, 10, 10, colour);
			ui.text(tasks.label(*shown[i]), 66, y, 20, colour);
		}

		// What E would do right now
		std::string prompt;
		if (line < 0)
		{
			if (soldier.canTalk(feet)) prompt = "[E] Talk to the soldier";
			else if (nearestShrub(feet) >= 0) prompt = "[E] Pick a flower";
		}
		if (!prompt.empty())
		{
			float w = ui.textWidth(prompt, 24) + 40;
			ui.rect((UI::Width - w) * 0.5f, 470, w, 44, UIColour(20, 12, 24, 0.6f));
			ui.text(prompt, UI::Width * 0.5f, 479, 24, UIColour(255, 240, 225), UI::Centre, true);
		}

		// Sunset progress while the player is looking at the sun
		if (tasks.watchingSunset && !tasks.isDone("sunset"))
		{
			float fraction = tasks.sunsetTimer / tasks.sunsetNeeded();
			ui.text("Watching the sunset...", UI::Width * 0.5f, 400, 22, UIColour(255, 230, 200), UI::Centre);
			ui.rect(UI::Width * 0.5f - 150, 432, 300 * fraction, 8, UIColour(255, 180, 110));
			ui.outline(UI::Width * 0.5f - 152, 430, 304, 12, 2, UIColour(255, 230, 200, 0.8f));
		}

		// Dialogue box
		if (line >= 0 && line < (int)lines.size())
		{
			ui.rect(190, 530, 900, 165, UIColour(20, 12, 24, 0.75f));
			ui.outline(190, 530, 900, 165, 2, UIColour(255, 200, 150, 0.8f));
			ui.text("Soldier", 214, 544, 24, UIColour(255, 205, 155), UI::Left, true);
			std::vector<std::string> wrapped = ui.wrap(lines[line], 24, 850);
			for (size_t i = 0; i < wrapped.size(); i++) ui.text(wrapped[i], 214, 582 + i * 32.0f, 24, UIColour(245, 235, 225));
			std::string more = (line + 1 < (int)lines.size()) ? "[E] Continue" : "[E] Close";
			ui.text(more, 1070, 662, 18, UIColour(220, 200, 185), UI::Right);
		}

		// All done: say how to leave, but let the player keep walking around
		if (tasks.allDone())
		{
			// Top right, clear of the task list
			ui.rect(UI::Width - 570, 20, 550, 84, UIColour(20, 12, 24, 0.65f));
			ui.text("All tasks complete!", UI::Width - 295, 28, 32, UIColour(150, 225, 120), UI::Centre, true);
			ui.text("Press Escape to quit, or keep exploring.", UI::Width - 295, 70, 22, UIColour(245, 235, 225), UI::Centre);
		}

		if (messageTime > 0.0f)
		{
			float alpha = messageTime < 0.5f ? messageTime * 2.0f : 1.0f;
			ui.text(message, UI::Width * 0.5f, 330, 24, UIColour(255, 240, 225, alpha), UI::Centre, true);
		}
	}
};
