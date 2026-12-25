#include "imgui_internal.h"

#include <Geode/Geode.hpp>

using namespace geode::prelude;

#include "ConstData.h"
#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui-cocos.hpp>
#include <misc/cpp/imgui_stdlib.h>
#include "FsCompat.hpp"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>

#include "Common.h"
#include "DiscordRPCManager/DiscordRPCManager.h"
#include "GUI/GUI.h"
#include "Hacks/Labels.h"
#include "Hacks/StartposSwitcher.h"
#include "Hacks/SafeMode.h"
#include "Hacks/PhysicsBypass.h"
#include "Hacks/SmartClickAssist.h"
#include "Hacks/GhostReplay.h"
#include "Hacks/DeathHeatmap.h"
#include "Hacks/TimeRewind.h"
#include "Hacks/AutoReleaseAssist.h"
#include "Hacks/PanicShield.h"
#include "Hacks/FrameGaps.h"
#include "Hacks/GapScan.h"
#include "Hacks/MacroWindows.h"
#include "JsonPatches/JsonPatches.h"
#include "Macrobot/Clickpacks.h"
#include "Macrobot/Macrobot.h"
#include "Macrobot/Record.h"
#include "Settings.hpp"
#include "GUI/Blur.h"
#include "GUI/DirectoryCombo.h"

static void makeDir(const char* name)
{
	auto p = toFs(Mod::get()->getSaveDir() / name);
	if (!std::filesystem::exists(p))
		std::filesystem::create_directory(p);
}

template <class F>
static void initStep(const char* name, F&& fn)
{
	try
	{
		log::info("[init] {} ...", name);
		fn();
		log::info("[init] {} OK", name);
	}
	catch (const std::exception& e)
	{
		log::error("[init] {} FALLO: {}", name, e.what());
	}
	catch (...)
	{
		log::error("[init] {} FALLO (excepcion desconocida)", name);
	}
}

void init()
{
	initStep("crear carpetas", [] {
		makeDir("macros");
		makeDir("renders");
		makeDir("clickpacks");
		makeDir("styles");
		makeDir("fonts");
	});

	initStep("JsonPatches::init", [] { JsonPatches::init(); });
	initStep("DiscordRPCManager::init", [] { DiscordRPCManager::init(); });
	initStep("Macrobot::getMacros", [] { Macrobot::getMacros(); });
	initStep("Clickpacks::init", [] { Clickpacks::init(); });
	initStep("Common::updateCheating", [] { Common::updateCheating(); });

	GUI::setLateInit([] {
		Common::calculateFramerate();
		PhysicsBypass::calculateTickrate();
		Common::setPriority();
		Common::onAudioSpeedChange();
		Common::loadIcons();
		SafeMode::updateAuto();
	});
}

