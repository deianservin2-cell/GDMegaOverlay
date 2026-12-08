#include "PanicShield.h"
#include "ClickSim.h"
#include "ShowTrajectory.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>

using namespace geode::prelude;

namespace
{
	int usesThisAttempt = 0;
	int releaseLeft = 0; // pasos que faltan para soltar el salto de emergencia (0 = no hay ninguno en curso)

	bool enabled()
	{
		return Settings::get<bool>("level/panic_shield/enabled", false);
	}

	int triggerFrames()
	{
		return std::clamp(Settings::get<int>("level/panic_shield/trigger_frames", 2), 1, 10);
	}

	int maxUses()
	{
		return std::clamp(Settings::get<int>("level/panic_shield/max_uses", 1), 1, 20);
	}

	int holdFrames()
	{
		return std::clamp(Settings::get<int>("level/panic_shield/hold_frames", 1), 1, 10);
	}
}

int PanicShield::getUsesLeft()
{
	return std::max(0, maxUses() - usesThisAttempt);
}

class $modify(PanicShieldLayer, GJBaseGameLayer)
{
	void processCommands(float dt, bool isHalfTick, bool isLastTick)
	{
		auto pl = PlayLayer::get();

		if (!isHalfTick && pl && (GJBaseGameLayer*)pl == this && !ShowTrajectory::isSimulation)
		{
			// Soltar el salto de emergencia
			if (releaseLeft > 0 && --releaseLeft == 0)
			{
				ClickSim::injecting = true;
				GJBaseGameLayer::handleButton(false, 1, true);
				ClickSim::injecting = false;
			}
			else if (releaseLeft == 0 && enabled()
				&& usesThisAttempt < maxUses()
				&& m_player1 && !m_player1->m_isDead
				&& !ShowTrajectory::p1Down // "no tocaste nada"
				&& Macrobot::playerMode != Macrobot::PLAYBACK
				&& ShowTrajectory::player1 && ShowTrajectory::player2)
			{
				int spf = ClickSim::stepsPerFrame();
				int trigger = triggerFrames() * spf;

				// 1) Sin tocar nada, ¿te estrellas en los proximos 'trigger' pasos?
				ClickSim::Plan none;
				int death = ClickSim::simulate(this, true, none, trigger + 1);

				if (death >= 0 && death <= trigger)
				{
					// 2) ¿Saltar ahora te salva?
					int hold = holdFrames() * spf;

					ClickSim::Plan tap;
					tap.pressAt = 0;
					tap.releaseAt = hold;

					if (ClickSim::survives(this, true, tap, hold + ClickSim::DEFAULT_HORIZON))
					{
						usesThisAttempt++;
						releaseLeft = hold;

						ClickSim::injecting = true;
						GJBaseGameLayer::handleButton(true, 1, true);
						ClickSim::injecting = false;
					}
				}
			}
		}

		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
	}
};

class $modify(PanicShieldPlayLayer, PlayLayer)
{
	void resetLevel()
	{
		usesThisAttempt = 0;
		releaseLeft = 0;
		PlayLayer::resetLevel();
	}

	void onQuit()
	{
		usesThisAttempt = 0;
		releaseLeft = 0;
		PlayLayer::onQuit();
	}
};
