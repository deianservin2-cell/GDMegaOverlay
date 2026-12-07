// Quinta tanda de hacks por hooks (GD 2.2091 x64, sin direcciones fijas).
// Cada uno lee el Setting "patch/<nombre>" que activa la casilla de la ventana.

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/CreatorLayer.hpp>
#include <Geode/modify/OptionsLayer.hpp>
#include <Geode/modify/GauntletSelectLayer.hpp>

#include <cstdlib>
#include <unordered_map>

using namespace geode::prelude;

static bool hackOn5(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// ---------------------------------------------------------------------------
// All Modes Platformer: en niveles plataforma, los portales de wave y swing tambien se activan.
// ---------------------------------------------------------------------------
class $modify(CH5GameLayer, GJBaseGameLayer)
{
	void collisionCheckObjects(PlayerObject* player, std::vector<GameObject*>* objects, int count, float dt)
	{
		GJBaseGameLayer::collisionCheckObjects(player, objects, count, dt);

		if (!m_isPlatformer || !player || !objects || !hackOn5("All Modes Platformer"))
			return;

		for (auto obj : *objects)
		{
			if (!obj || obj->m_isDecoration || obj->m_isDecoration2 || obj->m_shouldDeactivate)
				continue;

			if (obj->m_objectType != GameObjectType::WavePortal && obj->m_objectType != GameObjectType::SwingPortal)
				continue;

			auto effect = typeinfo_cast<EffectGameObject*>(obj);
			if (!effect)
				continue;

			bool intersects = false;

			if (obj->m_orientedBox && player->m_orientedBox)
				intersects = obj->m_orientedBox->overlaps(player->m_orientedBox);
			else
				intersects = player->getObjectRect().intersectsRect(obj->getObjectRect());

			if (!intersects || !this->canBeActivatedByPlayer(player, effect))
				continue;

			this->playerWillSwitchMode(player, obj);
			this->switchToFlyMode(player, obj, false, static_cast<int>(obj->m_objectType));
			obj->playShineEffect();
		}
	}
};

// ---------------------------------------------------------------------------
// Fast Show Complete: el texto de "Level Complete!" aparece al empezar la animacion final.
// Se llama a showCompleteText antes de tiempo y se ignora la llamada natural posterior.
// ---------------------------------------------------------------------------
class $modify(CH5PlayLayer, PlayLayer)
{
	struct Fields
	{
		bool shown = false;
	};

	void playEndAnimationToPos(CCPoint position)
	{
		PlayLayer::playEndAnimationToPos(position);

		if (hackOn5("Fast Show Complete"))
			this->showCompleteText();
	}

	void playPlatformerEndAnimationToPos(CCPoint position, bool instant)
	{
		PlayLayer::playPlatformerEndAnimationToPos(position, instant);

		if (hackOn5("Fast Show Complete"))
			this->showCompleteText();
	}

	void showCompleteText()
	{
		m_fields->shown = !m_fields->shown;

		if (hackOn5("Fast Show Complete") && !m_fields->shown)
			return;

		PlayLayer::showCompleteText();
	}
};

// ---------------------------------------------------------------------------
// Vaults, Treasure Room, Challenge y Demon Gauntlet.
// Mientras corre la funcion que abre cada sala, el juego ve las estadisticas / items que exige:
//  - StatKey 12 (UserCoins) >= 10     -> Guard Vault
//  - StatKey 13 (Diamonds)  >= 50     -> Keymaster Vault
//  - StatKey 21 (Keys)      >= 5      -> Treasure Room
//  - "todo desbloqueado" solo dentro de la llamada -> Challenge Bypass y Demon Gauntlet
// Fuera de esas llamadas las estadisticas son las reales (el progreso no se modifica).
// ---------------------------------------------------------------------------
static std::unordered_map<int, int> s_statFloors;
static bool s_allStats = false;
static bool s_allItems = false;

namespace
{
	struct BypassScope
	{
		BypassScope() = default;
		BypassScope(const BypassScope&) = delete;

		void floor(int key, int minimum) { s_statFloors[key] = minimum; }
		void everything() { s_allStats = true; s_allItems = true; }

		~BypassScope()
		{
			s_statFloors.clear();
			s_allStats = false;
			s_allItems = false;
		}
	};
}

class $modify(CH5Stats, GameStatsManager)
{
	int getStat(char const* key)
	{
		int value = GameStatsManager::getStat(key);

		if (s_allStats && value < 99999)
			return 99999;

		if (!s_statFloors.empty() && key)
		{
			auto it = s_statFloors.find(std::atoi(key));
			if (it != s_statFloors.end() && value < it->second)
				return it->second;
		}

		return value;
	}

	bool isItemUnlocked(UnlockType type, int id)
	{
		if (s_allItems && type == UnlockType::GJItem)
			return true;

		return GameStatsManager::isItemUnlocked(type, id);
	}
};

static void addVaultFloors(BypassScope& scope)
{
	if (hackOn5("Guard Vault"))
		scope.floor(12, 10);
	if (hackOn5("Keymaster Vault"))
		scope.floor(13, 50);
}

class $modify(CH5Creator, CreatorLayer)
{
	void onSecretVault(CCObject* sender)
	{
		BypassScope scope;
		addVaultFloors(scope);
		CreatorLayer::onSecretVault(sender);
	}

	void onTreasureRoom(CCObject* sender)
	{
		BypassScope scope;
		if (hackOn5("Treasure Room"))
			scope.floor(21, 5);
		CreatorLayer::onTreasureRoom(sender);
	}

	void onChallenge(CCObject* sender)
	{
		BypassScope scope;
		if (hackOn5("Challenge Bypass"))
			scope.everything();
		CreatorLayer::onChallenge(sender);
	}
};

class $modify(CH5Options, OptionsLayer)
{
	void onSecretVault(CCObject* sender)
	{
		BypassScope scope;
		addVaultFloors(scope);
		OptionsLayer::onSecretVault(sender);
	}
};

class $modify(CH5Gauntlet, GauntletSelectLayer)
{
	bool init(int unused)
	{
		BypassScope scope;
		if (hackOn5("Demon Gauntlet"))
			scope.everything();
		return GauntletSelectLayer::init(unused);
	}

	void setupGauntlets()
	{
		BypassScope scope;
		if (hackOn5("Demon Gauntlet"))
			scope.everything();
		GauntletSelectLayer::setupGauntlets();
	}

	void onPlay(CCObject* sender)
	{
		BypassScope scope;
		if (hackOn5("Demon Gauntlet"))
			scope.everything();
		GauntletSelectLayer::onPlay(sender);
	}
};
