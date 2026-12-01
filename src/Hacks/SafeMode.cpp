#include "SafeMode.h"

#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJGameLevel.hpp>
#include <Geode/modify/GameStatsManager.hpp>

#include <Geode/Utils.hpp>
#include <Geode/platform/windows.hpp>

#include <Geode/Geode.hpp>

#include "../util.hpp"
#include "../Settings.hpp"

#include "Common.h"

using namespace geode::prelude;
using namespace SafeMode;

class $modify(EndLevelLayer)
{
	void customSetup()
	{
		EndLevelLayer::customSetup();

		if (
			!Settings::get<bool>("level/safe_mode/enabled") ||
			!Settings::get<bool>("level/safe_mode/endscreen_enabled")
			) return;

		auto layer = reinterpret_cast<CCLayer*>(this->getChildren()->objectAtIndex(0));
		CCLabelBMFont* endScreenMessageLabel = nullptr;
		TextArea* endScreenTextArea = nullptr;


		CCObject* object;
		for (auto object : CCArrayExt<CCObject*>(layer->getChildren()))
		{
			if (auto textArea = dynamic_cast<TextArea*>(object); textArea)
				endScreenTextArea = textArea;
			else if (
				auto messageLabel = dynamic_cast<CCLabelBMFont*>(object);
				messageLabel
			) {
				std::string labelText = messageLabel->getString();

				if (
					!labelText.starts_with("Attempts: ") && !labelText.starts_with("Jumps: ") &&
					!labelText.starts_with("Time: ") && !labelText.starts_with("Points: ")
					)
					endScreenMessageLabel = messageLabel;
			}
		}

		// TODO: Create a CCLabelBMFont if both of these are false

		if (endScreenTextArea)
			endScreenTextArea->setString("- Safe Mode -");

		if (endScreenMessageLabel)
			endScreenMessageLabel->setString("- Safe Mode -");
	}
};

void SafeMode::updateAuto()
{
	if (Settings::get<bool>("level/safe_mode/auto", false))
		Mod::get()->setSavedValue<bool>("level/safe_mode/enabled", Common::isCheating);

	updateState();
}

void SafeMode::updateState()
{
	for (auto& patch : patches)
	{
		if (!patch)
			continue;

		if (Settings::get<bool>("level/safe_mode/enabled"))
		{
			if (!patch->isEnabled())
				patch->enable();
		}
		else
		{
			if (patch->isEnabled())
				patch->disable();
		}
	}
}

static bool safeModeOn()
{
	return Settings::get<bool>("level/safe_mode/enabled", false);
}

// Safe Mode con hooks (sin parches de bytes): en vez de parchear PlayLayer, se bloquean
// las funciones que guardan progreso y se restauran los contadores del nivel al salir.
namespace
{
	struct LevelSnapshot
	{
		GJGameLevel* level = nullptr;
		int attempts = 0;
		int jumps = 0;
		int clicks = 0;
		int attemptTime = 0;
	};

	LevelSnapshot s_snapshot;
}

class $modify(SafeModePlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool dontCreateObjects)
	{
		if (level)
		{
			s_snapshot.level = level;
			s_snapshot.attempts = level->m_attempts.value();
			s_snapshot.jumps = level->m_jumps.value();
			s_snapshot.clicks = level->m_clicks.value();
			s_snapshot.attemptTime = level->m_attemptTime.value();
		}

		return PlayLayer::init(level, dontCreateObjects);
	}

	void onQuit()
	{
		// Se restauran intentos / saltos / clicks / tiempo de la sesion antes de que el juego guarde el nivel.
		if (safeModeOn() && m_level && m_level == s_snapshot.level)
		{
			m_level->m_attempts = s_snapshot.attempts;
			m_level->m_jumps = s_snapshot.jumps;
			m_level->m_clicks = s_snapshot.clicks;
			m_level->m_attemptTime = s_snapshot.attemptTime;
		}

		PlayLayer::onQuit();
	}
};

// Porcentajes (normal y practica) y completado del nivel
class $modify(SafeModeGameLevel, GJGameLevel)
{
	void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid)
	{
		if (safeModeOn() && PlayLayer::get())
			return;

		GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChkValid);
	}
};

// Estrellas, demonios, orbes/diamantes y monedas
class $modify(SafeModeStats, GameStatsManager)
{
	void completedLevel(GJGameLevel* level)
	{
		if (safeModeOn() && PlayLayer::get())
			return;

		GameStatsManager::completedLevel(level);
	}

	void completedDemonLevel(GJGameLevel* level)
	{
		if (safeModeOn() && PlayLayer::get())
			return;

		GameStatsManager::completedDemonLevel(level);
	}

	void completedStarLevel(GJGameLevel* level)
	{
		if (safeModeOn() && PlayLayer::get())
			return;

		GameStatsManager::completedStarLevel(level);
	}

	int awardCurrencyForLevel(GJGameLevel* level)
	{
		if (safeModeOn() && PlayLayer::get())
			return 0;

		return GameStatsManager::awardCurrencyForLevel(level);
	}

	void storeUserCoin(char const* key)
	{
		if (safeModeOn() && PlayLayer::get())
			return;

		GameStatsManager::storeUserCoin(key);
	}

	void storeSecretCoin(char const* key)
	{
		if (safeModeOn() && PlayLayer::get())
			return;

		GameStatsManager::storeSecretCoin(key);
	}
};

$execute
{
	log::info("SafeMode: activo mediante hooks (savePercentage, completedLevel, awardCurrencyForLevel, monedas)");
}
