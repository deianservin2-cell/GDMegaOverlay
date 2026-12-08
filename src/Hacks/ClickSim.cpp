#include "ClickSim.h"
#include "ShowTrajectory.h"
#include "../Common.h"
#include "../Settings.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace
{
	// Marca que se esta simulando (para que ShowTrajectory trate la muerte del jugador simulado)
	// y oculta siempre los jugadores de simulacion al salir.
	struct SimGuard
	{
		bool prev;

		SimGuard() : prev(ShowTrajectory::isSimulation) { ShowTrajectory::isSimulation = true; }

		~SimGuard()
		{
			ShowTrajectory::isSimulation = prev;
			if (ShowTrajectory::player1) ShowTrajectory::player1->setVisible(false);
			if (ShowTrajectory::player2) ShowTrajectory::player2->setVisible(false);
		}
	};

	int simulateOne(PlayLayer* pl, PlayerObject* sim, PlayerObject* base, const ClickSim::Plan& plan, int horizon)
	{
		if (!pl || !sim || !base)
			return -1;

		float dt = ShowTrajectory::frameDt;
		if (dt <= 0.f)
			dt = 1.f / Common::getTPS();

		sim->spawnFromPlayer(base, false);
		sim->setVisible(false);
		sim->m_gravityMod = base->m_gravityMod;

		if (base->m_isOnGround)
			sim->m_isOnGround = true;

		if (plan.startHeld)
			sim->pushButton(PlayerButton::Jump);

		ShowTrajectory::simulationDead = false;

		for (int i = 0; i < horizon; i++)
		{
			pl->checkCollisions(sim, dt, false);

			if (ShowTrajectory::simulationDead)
				return i;

			if (i == plan.pressAt)
				sim->pushButton(PlayerButton::Jump);

			if (i == plan.releaseAt)
				sim->releaseButton(PlayerButton::Jump);

			sim->update(dt);
			sim->updateSpecial(dt);
			sim->updateRotation(dt);
			sim->setVisible(false);
		}

		return ShowTrajectory::simulationDead ? horizon : -1;
	}
}

float ClickSim::getGameFPS()
{
	float fps = 60.f;

	if (Settings::get<bool>("general/fps/enabled"))
		fps = Settings::get<float>("general/fps/value", 60.f);
	else if (auto gm = GameManager::get())
		fps = gm->m_customFPSTarget;

	return fps < 1.f ? 60.f : fps;
}

int ClickSim::getMaxFrames()
{
	return std::clamp((int)std::floor(getGameFPS()), 1, 60);
}

int ClickSim::stepsPerFrame()
{
	return std::max(1, (int)std::lround(Common::getTPS() / getGameFPS()));
}

int ClickSim::simulate(GJBaseGameLayer* layer, bool player1, const Plan& plan, int horizon)
{
	auto pl = PlayLayer::get();
	if (!layer || !pl || (GJBaseGameLayer*)pl != layer || !ShowTrajectory::player1 || !ShowTrajectory::player2)
		return -1;

	PlayerObject* base = player1 ? layer->m_player1 : layer->m_player2;
	if (!base)
		return -1;

	SimGuard guard;

	int death = simulateOne(pl, ShowTrajectory::player1, base, plan, horizon);

	// En dual con un solo jugador, el clic afecta tambien al otro.
	if (layer->m_gameState.m_isDualMode && !layer->m_levelSettings->m_twoPlayerMode)
	{
		PlayerObject* other = player1 ? layer->m_player2 : layer->m_player1;
		if (other)
		{
			int d2 = simulateOne(pl, ShowTrajectory::player2, other, plan, horizon);
			if (d2 >= 0 && (death < 0 || d2 < death))
				death = d2;
		}
	}

	return death;
}
