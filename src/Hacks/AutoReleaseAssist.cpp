#include "AutoReleaseAssist.h"
#include "ClickSim.h"
#include "ShowTrajectory.h"
#include "../GUI/GUI.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>

using namespace geode::prelude;

namespace
{
	// Soltada retenida, esperando a su primer frame seguro.
	struct PendingRelease
	{
		bool active = false;
		int stepsLeft = 0;
		bool player1 = true;
	};

	PendingRelease pending;

	bool enabled()
	{
		return Settings::get<bool>("special/auto_release/enabled", false);
	}

	int configuredFrames()
	{
		int frames = Settings::get<int>("special/auto_release/frames", 3);
		return std::clamp(frames, 1, ClickSim::getMaxFrames());
	}

	bool isFlyingMode(PlayerObject* p)
	{
		return p && (p->m_isShip || p->m_isBird || p->m_isDart); // nave, UFO, wave
	}

	// Soltar dentro de 'delaySteps' pasos (manteniendo apretado hasta entonces): ¿sobrevive?
	bool safeToRelease(GJBaseGameLayer* layer, bool player1, int delaySteps)
	{
		ClickSim::Plan plan;
		plan.startHeld = true;
		plan.releaseAt = delaySteps;
		return ClickSim::survives(layer, player1, plan, delaySteps + ClickSim::DEFAULT_HORIZON);
	}
}

class $modify(AutoReleaseLayer, GJBaseGameLayer)
{
	void handleButton(bool down, int button, bool player1)
	{
		auto pl = PlayLayer::get();

		bool intercept = !ClickSim::injecting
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
			// Si vuelves a pulsar mientras la soltada esta retenida, se cancela: el boton sigue apretado.
			if (pending.active && pending.player1 == player1)
				pending = PendingRelease();

			return GJBaseGameLayer::handleButton(down, button, player1);
		}

		// Soltar: solo se asiste en nave, UFO y wave.
		PlayerObject* base = player1 ? m_player1 : m_player2;
		if (!isFlyingMode(base) || pending.active)
			return GJBaseGameLayer::handleButton(down, button, player1);

		// Si soltar ahora es seguro, no se toca nada.
		if (safeToRelease(this, player1, 0))
			return GJBaseGameLayer::handleButton(down, button, player1);

		int spf = ClickSim::stepsPerFrame();
		int frames = configuredFrames();

		for (int f = 1; f <= frames; f++)
		{
			if (safeToRelease(this, player1, f * spf))
			{
				pending.active = true;
				pending.stepsLeft = f * spf;
				pending.player1 = player1;
				return; // se retiene la soltada
			}
		}

		// Ningun frame cercano salva: se suelta normal.
		GJBaseGameLayer::handleButton(down, button, player1);
	}

	void processCommands(float dt, bool isHalfTick, bool isLastTick)
	{
		if (pending.active && !isHalfTick)
		{
			if (--pending.stepsLeft <= 0)
			{
				bool p1 = pending.player1;
				pending = PendingRelease();

				ClickSim::injecting = true;
				GJBaseGameLayer::handleButton(false, 1, p1);
				ClickSim::injecting = false;
			}
		}

		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
	}
};

class $modify(AutoReleasePlayLayer, PlayLayer)
{
	void resetLevel()
	{
		pending = PendingRelease();
		PlayLayer::resetLevel();
	}

	void onQuit()
	{
		pending = PendingRelease();
		PlayLayer::onQuit();
	}
};

void AutoReleaseAssist::drawWindow()
{
	GUI::checkbox("Auto-Release Assist", "special/auto_release/enabled");
	GUI::tooltip("In Ship, UFO and Wave: if releasing the button on this exact frame would crash you, the release is held until the first safe frame.");

	int maxFrames = ClickSim::getMaxFrames();
	int frames = Settings::get<int>("special/auto_release/frames", 3);
	int clamped = std::clamp(frames, 1, maxFrames);

	if (clamped != frames)
		Mod::get()->setSavedValue<int>("special/auto_release/frames", clamped);

	GUI::inputInt("Assist Frames", "special/auto_release/frames", 3, 1, maxFrames);
	GUI::tooltip("How many frames the release can be held (1 to 60, never above your FPS).");

	GUI::marker("[INFO]",
				"When you release, the mod simulates what would happen. If releasing now is safe, nothing changes. "
				"If not, it keeps holding and releases on the first safe frame within range. "
				"If no frame in range is safe, you release normally.\n"
				"Current max: " + std::to_string(maxFrames) + " frames.");
}
