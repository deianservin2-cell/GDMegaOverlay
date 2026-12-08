#include "SmartClickAssist.h"
#include "ShowTrajectory.h"
#include "ClickSim.h"
#include "../Common.h"
#include "../GUI/GUI.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace
{
	constexpr int HARD_MAX_FRAMES = 60;   // tope absoluto de la ventana
	constexpr int SIM_HORIZON_STEPS = 60; // cuantos pasos de fisica hacia delante se comprueba que sobrevives

	// Clic retenido, esperando a su primer frame seguro.
	struct PendingClick
	{
		enum Phase { NONE, WAIT_PRESS, WAIT_RELEASE } phase = NONE;
		int stepsLeft = 0;
		bool player1 = true;
		bool releaseQueued = false;
	};

	PendingClick pending;
	bool injecting = false; // true mientras el mod reenvia el clic, para no interceptarlo otra vez

	void resetPending()
	{
		pending = PendingClick();
		injecting = false;
	}

	int stepsPerFrame()
	{
		float fps = SmartClickAssist::getGameFPS();
		float tps = Common::getTPS();
		return std::max(1, (int)std::lround(tps / fps));
	}

	bool enabled()
	{
		return Settings::get<bool>("assist/smart_click/enabled", false);
	}

	int configuredFrames()
	{
		int frames = Settings::get<int>("assist/smart_click/frames", 3);
		return std::clamp(frames, 1, std::max(1, SmartClickAssist::getMaxFrames()));
	}

	// Simula a un jugador: avanza delaySteps sin pulsar, pulsa salto, y sigue hasta el horizonte.
	// Devuelve true si no muere en ningun momento.
	bool survives(PlayerObject* sim, PlayerObject* base, int delaySteps)
	{
		auto pl = PlayLayer::get();
		if (!sim || !base || !pl)
			return false;

		// Hay que marcar la simulacion: si no, la muerte del jugador simulado llegaria al juego de verdad.
		struct SimFlag
		{
			bool prev;
			SimFlag() : prev(ShowTrajectory::isSimulation) { ShowTrajectory::isSimulation = true; }
			~SimFlag() { ShowTrajectory::isSimulation = prev; }
		} simFlag;

		float dt = ShowTrajectory::frameDt;
		if (dt <= 0.f)
			dt = 1.f / Common::getTPS();

		sim->spawnFromPlayer(base, false);
		sim->setVisible(false); // spawnFromPlayer lo vuelve visible, hay que ocultarlo despues
		sim->m_gravityMod = base->m_gravityMod;

		if (base->m_isOnGround)
			sim->m_isOnGround = true;

		ShowTrajectory::simulationDead = false;

		// Siempre se oculta al salir, muera o no en la simulacion.
		struct HideOnExit
		{
			PlayerObject* p;
			~HideOnExit() { p->setVisible(false); }
		} hideOnExit{sim};

		int total = delaySteps + SIM_HORIZON_STEPS;
		for (int i = 0; i < total; i++)
		{
			pl->checkCollisions(sim, dt, false);

			if (ShowTrajectory::simulationDead)
				return false;

			if (i == delaySteps)
				sim->pushButton(PlayerButton::Jump);

			sim->update(dt);
			sim->updateSpecial(dt);
			sim->updateRotation(dt);
			sim->setVisible(false);
		}

		return !ShowTrajectory::simulationDead;
	}

	// Comprueba que pulsar dentro de delaySteps pasos sea seguro para todos los jugadores a los que afecta el clic.
	bool safeToPress(GJBaseGameLayer* layer, bool player1, int delaySteps)
	{
		PlayerObject* base = player1 ? layer->m_player1 : layer->m_player2;
		if (!base)
			return true;

		bool ok = survives(ShowTrajectory::player1, base, delaySteps);

		// En dual con un solo jugador, el clic afecta tambien al otro.
		if (ok && layer->m_gameState.m_isDualMode && !layer->m_levelSettings->m_twoPlayerMode)
		{
			PlayerObject* other = player1 ? layer->m_player2 : layer->m_player1;
			if (other)
				ok = survives(ShowTrajectory::player2, other, delaySteps);
		}

		return ok;
	}
}

float SmartClickAssist::getGameFPS()
{
	float fps = 60.f;

	if (Settings::get<bool>("general/fps/enabled"))
		fps = Settings::get<float>("general/fps/value", 60.f);
	else if (auto gm = GameManager::get())
		fps = gm->m_customFPSTarget;

	return fps < 1.f ? 60.f : fps;
}

