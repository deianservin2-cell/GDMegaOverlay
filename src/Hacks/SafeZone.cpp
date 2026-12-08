#include "SafeZone.h"
#include "ClickSim.h"
#include "ShowTrajectory.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

using namespace geode::prelude;

namespace
{
	CCDrawNode* drawNode = nullptr;

	bool enabled()
	{
		return Settings::get<bool>("level/safe_zone/enabled", false);
	}

	// Verde si la accion de ahora (pulsar, o soltar si ya estas apretando) es segura; rojo si te mata.
	void drawFor(GJBaseGameLayer* layer, PlayerObject* p, bool player1, float size, float offset)
	{
		if (!p || p->m_isDead)
			return;

		bool held = player1 ? ShowTrajectory::p1Down : ShowTrajectory::p2Down;

		ClickSim::Plan plan;
		plan.startHeld = held;
		if (held)
			plan.releaseAt = 0;
		else
			plan.pressAt = 0;

		bool safe = ClickSim::survives(layer, player1, plan, ClickSim::DEFAULT_HORIZON);

		ccColor4F color = safe ? ccc4f(0.1f, 1.f, 0.25f, 1.f) : ccc4f(1.f, 0.12f, 0.12f, 1.f);
		CCPoint pos = {p->getPositionX(), p->getPositionY() + offset};

		drawNode->drawDot(pos, size, color);
	}
}

class $modify(SafeZonePlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool unk1)
	{
		drawNode = nullptr;
		bool res = PlayLayer::init(level, unk1);

		auto pl = PlayLayer::get();
		if (res && pl && pl->m_debugDrawNode && pl->m_debugDrawNode->getParent())
		{
			drawNode = CCDrawNode::create();
			drawNode->retain();
			pl->m_debugDrawNode->getParent()->addChild(drawNode);
			drawNode->setZOrder(pl->m_debugDrawNode->getZOrder() + 1);
		}

		return res;
	}

	void onQuit()
	{
		if (drawNode)
		{
			drawNode->removeFromParent();
			drawNode->release();
			drawNode = nullptr;
		}

		PlayLayer::onQuit();
	}
};

class $modify(SafeZoneLayer, GJBaseGameLayer)
{
	void update(float dt)
	{
		GJBaseGameLayer::update(dt);

		auto pl = PlayLayer::get();
		if (!drawNode || !pl || (GJBaseGameLayer*)pl != this || ShowTrajectory::isSimulation)
			return;

		drawNode->clear();

		if (!enabled() || Macrobot::playerMode == Macrobot::PLAYBACK)
			return;

		float size = Settings::get<float>("level/safe_zone/size", 6.f);
		float offset = Settings::get<float>("level/safe_zone/offset", 40.f);

		drawFor(this, m_player1, true, size, offset);

		if (m_gameState.m_isDualMode && m_player2)
			drawFor(this, m_player2, false, size, offset);
	}
};
