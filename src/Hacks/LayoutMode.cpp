#include "../Common.h"
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/ShaderLayer.hpp>

#include <Geode/modify/GameObject.hpp>

#include "Settings.hpp"

using namespace geode::prelude;

void hideObject(GameObject* obj)
{
	if ((obj->getParent() && !obj->isVisible()) || obj->m_objectID == 44 || obj->m_objectID == 749 || obj->m_objectID == 12 || obj->m_objectID == 38 ||
					 obj->m_objectID == 47 || obj->m_objectID == 111 || obj->m_objectID == 8 || obj->m_objectID == 13 ||
					 obj->m_objectID == 660 || obj->m_objectID == 745 || obj->m_objectID == 101 || obj->m_objectID == 99 ||
					 obj->m_objectID == 1331)
		return;

	auto pl = PlayLayer::get();
	if (!pl)
		return;

	switch(obj->m_objectType)
	{
		case GameObjectType::Decoration:
			obj->setVisible(false);
			break;
		case GameObjectType::Solid:
		case GameObjectType::Hazard:
		case GameObjectType::AnimatedHazard:
		case GameObjectType::Slope:
			obj->setOpacity(255);
			obj->setVisible(true);

			if (!obj->getParent())
				pl->m_objectLayer->addChild(obj);
			break;
		default:
			break;
	}
}

class $modify(PlayLayer)
{
	void postUpdate(float dt)
	{
		PlayLayer::postUpdate(dt);

		if (!Settings::get<bool>("level/layout_mode", false))
			return;

		if (this->m_background)
			this->m_background->setColor({40, 62, 255});

		if (this->m_groundLayer)
		{
			this->m_groundLayer->updateGround01Color({40, 62, 255});
			this->m_groundLayer->updateGround02Color({40, 62, 255});
		}

		if (this->m_groundLayer2)
		{
			this->m_groundLayer2->updateGround01Color({40, 62, 255});
			this->m_groundLayer2->updateGround02Color({40, 62, 255});
		}
	}
};

class $modify(ShaderLayer)
{
	void visit()
	{
		bool enabled = Settings::get<bool>("level/layout_mode", false);
		if (enabled)
		{
			CCNode::visit();
			return;
		}

		ShaderLayer::visit();
	}
};

class $modify(EffectGameObject)
{
	void triggerObject(GJBaseGameLayer* p0, int p1, std::vector<int> const* p2)
	{
		if (!Settings::get<bool>("level/layout_mode", false))
			return EffectGameObject::triggerObject(p0, p1, p2);

		int id = this->m_objectID;

		if (id == 899 || id == 1006 || id == 1007 || id == 105 || id == 29 || id == 56 || id == 915 || id == 30 || id == 58)
			return;

		EffectGameObject::triggerObject(p0, p1, p2);
	}
};

class $modify(GJBaseGameLayer)
{
	void lightningFlash(CCPoint p0, CCPoint p1, ccColor3B p2, float p3, float p4, int p5, bool p6, float p7)
	{
		if (Settings::get<bool>("level/layout_mode", false))
			return;

		GJBaseGameLayer::lightningFlash(p0, p1, p2, p3, p4, p5, p6, p7);
	}
};

$execute
{
	Common::sectionLoopFunctions.push_back({hideObject, "level/layout_mode"});
}
