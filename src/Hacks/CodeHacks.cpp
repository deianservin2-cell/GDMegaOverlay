// Hacks de res/hacks/player.json y level.json reimplementados con hooks de Geode
// (sin direcciones fijas, validos para GD 2.2091 x64).
// Cada hack lee el Setting "patch/<nombre>" que activa la casilla de la ventana.

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/ShaderLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameManager.hpp>
#include <Geode/modify/CCTextInputNode.hpp>
#include <Geode/modify/GameLevelManager.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/GameToolbox.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>

using namespace geode::prelude;

static bool hackOn(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// NoClip: se ejecuta lo mas cerca posible de la funcion original, para que Labels
// ("noclip dead") pueda apagar el setting temporalmente antes de llegar aqui.
class $modify(NoClipPlayLayer, PlayLayer)
{
	static void onModify(auto& self)
	{
		(void)self.setHookPriority("PlayLayer::destroyPlayer", geode::Priority::Last);
	}

	void destroyPlayer(PlayerObject* player, GameObject* object)
	{
		if (hackOn("NoClip"))
			return;

		PlayLayer::destroyPlayer(player, object);
	}
};

class $modify(CodeHacksPlayerObject, PlayerObject)
{
	void playDeathEffect()
	{
		if (hackOn("No Death Effect"))
			return;

		PlayerObject::playDeathEffect();
	}

	void playSpiderDashEffect(cocos2d::CCPoint from, cocos2d::CCPoint to)
	{
		if (hackOn("No Spider Dash"))
			return;

		PlayerObject::playSpiderDashEffect(from, to);
	}

	void toggleGhostEffect(GhostType type)
	{
		if (hackOn("No Ghost Trail"))
			type = GhostType::Disabled;

		PlayerObject::toggleGhostEffect(type);
	}

	void update(float dt)
	{
		PlayerObject::update(dt);

		if (m_robotFire && hackOn("No Robot Fire"))
			m_robotFire->setVisible(false);

		// Sin blending aditivo en las estelas
		ccBlendFunc solid{ GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA };

		if (hackOn("Solid Player Trail"))
		{
			if (m_regularTrail)
				m_regularTrail->setBlendFunc(solid);
			if (m_shipStreak)
				m_shipStreak->setBlendFunc(solid);
		}

		if (m_waveTrail && hackOn("Solid Wave Trail"))
			m_waveTrail->setBlendFunc(solid);

		// Ignora los triggers de ocultar al jugador
		if (m_isHidden && !m_isDead && hackOn("No Hide Trigger"))
		{
			m_isHidden = false;
			this->setVisible(true);
		}
	}

	void playCompleteEffect(bool noEffects, bool instant)
	{
		if (hackOn("No Ending Animation"))
		{
			noEffects = true;
			instant = true;
		}

		PlayerObject::playCompleteEffect(noEffects, instant);
	}
};

class $modify(CodeHacksShaderLayer, ShaderLayer)
{
	void visit()
	{
		if (hackOn("No Shaders"))
		{
			CCNode::visit();
			return;
		}

		ShaderLayer::visit();
	}
};

class $modify(CodeHacksGameLayer, GJBaseGameLayer)
{
	void updateZoom(float zoom, float duration, int easing, float rate, int uniqueID, int controlID)
	{
		if (hackOn("No Camera Zoom"))
			return;

		GJBaseGameLayer::updateZoom(zoom, duration, easing, rate, uniqueID, controlID);
	}

	void updateCameraOffsetX(float offsetX, float duration, int easingType, float easingRate, int uniqueID, int controlID)
	{
		if (hackOn("No Camera Move"))
			return;

		GJBaseGameLayer::updateCameraOffsetX(offsetX, duration, easingType, easingRate, uniqueID, controlID);
	}

	void updateCameraOffsetY(float offsetY, float duration, int easingType, float easingRate, int uniqueID, int controlID)
	{
		if (hackOn("No Camera Move"))
			return;

		GJBaseGameLayer::updateCameraOffsetY(offsetY, duration, easingType, easingRate, uniqueID, controlID);
	}

	void toggleFlipped(bool flip, bool noEffects)
	{
		if (hackOn("No Mirror Portal"))
			return;

		GJBaseGameLayer::toggleFlipped(flip, noEffects);
	}
};

class $modify(CodeHacksGameManager, GameManager)
{
	bool isIconUnlocked(int id, IconType type)
	{
		if (hackOn("Icon Bypass"))
			return true;

		return GameManager::isIconUnlocked(id, type);
	}

	bool isColorUnlocked(int id, UnlockType type)
	{
		if (hackOn("Icon Bypass"))
			return true;

		return GameManager::isColorUnlocked(id, type);
	}
};

class $modify(CodeHacksTextInput, CCTextInputNode)
{
	bool onTextFieldInsertText(cocos2d::CCTextFieldTTF* sender, char const* text, int len, cocos2d::enumKeyCodes key)
	{
		bool noFilter = hackOn("Character Filter");
		bool noLength = hackOn("Text Length");

		if (!noFilter && !noLength)
			return CCTextInputNode::onTextFieldInsertText(sender, text, len, key);

		// Se quitan los limites solo durante esta llamada y se restauran despues.
		std::string savedChars = m_allowedChars;
		int savedLength = m_maxLabelLength;

		if (noFilter)
			m_allowedChars.clear();
		if (noLength)
			m_maxLabelLength = 100000;

		bool res = CCTextInputNode::onTextFieldInsertText(sender, text, len, key);

		m_allowedChars = savedChars;
		m_maxLabelLength = savedLength;

		return res;
	}
};

// Permite pausar mientras corre la animacion de fin de nivel.
class $modify(CodeHacksPauseLayer, PlayLayer)
{
	void pauseGame(bool unfocused)
	{
		if (!hackOn("Pause During Complete") || !m_levelEndAnimationStarted)
		{
			PlayLayer::pauseGame(unfocused);
			return;
		}

		m_levelEndAnimationStarted = false;
		PlayLayer::pauseGame(unfocused);
		m_levelEndAnimationStarted = true;
	}
};

// Quita las esperas de comentarios / backup / sync / post.
class $modify(CodeHacksLevelManager, GameLevelManager)
{
	bool isTimeValid(char const* key, float length)
	{
		if (hackOn("Timeout Bypass"))
			return true;

		return GameLevelManager::isTimeValid(key, length);
	}

	int getTimeLeft(char const* key, float length)
	{
		if (hackOn("Timeout Bypass"))
			return 0;

		return GameLevelManager::getTimeLeft(key, length);
	}
};

// Las monedas aparecen como no recogidas (solo dentro de un nivel, para no tocar tu progreso en los menus).
class $modify(CodeHacksStatsManager, GameStatsManager)
{
	bool hasSecretCoin(char const* key)
	{
		if (PlayLayer::get() && hackOn("Always Show Coins"))
			return false;

		return GameStatsManager::hasSecretCoin(key);
	}

	bool hasUserCoin(char const* key)
	{
		if (PlayLayer::get() && hackOn("Always Show Coins"))
			return false;

		return GameStatsManager::hasUserCoin(key);
	}

	bool hasPendingUserCoin(char const* key)
	{
		if (PlayLayer::get() && hackOn("Always Show Coins"))
			return false;

		return GameStatsManager::hasPendingUserCoin(key);
	}
};

class $modify(CodeHacksToolbox, GameToolbox)
{
	static std::string intToShortString(int value, bool unk)
	{
		if (hackOn("No Short Numbers"))
			return std::to_string(value);

		return GameToolbox::intToShortString(value, unk);
	}
};

// Copy Hack: marca el nivel como copiable gratis (password 1) antes de mostrar la pantalla de info.
class $modify(CodeHacksLevelInfo, LevelInfoLayer)
{
	bool init(GJGameLevel* level, bool challenge)
	{
		if (level && hackOn("Copy Hack"))
			level->m_password = 1;

		return LevelInfoLayer::init(level, challenge);
	}
};
