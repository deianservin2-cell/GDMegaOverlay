// Cuarta tanda de hacks por hooks (GD 2.2091 x64, sin direcciones fijas).
// Cada uno lee el Setting "patch/<nombre>" que activa la casilla de la ventana.

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/AccountLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/LevelSearchLayer.hpp>

#include <string_view>

using namespace geode::prelude;

static bool hackOn4(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// Enable Low Volume: el volumen queda en el valor exacto del slider, sin saltar a 0 por debajo de 0.03.
// Se llama al original primero y luego se reescribe el volumen con el valor real.
class $modify(CH4Options, OptionsLayer)
{
	void musicSliderChanged(CCObject* sender)
	{
		OptionsLayer::musicSliderChanged(sender);

		auto thumb = typeinfo_cast<SliderThumb*>(sender);
		if (!thumb || !hackOn4("Enable Low Volume"))
			return;

		float value = thumb->getValue();
		FMODAudioEngine::get()->setBackgroundMusicVolume(value);
		GameManager::get()->m_bgVolume = value;
	}

	void sfxSliderChanged(CCObject* sender)
	{
		OptionsLayer::sfxSliderChanged(sender);

		auto thumb = typeinfo_cast<SliderThumb*>(sender);
		if (!thumb || !hackOn4("Enable Low Volume"))
			return;

		float value = thumb->getValue();
		FMODAudioEngine::get()->setEffectsVolume(value);
		GameManager::get()->m_sfxVolume = value;
	}
};

// Backup Stars Limit: durante onBackup, la estadistica de estrellas ("6") se reporta como minimo 10.
static bool s_backupBypass = false;

class $modify(CH4Account, AccountLayer)
{
	void onBackup(CCObject* sender)
	{
		s_backupBypass = hackOn4("Backup Stars Limit");
		AccountLayer::onBackup(sender);
		s_backupBypass = false;
	}
};

class $modify(CH4Stats, GameStatsManager)
{
	int getStat(char const* key)
	{
		int value = GameStatsManager::getStat(key);

		if (s_backupBypass && key && std::string_view(key) == "6" && value < 10)
			return 10;

		return value;
	}
};

// Transparent Search Menu: los fondos grises del buscador de niveles quedan invisibles.
// No se baja dentro de los botones (CCMenuItem) para no esconder sus fondos.
static void makeBackgroundsTransparent(CCNode* node)
{
	if (!node || typeinfo_cast<CCMenuItem*>(node))
		return;

	if (auto scale9 = typeinfo_cast<CCScale9Sprite*>(node))
	{
		scale9->setOpacity(0);
		return;
	}

	if (auto children = node->getChildren())
	{
		for (auto child : CCArrayExt<CCNode*>(children))
			makeBackgroundsTransparent(child);
	}
}

class $modify(CH4Search, LevelSearchLayer)
{
	bool init(int searchType)
	{
		if (!LevelSearchLayer::init(searchType))
			return false;

		if (hackOn4("Transparent Search Menu"))
			makeBackgroundsTransparent(this);

		return true;
	}
};
