// Segunda tanda de hacks por hooks (GD 2.2091 x64, sin direcciones fijas).
// Cada uno lee el Setting "patch/<nombre>" que activa la casilla de la ventana.

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>
#include <Geode/modify/ShareLevelLayer.hpp>
#include <Geode/modify/SliderTouchLogic.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/RewardUnlockLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

static bool hackOn2(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// Practice Music Sync: el item 17 de la tienda aparece como desbloqueado.
class $modify(CH2Stats, GameStatsManager)
{
	bool isItemUnlocked(UnlockType type, int id)
	{
		if (type == UnlockType::GJItem && id == 17 && hackOn2("Practice Music Sync"))
			return true;

		return GameStatsManager::isItemUnlocked(type, id);
	}
};

// Force Platformer: despues de crear el nivel, se activa el modo plataforma en los jugadores.
class $modify(CH2PlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool dontCreateObjects)
	{
		if (!PlayLayer::init(level, dontCreateObjects))
			return false;

		if (hackOn2("Force Platformer"))
		{
			if (m_player1)
				m_player1->togglePlatformerMode(true);
			if (m_player2)
				m_player2->togglePlatformerMode(true);
		}

		return true;
	}
};

// Main Levels: el nivel pide 0 monedas solo durante el onPlay.
class $modify(CH2LevelPage, LevelPage)
{
	void onPlay(CCObject* sender)
	{
		GJGameLevel* level = m_level;

		if (!level || !hackOn2("Main Levels"))
		{
			LevelPage::onPlay(sender);
			return;
		}

		int required = level->m_requiredCoins;
		level->m_requiredCoins = 0;
		LevelPage::onPlay(sender);
		level->m_requiredCoins = required;
	}
};

// Copy Hack: el nivel cuenta como copiable gratis (password 1) solo durante cada llamada.
// No (C) Mark: al clonar, el nivel no recuerda que es una copia (m_originalLevel = 0).
class $modify(CH2LevelInfo, LevelInfoLayer)
{
	bool init(GJGameLevel* level, bool challenge)
	{
		if (!level || !hackOn2("Copy Hack"))
			return LevelInfoLayer::init(level, challenge);

		auto password = level->m_password;
		level->m_password = 1;
		bool ret = LevelInfoLayer::init(level, challenge);
		level->m_password = password;
		return ret;
	}

	void levelDownloadFinished(GJGameLevel* level)
	{
		if (!level || !hackOn2("Copy Hack"))
		{
			LevelInfoLayer::levelDownloadFinished(level);
			return;
		}

		auto password = level->m_password;
		level->m_password = 1;
		LevelInfoLayer::levelDownloadFinished(level);
		level->m_password = password;
	}

	void tryCloneLevel(CCObject* sender)
	{
		GJGameLevel* level = m_level;

		if (!level || !hackOn2("Copy Hack"))
		{
			LevelInfoLayer::tryCloneLevel(sender);
			return;
		}

		auto password = level->m_password;
		level->m_password = 1;
		LevelInfoLayer::tryCloneLevel(sender);
		level->m_password = password;
	}

	void FLAlert_Clicked(FLAlertLayer* layer, bool btn2)
	{
		GJGameLevel* level = m_level;

		// tag 6 = confirmacion de clonar el nivel
		if (!level || !layer || layer->getTag() != 6 || !btn2 || !hackOn2("No (C) Mark"))
		{
			LevelInfoLayer::FLAlert_Clicked(layer, btn2);
			return;
		}

		auto original = level->m_originalLevel;
		level->m_originalLevel = 0;
		LevelInfoLayer::FLAlert_Clicked(layer, btn2);
		level->m_originalLevel = original;
	}
};

class $modify(CH2Share, ShareLevelLayer)
{
	void onShare(CCObject* sender)
	{
		GJGameLevel* level = m_level;

		if (!level || !hackOn2("No (C) Mark"))
		{
			ShareLevelLayer::onShare(sender);
			return;
		}

		auto original = level->m_originalLevel;
		level->m_originalLevel = 0;
		ShareLevelLayer::onShare(sender);
		level->m_originalLevel = original;
	}
};

// Slider Limit: el control sigue al dedo aunque salga del limite visible.
class $modify(CH2SliderTouch, SliderTouchLogic)
{
	void ccTouchMoved(CCTouch* touch, CCEvent* event)
	{
		if (!m_thumb || !m_slider || !hackOn2("Slider Limit"))
		{
			SliderTouchLogic::ccTouchMoved(touch, event);
			return;
		}

		CCPoint pos = this->convertToNodeSpace(touch->getLocation());

		if (m_thumb->m_vertical)
			m_thumb->setPositionY(pos.y);
		else
			m_thumb->setPositionX(pos.x);

		m_slider->updateBar();
		m_thumb->activate();
	}
};

// Custom Object Bypass: guarda el objeto personalizado sin el limite de 1000 objetos.
class $modify(CH2EditorUI, EditorUI)
{
	void onNewCustomItem(CCObject* sender)
	{
		if (!hackOn2("Custom Object Bypass"))
		{
			EditorUI::onNewCustomItem(sender);
			return;
		}

		CCArray* objects = m_selectedObjects;

		if (!objects || objects->count() == 0)
		{
			if (!m_selectedObject)
				return;

			objects = CCArray::create();
			objects->addObject(m_selectedObject);
		}

		GameManager::get()->addNewCustomObject(this->copyObjects(objects, false, false));
		m_selectedObjectIndex = 0;
		this->reloadCustomItems();
	}
};

// Fast Chest Open: el boton de cerrar aparece en cuanto se muestra la recompensa.
class $modify(CH2Reward, RewardUnlockLayer)
{
	bool showCollectReward(GJRewardItem* item)
	{
		bool ret = RewardUnlockLayer::showCollectReward(item);

		if (hackOn2("Fast Chest Open"))
			this->showCloseButton();

		return ret;
	}
};

// Level Edit: agrega un boton de editar al menu de pausa de cualquier nivel.
class $modify(CH2Pause, PauseLayer)
{
	void onEditHack(CCObject*)
	{
		this->goEdit();
	}

	void customSetup()
	{
		PauseLayer::customSetup();

		if (!hackOn2("Level Edit"))
			return;

		auto menu = this->getChildByIDRecursive("center-button-menu");
		if (!menu || this->getChildByIDRecursive("edit-button"))
			return;

		auto sprite = CCSprite::createWithSpriteFrameName("GJ_editBtn_001.png");
		if (!sprite)
			return;

		auto button = CCMenuItemSpriteExtra::create(sprite, this, menu_selector(CH2Pause::onEditHack));
		button->setID("edit-button");
		menu->addChild(button);
		menu->updateLayout();
	}
};