void initGUI()
{
	
	GUI::windows.clear();
	
	GUI::Window generalWindow("General", [] {
		float framerate = Settings::get<float>("general/fps/value", 60.f);
		if (GUI::inputFloat("##FPSValue", &framerate, 1.f, 100000.f))
			Mod::get()->setSavedValue<float>("general/fps/value", framerate);

		if (GUI::shouldRender())
		{
			if (ImGui::IsItemDeactivatedAfterEdit())
				Common::calculateFramerate();

			GUI::sameLine();
		}

		if (GUI::checkbox("Framerate", "general/fps/enabled"))
			Common::calculateFramerate();

		if (Macrobot::playerMode == Macrobot::RECORDING || Macrobot::playerMode == Macrobot::PLAYBACK)
			ImGui::BeginDisabled();

		float tps = Settings::get<float>("general/tps/value", 240.f);
		if (GUI::inputFloat("##TPSValue", &tps, 1.f, 100000.f))
			Mod::get()->setSavedValue<float>("general/tps/value", tps);

		if (GUI::shouldRender())
		{
			if (ImGui::IsItemDeactivatedAfterEdit())
				PhysicsBypass::calculateTickrate();

			GUI::sameLine();
		}

		if (GUI::checkbox("Physics Bypass", "general/tps/enabled"))
			PhysicsBypass::calculateTickrate();

		if (Macrobot::playerMode == Macrobot::RECORDING || Macrobot::playerMode == Macrobot::PLAYBACK)
			ImGui::EndDisabled();

		float speedhack = Settings::get<float>("general/speedhack/value", 1.f);
		if (GUI::inputFloat("##SpeedhackValue", &speedhack, 0.0000001f, 1000.f))
		{
			if (speedhack > 0)
				Mod::get()->setSavedValue<float>("general/speedhack/value", speedhack);
		}

		GUI::sameLine();
		if (GUI::checkbox("Speedhack", "general/speedhack/enabled"))
			Common::onAudioSpeedChange();

		float pitch = Settings::get<float>("general/music/pitch/value", 1.f);
		if (GUI::inputFloat("##PitchShiftValue", &pitch, 0.5f, 2.f))
			Mod::get()->setSavedValue<float>("general/music/pitch/value", pitch);

		if (GUI::shouldRender())
		{
			if (ImGui::IsItemDeactivatedAfterEdit())
				Common::onAudioPitchChange();

			GUI::sameLine();
		}
		if (GUI::checkbox("Pitch Shift", "general/music/pitch/enabled"))
			Common::onAudioPitchChange();

		GUI::tooltip("Changes the pitch of the game audio without changing the length");

		float music_speed = Settings::get<float>("general/music/speed/value", 1.f);
		if (GUI::inputFloat("##MusicSpeedValue", &music_speed))
			Mod::get()->setSavedValue<float>("general/music/speed/value", music_speed);

		if (GUI::shouldRender())
		{
			if (ImGui::IsItemDeactivatedAfterEdit())
				Common::onAudioSpeedChange();

			GUI::sameLine();
		}

		if (Settings::get<bool>("general/tie_to_game_speed/music/enabled"))
		{
			Mod::get()->setSavedValue<bool>("general/music/speed/enabled", false);

			ImGui::BeginDisabled();
			GUI::checkbox("Music Speed", "general/music/speed/enabled");
			ImGui::EndDisabled();
		}
		else
		{
			if (GUI::checkbox("Music Speed", "general/music/speed/enabled"))
				Common::onAudioSpeedChange();
		}

		if (GUI::checkbox("Tie Music To Game Speed", "general/tie_to_game_speed/music/enabled"))
			Common::onAudioSpeedChange();

		GUI::tooltip("Makes game music adapt based on speedhack");

		int priority = Settings::get<int>("general/priority", 2);
		if (GUI::combo("Thread Priority", &priority, priorities, 5))
		{
			Mod::get()->setSavedValue<int>("general/priority", priority);
			Common::setPriority();
		}

		GUI::tooltip("Changes the priority of the game over other processes.");
	});
	generalWindow.position = {50, 50};
	generalWindow.size.y = 250;
	GUI::addWindow(generalWindow);

	GUI::Window bypassWindow("Bypass", [] { JsonPatches::drawFromPatches(JsonPatches::bypass); });
	bypassWindow.position = {1050, 50};
	bypassWindow.size.y = 180;
	GUI::addWindow(bypassWindow);

	GUI::Window creatorWindow("Creator", [] { JsonPatches::drawFromPatches(JsonPatches::creator); });
	creatorWindow.position = {1300, 50};
	creatorWindow.size.y = 200;
	GUI::addWindow(creatorWindow);

	GUI::Window globalWindow("Global", [] {
		if (GUI::checkbox("Discord RPC", "general/discordrpc/enabled"))
			DiscordRPCManager::updateState();

		GUI::arrowButton("Discord Rich Presence Settings");
		GUI::modalPopup(
			"Discord Rich Presence Settings",
			[] {
				GUI::checkbox("Incognito Mode", "general/discordrpc/incognito");
			},
			ImGuiWindowFlags_AlwaysAutoResize
		);


		JsonPatches::drawFromPatches(JsonPatches::global);
	});
	globalWindow.position = {300, 50};
	globalWindow.size.y = 230;
	GUI::addWindow(globalWindow);

	GUI::Window levelWindow("Level", [] {
		GUI::checkbox("Startpos Switcher", "level/startpos_switcher");

		GUI::arrowButton("Startpos Switcher Settings");
		GUI::modalPopup(
			"Startpos Switcher Settings",
			[] {
				int key = Settings::get<int>("level/startpos_switcher/left", ImGuiKey_LeftArrow);
				if (GUI::hotkey("Switch Left", &key))
					Mod::get()->setSavedValue<int>("level/startpos_switcher/left", key);

				key = Settings::get<int>("level/startpos_switcher/right", ImGuiKey_RightArrow);
				if (GUI::hotkey("Switch Right", &key))
					Mod::get()->setSavedValue<int>("level/startpos_switcher/right", key);
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Smart Startpos", "level/smart_startpos");
		
		GUI::checkbox("Show Hitboxes", "level/show_hitbox/enabled");
		GUI::arrowButton("Show Hitboxes Settings");
		GUI::modalPopup(
			"Show Hitboxes Settings",
			[] {
				float borderSize = Settings::get<float>("level/show_hitbox/size", 0.25f);
				int borderAlpha = Settings::get<int>("level/show_hitbox/border_alpha", 255);
				int fillAlpha = Settings::get<int>("level/show_hitbox/fill_alpha", 50);

				int maxQueue = Settings::get<int>("level/show_hitbox/max_queue", 240);

				GUI::checkbox("Show Trail", "level/show_hitbox/queue_enabled");
				GUI::checkbox("Only On Death", "level/show_hitbox/on_death");

				if (GUI::inputFloat("Border Size", &borderSize, 0.f, 3.f))
					Mod::get()->setSavedValue<float>("level/show_hitbox/size", borderSize);

				if (GUI::inputInt("Border Opacity", &borderAlpha, 1, 255))
					Mod::get()->setSavedValue<int>("level/show_hitbox/border_alpha", borderAlpha);

				if (GUI::inputInt("Fill Opacity", &fillAlpha, 1, 255))
					Mod::get()->setSavedValue<int>("level/show_hitbox/fill_alpha", fillAlpha);

				if (GUI::inputInt("Max Queue Length", &maxQueue, 1, 99999999))
					Mod::get()->setSavedValue<int>("level/show_hitbox/max_queue", maxQueue);
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Auto Deafen", "level/auto_deafen/enabled");

		GUI::tooltip("Deafens you on discord whenever you get to a certain percent.\nTo use auto deafen, set a mute keybind in discord with ALT + the key you want to use");

		GUI::arrowButton("Auto Deafen Settings");
		GUI::modalPopup(
			"Auto Deafen Settings",
			[] {
				int key = Settings::get<int>("level/auto_deafen/mute_key", ImGuiKey_None);
				if (GUI::hotkey("Mute Key", &key))
					Mod::get()->setSavedValue<int>("level/auto_deafen/mute_key", key);

				float percent = Settings::get<float>("level/auto_deafen/percent", 50.f);

				if (GUI::inputFloat("Mute %", &percent))
					Mod::get()->setSavedValue<float>("level/auto_deafen/percent", percent);
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Replay Last Checkpoint", "level/replay_checkpoint");
		GUI::tooltip("Respawns you at the last checkpoint when you restart after completing the level.");

		GUI::checkbox("Auto Safe Mode", "level/safe_mode/auto");
		GUI::tooltip("Automatically toggles safe mode when you are cheating.");

		if (GUI::checkbox("Safe Mode", "level/safe_mode/enabled"))
			SafeMode::updateState();
		GUI::checkbox("Safe Mode Endscreen", "level/safe_mode/endscreen_enabled", true);
		GUI::tooltip("Shows a label on the endscreen when safe mode is active.");

		GUI::checkbox("Endscreen Info", "level/endlevellayerinfo/enabled", true);
		GUI::tooltip("Shows run info such as accuracy and deaths on the endscreen.");

		GUI::checkbox("Hide Pause Button", "general/hide_pause/button");
		GUI::checkbox("Hide Pause Menu", "general/hide_pause/menu");

		GUI::checkbox("Instant Complete", "level/instant_complete");
		GUI::tooltip("Completes any level when you play it.\nUsing Instant Complete can and will ban you from the leaderboards! Use with caution.");

		GUI::checkbox("Layout Mode", "level/layout_mode");
		GUI::tooltip("Removes any decoration or non gameplay related trigger from the level.");

		GUI::checkbox("Hitbox Multiplier", "level/hitbox_multiplier");
		GUI::tooltip("Changes the hitbox size of slopes, hazards, and players.");

		GUI::arrowButton("Hitbox Multiplier Settings");
		GUI::modalPopup(
			"Hitbox Multiplier Settings",
			[] {
				float scaleSlopes[2] = {
					Settings::get<float>("level/hitbox_multiplier/scale_slopes/x", 1.f),
					Settings::get<float>("level/hitbox_multiplier/scale_slopes/y", 1.f)
				};
				float scaleHazards[2] = {
					Settings::get<float>("level/hitbox_multiplier/scale_hazards/x", 1.f),
					Settings::get<float>("level/hitbox_multiplier/scale_hazards/y", 1.f)
				};
				float scalePlayer[2] = {
					Settings::get<float>("level/hitbox_multiplier/scale_player/x", 1.f),
					Settings::get<float>("level/hitbox_multiplier/scale_player/y", 1.f)
				};

				if (GUI::inputFloat2("Slope Scale", scaleSlopes, 0.1f, 4.f, 0.1f, 4.f))
				{
					Mod::get()->setSavedValue<float>("level/hitbox_multiplier/scale_slopes/x", scaleSlopes[0]);
					Mod::get()->setSavedValue<float>("level/hitbox_multiplier/scale_slopes/y", scaleSlopes[1]);
				}

				if (GUI::inputFloat2("Hazard Scale", scaleHazards, 0.1f, 4.f, 0.1f, 4.f))
				{
					Mod::get()->setSavedValue<float>("level/hitbox_multiplier/scale_hazards/x", scaleHazards[0]);
					Mod::get()->setSavedValue<float>("level/hitbox_multiplier/scale_hazards/y", scaleHazards[1]);
				}

				if (GUI::inputFloat2("Player Scale", scalePlayer, 0.1f, 4.f, 0.1f, 4.f))
				{
					Mod::get()->setSavedValue<float>("level/hitbox_multiplier/scale_player/x", scalePlayer[0]);
					Mod::get()->setSavedValue<float>("level/hitbox_multiplier/scale_player/y", scalePlayer[1]);
				}
			});

		GUI::checkbox("Ghost Replay", "level/ghost_replay");
		GUI::tooltip("Records your best attempt on each level and draws a semi-transparent ghost running next to you in the next attempts.\nNot recorded in practice mode, from a startpos, or while playing a macro.");

		if (GhostReplay::hasGhost())
		{
			GUI::marker("[GHOST]", "Best saved run: " + std::to_string((int)GhostReplay::getBestPercent()) + "%");
			if (GUI::button("Reset Ghost"))
				GhostReplay::clearCurrent();
		}

		GUI::checkbox("Death Heatmap", "level/death_heatmap");
		GUI::tooltip("Draws red/bright dots where you died the most in this level, so you can see the hardest part at a glance.\nPractice mode deaths are not counted.");

		if (DeathHeatmap::getTotalDeaths() > 0)
		{
			std::string info = std::to_string(DeathHeatmap::getTotalDeaths()) + " deaths saved";
			if (DeathHeatmap::getHardestPercent() >= 0.f)
				info += ". Hardest spot: ~" + std::to_string((int)DeathHeatmap::getHardestPercent()) + "%";
			GUI::marker("[HEATMAP]", info);

			if (GUI::button("Reset Heatmap"))
				DeathHeatmap::clearCurrent();
		}

		GUI::checkbox("Time Rewind", "level/time_rewind/enabled");
		GUI::tooltip("Hold the key (default H) to rewind time without restarting the level or using checkpoints.\nNot available while recording or playing a macro, or while dead.");

		GUI::arrowButton("Time Rewind Settings");
		GUI::modalPopup(
			"Time Rewind Settings",
			[] {
				int key = Settings::get<int>("level/time_rewind/key", ImGuiKey_H);
				if (GUI::hotkey("Rewind Key", &key))
					Mod::get()->setSavedValue<int>("level/time_rewind/key", key);

				GUI::inputInt("Max Seconds", "level/time_rewind/seconds", 15, 1, 120);
				GUI::tooltip("How many seconds back you can rewind.");

				GUI::inputFloat("Rewind Speed", "level/time_rewind/speed", 1.f, 0.1f, 8.f);
				GUI::tooltip("1 = real time backwards. Lower is slower.");

				GUI::inputInt("Snapshots/Second", "level/time_rewind/snaps_per_second", 30, 5, 120);
				GUI::tooltip("Higher = smoother rewind but more memory and CPU.");

				GUI::marker("[INFO]", "Saved now: " + std::to_string((int)TimeRewind::getBufferedSeconds()) + " s");
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Safe Zone", "level/safe_zone/enabled");
		GUI::tooltip("Shows a dot over your icon: green when clicking (or releasing, if you are holding) is 100% safe on this exact frame, red when it would kill you.");

		GUI::arrowButton("Safe Zone Settings");
		GUI::modalPopup(
			"Safe Zone Settings",
			[] {
				GUI::inputFloat("Dot Size", "level/safe_zone/size", 6.f, 1.f, 30.f);
				GUI::inputFloat("Dot Height", "level/safe_zone/offset", 40.f, -100.f, 200.f);
				GUI::tooltip("Distance of the dot above your icon.");
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Panic Shield", "level/panic_shield/enabled");
		GUI::tooltip("If you did not touch anything and you are about to crash, but jumping right now would save you, it does an emergency jump for you (limited uses per attempt).");

		GUI::arrowButton("Panic Shield Settings");
		GUI::modalPopup(
			"Panic Shield Settings",
			[] {
				GUI::inputInt("Trigger Frames", "level/panic_shield/trigger_frames", 2, 1, 10);
				GUI::tooltip("Acts when the crash is this many frames away or less.");

				GUI::inputInt("Max Uses / Attempt", "level/panic_shield/max_uses", 1, 1, 20);
				GUI::tooltip("How many emergency jumps you get per attempt. Resets when the level restarts.");

				GUI::inputInt("Hold Frames", "level/panic_shield/hold_frames", 1, 1, 10);
				GUI::tooltip("How many frames the emergency click is held before releasing.");

				GUI::marker("[INFO]", "Uses left this attempt: " + std::to_string(PanicShield::getUsesLeft()));
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		JsonPatches::drawFromPatches(JsonPatches::level);
	});
	levelWindow.position = {550, 50};
	levelWindow.size.y = 180;
	GUI::addWindow(levelWindow);

	GUI::Window menuSettings("Menu Settings", [] {
		int snap = Settings::get<int>("menu/window/snap", 10);
		int snapSize = Settings::get<int>("menu/window/size_snap", 10);
		float transitionDuration = Settings::get<float>("menu/transition_duration", 0.35f);
		float windowOpacity = Settings::get<float>("menu/window/opacity", 0.98f);

		if (GUI::dragInt("Window Snap", &snap, 0))
			Mod::get()->setSavedValue<int>("menu/window/snap", snap);

		GUI::tooltip("Makes window position snap to a grid");

		if (GUI::dragInt("Size Snap", &snapSize, 0))
			Mod::get()->setSavedValue<int>("menu/window/size_snap", snapSize);

		GUI::tooltip("Makes window size snap to a grid");

		if (GUI::dragFloat("Transition Duration", &transitionDuration, 0))
			Mod::get()->setSavedValue<float>("menu/transition_duration", transitionDuration);

		GUI::tooltip("Duration of the window transition animation");

		if (GUI::inputFloat("Window Opacity", &windowOpacity, 0.f, 1.f))
			Mod::get()->setSavedValue<float>("menu/window/opacity", windowOpacity);

		GUI::tooltip("Opacity of the window background");

		GUI::inputFloat("UI Scale", "menu/ui_scale", 1.f, 0.1f, 2.f);
		GUI::tooltip("Changes how big the menu will appear");

		GUI::checkbox("Title Gradient", "menu/title_gradient/enabled", true);
		GUI::tooltip("Makes the titlebar color a gradient instead of a solid color");

		GUI::checkbox("Rainbow Menu", "menu/window/rainbow/enabled");
		GUI::tooltip("Makes the titlebar color cycle over time");

		GUI::arrowButton("Rainbow Menu Settings");
		GUI::modalPopup(
			"Rainbow Menu Settings",
			[] {
				float speed = Settings::get<float>("menu/window/rainbow/speed", .4f);
				if (GUI::inputFloat("Rainbow Speed", &speed, .1f, 2.f))
					Mod::get()->setSavedValue<float>("menu/window/rainbow/speed", speed);

				float brightness = Settings::get<float>("menu/window/rainbow/brightness", .8f);
				if (GUI::inputFloat("Rainbow Brightness", &brightness, .1f, 2.f))
					Mod::get()->setSavedValue<float>("menu/window/rainbow/brightness", brightness);
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		auto blurSettings = [] {
				GUI::inputFloat("Blur Darkness", "menu/blur/darkness", 1.f, 0.1f, 1.f);
				GUI::inputFloat("Blur Size", "menu/blur/size", 1.f, 0.1f, 10.f);
				GUI::inputInt("Blur Steps", "menu/blur/steps", 10, 5, 20);
			};

		GUI::checkbox("Window Shadow", "menu/box_shadow/enabled", true);
		GUI::tooltip("Makes windows cast a box shadow underneath itself.");

		GUI::arrowButton("Window Shadow Settings");
		GUI::modalPopup(
			"Window Shadow Settings",
			[] {
				GUI::inputFloat("Shadow Size", "menu/box_shadow/size", 24.f, 12.f, 100.f);
			},
			ImGuiWindowFlags_AlwaysAutoResize);

		if(GUI::checkbox("Blur Background", "menu/blur/enabled"))
			Blur::compileBlurShader();
		
		GUI::tooltip("Applies a blur effect to the window background.\nWARNING: this option is very performance heavy!");
		
		GUI::arrowButton("Blur Settings##0");
		GUI::modalPopup(
			"Blur Settings##0",
			blurSettings,
			ImGuiWindowFlags_AlwaysAutoResize);

		if(GUI::checkbox("Blur GD", "menu/blur/gd"))
			Blur::compileBlurShader();

		GUI::tooltip("Applies a blur effect to the game while the menu is open.\nWARNING: this option is very performance heavy!");

		GUI::arrowButton("Blur Settings##1");
		GUI::modalPopup(
			"Blur Settings##1",
			blurSettings,
			ImGuiWindowFlags_AlwaysAutoResize);

		float windowColor[3]{
			Settings::get<float>("menu/window/color/r", 1.f),
			Settings::get<float>("menu/window/color/g", .0f),
			Settings::get<float>("menu/window/color/b", .0f)
		};


		if (GUI::colorEdit("Window Color", windowColor))
		{
			Mod::get()->setSavedValue<float>("menu/window/color/r", windowColor[0]);
			Mod::get()->setSavedValue<float>("menu/window/color/g", windowColor[1]);
			Mod::get()->setSavedValue<float>("menu/window/color/b", windowColor[2]);
		}

		GUI::tooltip("Changes the color of the window titlebar");

		int togglekey = Settings::get<int>("menu/togglekey", ImGuiKey_Tab);
		if (GUI::hotkey("Toggle Menu", &togglekey))
			Mod::get()->setSavedValue<int>("menu/togglekey", togglekey);

		if(GUI::styleCombo.draw())
		{
			GUI::loadStyle(GUI::styleCombo.getSelectedFilePath());
			GUI::setFont(GUI::fontCombo.getSelectedFilePath());
		}

		if(GUI::fontCombo.draw())
			GUI::setFont(GUI::fontCombo.getSelectedFilePath());

		if(GUI::shouldRender())
			ImGui::InputText("Search", &GUI::searchBar);

		if (GUI::button("Open Resources Folder"))
			ShellExecute(0, NULL, string::wideToUtf8(toFs(Mod::get()->getResourcesDir()).wstring()).c_str(), NULL, NULL, SW_SHOW);
		if (GUI::button("Open Save Folder"))
			ShellExecute(0, NULL, string::wideToUtf8(toFs(Mod::get()->getSaveDir()).wstring()).c_str(), NULL, NULL, SW_SHOW);
		if (GUI::button("Reset Windows"))
			GUI::resetDefault();
		if(GUI::button("Show Style Editor"))
			GUI::windowReferences["Style Editor"]->enabled = true;
	});
	menuSettings.position = {1050, 250};
	menuSettings.size.y = 300;
	GUI::addWindow(menuSettings);

	GUI::Window playerWindow("Player", [] { 
		JsonPatches::drawFromPatches(JsonPatches::player);
		
		GUI::checkbox("Show Trajectory", "player/show_trajectory/enabled");

		GUI::arrowButton("Show Trajectory Settings");
		GUI::modalPopup(
			"Show Trajectory Settings",
			[]{
				GUI::checkbox("Performance Mode", "player/show_trajectory/performance_mode");
				GUI::tooltip("Increases performance at the cost of accuracy");
			}, ImGuiWindowFlags_AlwaysAutoResize);


		GUI::checkbox("Frame Gaps", "player/frame_gaps/enabled");
		GUI::tooltip("Shows the frame window of your next click/release and the safe corridor");

		GUI::arrowButton("Frame Gaps Settings");
		GUI::modalPopup(
			"Frame Gaps Settings",
			[]{
				static const char* modes[] = {"Filled Corridor", "Lines", "Borders Only", "Counter Only"};
				int mode = Settings::get<int>("player/frame_gaps/render_mode", 0);
				if (GUI::combo("Render Mode", &mode, modes, 4))
					Mod::get()->setSavedValue<int>("player/frame_gaps/render_mode", mode);

				GUI::inputInt("Max Window (ticks)", "player/frame_gaps/max_ticks", 12, 1, 30);
				GUI::tooltip("How many ticks to test. More = more CPU");
				GUI::inputInt("Lookahead (ticks)", "player/frame_gaps/horizon", 120, 10, 400);
				GUI::tooltip("How far ahead each click is simulated to confirm you survive");

				GUI::checkbox("Show Counter", "player/frame_gaps/show_counter", true);
				GUI::inputFloat("Counter Scale", "player/frame_gaps/counter_scale", 0.35f, 0.1f, 2.f);
				GUI::checkbox("Show Death Paths", "player/frame_gaps/show_unsafe", true);
				GUI::inputFloat("Line Width", "player/frame_gaps/line_width", 0.6f, 0.1f, 5.f);
				GUI::inputFloat("Corridor Opacity", "player/frame_gaps/fill_opacity", 0.18f, 0.f, 1.f);

				auto colorSetting = [](const char* label, const std::string& key, float r, float g, float b, float a) {
					float col[4]{
						Settings::get<float>(key + "/r", r),
						Settings::get<float>(key + "/g", g),
						Settings::get<float>(key + "/b", b),
						Settings::get<float>(key + "/a", a)
					};
					if (GUI::colorEdit(label, col, false, true))
					{
						Mod::get()->setSavedValue<float>(key + "/r", col[0]);
						Mod::get()->setSavedValue<float>(key + "/g", col[1]);
						Mod::get()->setSavedValue<float>(key + "/b", col[2]);
						Mod::get()->setSavedValue<float>(key + "/a", col[3]);
					}
				};
				colorSetting("Safe Color", "player/frame_gaps/safe_color", 0.f, 1.f, 0.6f, 0.9f);
				colorSetting("Death Color", "player/frame_gaps/death_color", 1.f, 0.1f, 0.3f, 0.35f);
			}, ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Accurate Gaps (Scan)", "player/gap_scan/show", true);
		GUI::tooltip("Full wave map: green = where you can go, red = death, blue = your path");

		GUI::arrowButton("Accurate Gaps Settings");
		GUI::modalPopup(
			"Accurate Gaps Settings",
			[]{
				ImGui::TextWrapped("Restart the level, pause at 0%% and press Scan. It simulates every possible player state across the whole level (all gamemodes).");
				if (!GapScan::scanning)
				{
					if (GUI::button("Scan Level"))
						GapScan::start();
					GUI::sameLine();
					if (GUI::button("Clear"))
						GapScan::clear();
				}
				else
				{
					ImGui::ProgressBar(GapScan::progress, {180, 0});
					if (GUI::button("Cancel"))
						GapScan::cancel();
				}

				ImGui::Text("Simulated: %llu states", (unsigned long long)GapScan::statesSimulated);
				ImGui::Text("Unique: %llu | Ticks: %d", (unsigned long long)GapScan::statesUnique, GapScan::ticksScanned);
				if (GapScan::hasScan)
					ImGui::Text("Time: %.1f s", GapScan::scanMs / 1000.0);
				if (!GapScan::lastError.empty())
					ImGui::TextColored({1.f, 0.3f, 0.3f, 1.f}, "%s", GapScan::lastError.c_str());

				GUI::inputInt("Max States per Tick", "player/gap_scan/max_states", 400, 16, 30000);
				GUI::tooltip("More = more accurate and slower. 400 over a 2-minute level is ~23 million simulated states");
				GUI::inputFloat("Resolution (units)", "player/gap_scan/resolution", 0.5f, 0.01f, 10.f);
				GUI::tooltip("Two states closer than this (same speed and gamemode) count as one");
				GUI::inputFloat("Budget per Frame (ms)", "player/gap_scan/budget_ms", 30.f, 1.f, 1000.f);
				GUI::tooltip("How many ms per frame are spent scanning. More = finishes faster but the game lags");
				GUI::inputInt("Max Ticks", "player/gap_scan/max_ticks", 100000, 100, 2000000);
				GUI::checkbox("Reset Level After Scan", "player/gap_scan/reset_after", true);
				GUI::inputFloat("View Behind", "player/gap_scan/view_behind", 300.f, 0.f, 3000.f);
				GUI::inputFloat("View Ahead", "player/gap_scan/view_ahead", 700.f, 0.f, 5000.f);

				auto colorSetting = [](const char* label, const std::string& key, float r, float g, float b, float a) {
					float col[4]{
						Settings::get<float>(key + "/r", r), Settings::get<float>(key + "/g", g),
						Settings::get<float>(key + "/b", b), Settings::get<float>(key + "/a", a)};
					if (GUI::colorEdit(label, col, false, true))
					{
						Mod::get()->setSavedValue<float>(key + "/r", col[0]);
						Mod::get()->setSavedValue<float>(key + "/g", col[1]);
						Mod::get()->setSavedValue<float>(key + "/b", col[2]);
						Mod::get()->setSavedValue<float>(key + "/a", col[3]);
					}
				};
				colorSetting("Corridor Color", "player/gap_scan/safe_color", 0.3f, 0.95f, 0.45f, 0.6f);
				colorSetting("Death Color##scan", "player/gap_scan/death_color", 0.9f, 0.15f, 0.15f, 0.45f);
			}, ImGuiWindowFlags_AlwaysAutoResize);

		GUI::checkbox("Custom Wave Trail", "player/trail/enabled");
		GUI::arrowButton("Wave Customization");
		GUI::modalPopup(
			"Wave Customization",
			[]{
				GUI::inputFloat("Wave Trail Size", "player/trail/size", 1.f, 0.f, 100.f);

				float trailColor[3]{
					Settings::get<float>("player/trail/color/r", 1.f),
					Settings::get<float>("player/trail/color/g", 1.0f),
					Settings::get<float>("player/trail/color/b", 1.0f)
				};

				GUI::checkbox("Wave Trail Color", "player/trail/color/enabled");

				if (GUI::colorEdit("Trail Color", trailColor))
				{
					Mod::get()->setSavedValue<float>("player/trail/color/r", trailColor[0]);
					Mod::get()->setSavedValue<float>("player/trail/color/g", trailColor[1]);
					Mod::get()->setSavedValue<float>("player/trail/color/b", trailColor[2]);
				}
			},
			ImGuiWindowFlags_AlwaysAutoResize);
	});
	playerWindow.position = {800, 50};
	playerWindow.size.y = 180;
	GUI::addWindow(playerWindow);

	GUI::Window frameCounter("Frame Window Counter", [] {
		GUI::checkbox("Enabled", "frame_counter/enabled");
		GUI::tooltip("In-game counter: how many ticks of margin each jump had (9-10, 7-8, 5-6, 4, 3, 2, 1)");
		GUI::checkbox("Show HUD", "frame_counter/show_hud", true);
		GUI::checkbox("Show Markers", "frame_counter/markers", true);
		GUI::tooltip("Ring + number where each click happened");
		GUI::checkbox("Count Releases", "frame_counter/count_releases", false);
		GUI::checkbox("Reset on Death", "frame_counter/reset_on_death", true);
		GUI::inputFloat("HUD Scale", "frame_counter/hud_scale", 0.6f, 0.1f, 3.f);
		GUI::inputInt("Max Window (ticks)", "player/frame_gaps/max_ticks", 12, 1, 30);
		GUI::tooltip("Clicks with a larger margin than this don't count (free inputs)");
		if (GUI::button("Reset Counter"))
			FrameGaps::resetCounter();
		ImGui::Text("Total: %d", FrameGaps::totalInputs);

		ImGui::Separator();
		ImGui::TextWrapped("Macro analysis (no lag):");
		if (GUI::button("Load .gdr2"))
			MacroWindows::openFileDialog();
		if (!MacroWindows::loadedInfo.empty())
			ImGui::TextWrapped("%s", MacroWindows::loadedInfo.c_str());

		ImGui::TextWrapped("Restart the level, pause at 0%% and press Analyze.");
		if (!MacroWindows::analyzing)
		{
			if (GUI::button("Analyze"))
				MacroWindows::start();
			GUI::sameLine();
			if (GUI::button("Clear##macro"))
				MacroWindows::clear();
		}
		else
		{
			ImGui::ProgressBar(MacroWindows::progress, {180, 0});
			if (GUI::button("Cancel##macro"))
				MacroWindows::cancel();
		}
		ImGui::Text("Simulations: %llu", (unsigned long long)MacroWindows::simulations);
		if (MacroWindows::hasResult)
		{
			int desync = 0;
			for (auto& r : MacroWindows::results) desync += r.desync;
			ImGui::Text("%d inputs | %.1f s", (int)MacroWindows::results.size(), MacroWindows::elapsedMs / 1000.0);
			if (desync)
				ImGui::TextColored({1.f, 0.6f, 0.2f, 1.f}, "%d inputs with desync", desync);
		}
		if (!MacroWindows::lastError.empty())
			ImGui::TextColored({1.f, 0.3f, 0.3f, 1.f}, "%s", MacroWindows::lastError.c_str());

		GUI::inputInt("Range (ticks)", "frame_counter/analyze_range", 12, 1, 60);
		GUI::tooltip("How many ticks back/forward each input is moved");
		GUI::inputInt("Sub-steps per Tick", "frame_counter/analyze_substeps", 80, 1, 1000);
		GUI::tooltip("80 sub-steps x 24 ticks = ~2000 simulations per input");
		GUI::inputInt("Lookahead (ticks)", "frame_counter/analyze_horizon", 120, 10, 5000);
		GUI::tooltip("How many ticks after each input are simulated to confirm you survive");
		GUI::inputFloat("Budget per Frame (ms)", "frame_counter/analyze_budget_ms", 30.f, 1.f, 1000.f);
	});
	frameCounter.position = {300, 350};
	frameCounter.size.y = 520;
	GUI::addWindow(frameCounter);

	GUI::Window variablesWindow("Variables", [] { JsonPatches::drawFromPatches(JsonPatches::variables); });
	// GUI::addWindow(variablesWindow);

	GUI::Window macrobot("Macrobot", Macrobot::drawWindow);
	macrobot.position = {50, 350};
	macrobot.size.y = 260;
	GUI::addWindow(macrobot);

	GUI::Window shortcuts("Shortcuts", GUI::Shortcut::drawWindow);
	shortcuts.position = {1550, 50};
	shortcuts.size.y = 400;
	GUI::addWindow(shortcuts);

	GUI::Window labels("Labels", Labels::drawWindow);
	labels.position = {1300, 300};
	labels.size.y = 180;
	GUI::addWindow(labels);

	GUI::Window recorder("Recorder", Record::drawWindow);
	recorder.position = {800, 280};
	recorder.size.y = 450;
	GUI::addWindow(recorder);

	GUI::Window smartClickAssist("Smart Click Assist", SmartClickAssist::drawWindow);
	smartClickAssist.position = {800, 750};
	smartClickAssist.size.y = 200;
	GUI::addWindow(smartClickAssist);

	GUI::Window specialWindow("Special", AutoReleaseAssist::drawWindow);
	specialWindow.position = {1100, 750};
	specialWindow.size.y = 200;
	GUI::addWindow(specialWindow);

	GUI::Window styleEditor("Style Editor", []{
		GUI::drawStyleEditor();
	});
	styleEditor.addFlag(ImGuiWindowFlags_MenuBar);
	styleEditor.minSize = {500, 500};
	styleEditor.maxSize = {1000, 1000};
	styleEditor.enabled = false;
	GUI::addWindow(styleEditor);
}

void render()
{
	GUI::draw();
	GUI::setStyle();
}

$on_mod(Loaded)
{
	Mod::get()->setLoggingEnabled(true);

	init();

	ImGuiCocos::get().setup([]{
		GUI::init();
		initGUI();
	}).draw([]{
		render();
	});
}