int SmartClickAssist::getMaxFrames()
{
	int fps = (int)std::floor(getGameFPS());
	return std::clamp(fps, 1, HARD_MAX_FRAMES);
}

class $modify(SCAGameLayer, GJBaseGameLayer)
{
	void handleButton(bool down, int button, bool player1)
	{
		auto pl = PlayLayer::get();

		bool intercept = !injecting
			&& !ClickSim::injecting
			&& enabled()
			&& button == 1
			&& pl && (GJBaseGameLayer*)pl == this
			&& !ShowTrajectory::isSimulation
			&& Macrobot::playerMode != Macrobot::PLAYBACK
			&& ShowTrajectory::player1 && ShowTrajectory::player2;

		if (!intercept)
			return GJBaseGameLayer::handleButton(down, button, player1);

		if (down)
		{
			// Ya hay un clic retenido: este se descarta.
			if (pending.phase != PendingClick::NONE)
				return;

			// Si pulsar ahora ya es seguro, no se toca nada.
			if (safeToPress(this, player1, 0))
				return GJBaseGameLayer::handleButton(down, button, player1);

			// Busca el primer frame (1..N) donde pulsar es seguro.
			int spf = stepsPerFrame();
			int frames = configuredFrames();

			ShowTrajectory::isSimulation = true;
			int found = -1;
			for (int f = 1; f <= frames; f++)
			{
				if (safeToPress(this, player1, f * spf))
				{
					found = f;
					break;
				}
			}
			ShowTrajectory::isSimulation = false;

			if (found < 0)
				return GJBaseGameLayer::handleButton(down, button, player1); // no hay salvacion: muere normal

			pending.phase = PendingClick::WAIT_PRESS;
			pending.stepsLeft = found * spf;
			pending.player1 = player1;
			pending.releaseQueued = false;
			return;
		}

		// Soltar mientras el clic esta retenido: se aplaza hasta despues de ejecutarlo.
		if (pending.phase != PendingClick::NONE && pending.player1 == player1)
		{
			pending.releaseQueued = true;
			return;
		}

		GJBaseGameLayer::handleButton(down, button, player1);
	}

	void processCommands(float dt, bool isHalfTick, bool isLastTick)
	{
		if (pending.phase != PendingClick::NONE && !isHalfTick)
		{
			if (pending.phase == PendingClick::WAIT_PRESS)
			{
				if (--pending.stepsLeft <= 0)
				{
					injecting = true;
					GJBaseGameLayer::handleButton(true, 1, pending.player1);
					injecting = false;

					if (pending.releaseQueued)
					{
						pending.phase = PendingClick::WAIT_RELEASE; // se suelta en el paso siguiente
					}
					else
					{
						pending = PendingClick();
					}
				}
			}
			else if (pending.phase == PendingClick::WAIT_RELEASE)
			{
				injecting = true;
				GJBaseGameLayer::handleButton(false, 1, pending.player1);
				injecting = false;
				pending = PendingClick();
			}
		}

		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
	}
};

class $modify(SCAPlayLayer, PlayLayer)
{
	void resetLevel()
	{
		resetPending();
		PlayLayer::resetLevel();
	}

	void onQuit()
	{
		resetPending();
		PlayLayer::onQuit();
	}
};

void SmartClickAssist::drawWindow()
{
	GUI::checkbox("Enabled", "assist/smart_click/enabled");
	GUI::tooltip("If you click a few frames too early and that would kill you, the click is held and fired on the first safe frame.");

	int maxFrames = getMaxFrames();
	int frames = Settings::get<int>("assist/smart_click/frames", 3);
	int clamped = std::clamp(frames, 1, maxFrames);

	if (clamped != frames)
		Mod::get()->setSavedValue<int>("assist/smart_click/frames", clamped);

	GUI::inputInt("Assist Frames", "assist/smart_click/frames", 3, 1, maxFrames);
	GUI::tooltip("How many frames ahead the assist can look for a safe click (1 to 60, never above your FPS).");

	GUI::marker("[INFO]",
				"When you press, the mod simulates what would happen. If pressing now is safe, nothing changes. "
				"If it would kill you, it looks up to N frames ahead and fires your click on the first safe one. "
				"If no frame in range is safe, you die as normal.\n"
				"The maximum is limited by your FPS (current max: " + std::to_string(maxFrames) + ").");
}
