// Sexta tanda de hacks por hooks (GD 2.2091 x64, sin direcciones fijas).

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

static bool hackOn6(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// Load Failed Bypass: la comprobacion de integridad de los niveles oficiales siempre da "valido".
class $modify(CH6LevelTools, LevelTools)
{
	static bool verifyLevelIntegrity(std::string levelString, int levelID)
	{
		if (hackOn6("Load Failed"))
			return true;

		return LevelTools::verifyLevelIntegrity(levelString, levelID);
	}
};

// Checkpoint Limit Bypass: cuando el juego intenta borrar el checkpoint MAS ANTIGUO (first = true)
// por pasarse del limite, se ignora. El boton de quitar el ultimo checkpoint (first = false) sigue igual.
class $modify(CH6PlayLayer, PlayLayer)
{
	void removeCheckpoint(bool first)
	{
		if (first && hackOn6("Checkpoint Limit Bypass"))
			return;

		PlayLayer::removeCheckpoint(first);
	}
};
