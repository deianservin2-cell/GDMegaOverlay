#include "JsonPatches.h"
#include "../GUI/GUI.h"
#include "../util.hpp"
#include "../Settings.hpp"
#include "../FsCompat.hpp"
#include <fstream>
#include <set>
#include <imgui.h>

#include <Geode/Geode.hpp>

using namespace geode::prelude;

// Hacks de res/hacks/*.json que YA estan reimplementados con hooks de Geode (src/Hacks/CodeHacks.cpp).
// El resto se muestra desactivado: sus offsets de bytes son de GD 2.204 (32 bits) y no valen en 2.2091 x64.
static const std::set<std::string> kImplemented = {
	"NoClip",
	"No Death Effect",
	"No Spider Dash",
	"No Ghost Trail",
	"No Shaders",
	"No Camera Move",
	"No Camera Zoom",
	"No Mirror Portal",
	"No Robot Fire",
	"Icon Bypass",
	"Character Filter",
	"Text Length",
	"Timeout Bypass",
	"Always Show Coins",
	"No Short Numbers",
	"Solid Player Trail",
	"Solid Wave Trail",
	"No Ending Animation",
	"Pause During Complete",
	"Copy Hack",
	"No Hide Trigger",
	"Practice Music Sync",
	"Force Platformer",
	"Main Levels",
	"No (C) Mark",
	"Slider Limit",
	"Custom Object Bypass",
	"Fast Chest Open",
	"Level Edit",
	"No Respawn Blink",
	"No Portal Lightning",
	"No Object Pulse",
	"No Particles",
	"Smooth Editor Trail",
	"Enable Low Volume",
	"Backup Stars Limit",
	"Transparent Search Menu",
	"All Modes Platformer",
	"Fast Show Complete",
	"Guard Vault",
	"Treasure Room",
	"Keymaster Vault",
	"Challenge Bypass",
	"Demon Gauntlet",
	"Load Failed",
	"Checkpoint Limit Bypass",
	"Place Over",
};

void JsonPatches::init()
{
	auto load = [](JsonPatches::patch_group_type& group, const std::string& fileName)
	{
		auto path = toFs(Mod::get()->getResourcesDir() / fileName);
		std::ifstream file(path);
		if (!file)
		{
			log::error("JsonPatches: no se pudo abrir {}", fileName);
			return;
		}

		nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
		if (json.is_discarded() || !json.contains("mods") || !json["mods"].is_array())
		{
			log::error("JsonPatches: {} no tiene un formato valido", fileName);
			return;
		}

		for (const auto& mod : json["mods"])
		{
			if (!mod.contains("name"))
				continue;

			std::string name = mod["name"].get<std::string>();

			JPatch jpatch{};
			jpatch.description = mod.value("description", std::string{});
			jpatch.cheat = mod.value("cheat", false);
			jpatch.implemented = kImplemented.contains(name);
			// Sin parches de bytes: la logica vive en hooks que leen Settings "patch/<name>".
			group[name] = jpatch;
		}

		log::info("JsonPatches: {} cargado ({} hacks)", fileName, group.size());
	};

	load(JsonPatches::bypass, "bypass.json");
	load(JsonPatches::creator, "creator.json");
	load(JsonPatches::global, "global.json");
	load(JsonPatches::level, "level.json");
	load(JsonPatches::player, "player.json");

	// Hacks de bytes con patrones de 2.2091 (res/hacks/patterns.json); vacio por defecto
	loadPatternPatches();
}

void JsonPatches::togglePatch(JsonPatches::patch_group_type& patchGroup, const std::string& name)
{
	auto it = patchGroup.find(name);
	if (it == patchGroup.end())
		return;

	bool enabled = Settings::get<bool>("patch/" + name, false);

	for (const auto& patch : it->second.patches)
	{
		if (enabled && !patch->isEnabled())
			(void)patch->enable();
		else if (!enabled && patch->isEnabled())
			(void)patch->disable();
	}
}

void JsonPatches::togglePatch(JsonPatches::patch_group_type& patchGroup, const std::string& name, bool value)
{
	Mod::get()->setSavedValue<bool>("patch/" + name, value);

	togglePatch(patchGroup, name);
}

void JsonPatches::drawFromPatches(JsonPatches::patch_group_type& patchGroup)
{
	for (const auto& [name, jpatch] : patchGroup)
	{
		bool unavailable = !jpatch.implemented;

		if (unavailable)
			ImGui::BeginDisabled();

		if (GUI::checkbox(name, "patch/" + name, false))
			togglePatch(patchGroup, name);

		if (unavailable)
			ImGui::EndDisabled();

		GUI::tooltip(unavailable ? jpatch.description + "\n[No disponible todavia en 2.2091]" : jpatch.description);
	}
}
