#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>

// Player state saved as DATA (no new PlayerObjects).
// Creating PlayerObjects in the middle of the level breaks the level's batch nodes
// and the game crashes (CCSpriteBatchNode::swap). That's why the analyses only use
// the 2 simulated players that Show Trajectory already creates when entering the level,
// and save/restore states with this struct.
namespace SimPool
{
	struct State
	{
		cocos2d::CCPoint pos;
		double yVel = 0;
		double xVelPlat = 0;
		float rotation = 0;
		float rotSpeed = 0;
		float speed = 0.9f;
		float gravityMod = 1.f;
		bool onGround = false, onSlope = false, wasOnSlope = false;
		bool upsideDown = false, mini = false, holding = false;
		uint8_t mode = 0; // 0 cube 1 ship 2 ball 3 ufo 4 wave 5 robot 6 spider 7 swing
		GameObject* snapped = nullptr;
	};

	inline uint8_t modeOf(PlayerObject* p)
	{
		if (p->m_isShip) return 1;
		if (p->m_isBall) return 2;
		if (p->m_isBird) return 3;
		if (p->m_isDart) return 4;
		if (p->m_isRobot) return 5;
		if (p->m_isSpider) return 6;
		if (p->m_isSwing) return 7;
		return 0;
	}

	inline void setMode(PlayerObject* p, uint8_t mode)
	{
		uint8_t cur = modeOf(p);
		if (cur == mode)
			return;
		// turn off the current mode and turn on the new one, without effects
		switch (cur)
		{
			case 1: p->toggleFlyMode(false, true); break;
			case 2: p->toggleRollMode(false, true); break;
			case 3: p->toggleBirdMode(false, true); break;
			case 4: p->toggleDartMode(false, true); break;
			case 5: p->toggleRobotMode(false, true); break;
			case 6: p->toggleSpiderMode(false, true); break;
			case 7: p->toggleSwingMode(false, true); break;
			default: break;
		}
		switch (mode)
		{
			case 1: p->toggleFlyMode(true, true); break;
			case 2: p->toggleRollMode(true, true); break;
			case 3: p->toggleBirdMode(true, true); break;
			case 4: p->toggleDartMode(true, true); break;
			case 5: p->toggleRobotMode(true, true); break;
			case 6: p->toggleSpiderMode(true, true); break;
			case 7: p->toggleSwingMode(true, true); break;
			default: break;
		}
	}

	inline State capture(PlayerObject* p, bool holding)
	{
		State s;
		s.pos = p->m_position;
		s.yVel = p->m_yVelocity;
		s.xVelPlat = p->m_platformerXVelocity;
		s.rotation = p->getRotation();
		s.rotSpeed = p->m_rotationSpeed;
		s.speed = p->m_playerSpeed;
		s.gravityMod = p->m_gravityMod;
		s.onGround = p->m_isOnGround;
		s.onSlope = p->m_isOnSlope;
		s.wasOnSlope = p->m_wasOnSlope;
		s.upsideDown = p->m_isUpsideDown;
		s.mini = p->m_vehicleSize < 1.f;
		s.holding = holding;
		s.mode = modeOf(p);
		s.snapped = p->m_objectSnappedTo;
		return s;
	}

	inline void restore(PlayerObject* p, const State& s)
	{
		setMode(p, s.mode);
		if ((p->m_vehicleSize < 1.f) != s.mini)
			p->togglePlayerScale(s.mini, true);
		if (p->m_isUpsideDown != s.upsideDown)
			p->flipGravity(s.upsideDown, true);

		p->m_playerSpeed = s.speed;
		p->m_gravityMod = s.gravityMod;
		p->m_position = s.pos;
		p->setPosition(s.pos);
		p->m_yVelocity = s.yVel;
		p->m_platformerXVelocity = s.xVelPlat;
		p->setRotation(s.rotation);
		p->m_rotationSpeed = s.rotSpeed;
		p->m_isOnGround = s.onGround;
		p->m_isOnSlope = s.onSlope;
		p->m_wasOnSlope = s.wasOnSlope;
		p->m_objectSnappedTo = s.snapped;

		// holding state of the button
		if (s.holding)
			p->pushButton(PlayerButton::Jump);
		else
			p->releaseButton(PlayerButton::Jump);
		p->setVisible(false);
	}
}
