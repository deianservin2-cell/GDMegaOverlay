#include "TimeRewind.h"
#include "ShowTrajectory.h"
#include "../Common.h"
#include "../ConstData.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>

#include <deque>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace
{
	// El checkpoint del juego restaura lo visual, pero no la posicion de fisica del jugador (m_position),
	// asi que se guarda aparte con el mismo metodo que usa el Macrobot.
	struct Snapshot
	{
		Ref<CheckpointObject> checkpoint;
		Macrobot::MPlayerCheckpoint p1;
		Macrobot::MPlayerCheckpoint p2;
	};

	std::deque<Snapshot> snapshots;

	bool holdingKey = false;
	bool rewinding = false;
	float accum = 0.f;
	int stepCounter = 0;

	bool enabled()
	{
		return Settings::get<bool>("level/time_rewind/enabled", false);
	}

	int snapsPerSecond()
	{
		return std::clamp(Settings::get<int>("level/time_rewind/snaps_per_second", 30), 5, 120);
	}

	int maxSnapshots()
	{
		int seconds = std::clamp(Settings::get<int>("level/time_rewind/seconds", 15), 1, 120);
		return seconds * snapsPerSecond();
	}

	float rewindSpeed()
	{
		return std::clamp(Settings::get<float>("level/time_rewind/speed", 1.f), 0.1f, 8.f);
	}

	void clearAll()
	{
		snapshots.clear();
		holdingKey = false;
		rewinding = false;
		accum = 0.f;
		stepCounter = 0;
	}

	// El rebobinado no se usa con macros (reproducir/grabar), porque rompe su sincronizacion.
	bool allowed(PlayLayer* pl)
	{
		return enabled() && pl && Macrobot::playerMode == Macrobot::DISABLED && pl->m_player1 && !pl->m_player1->m_isDead;
	}
}

bool TimeRewind::isRewinding()
{
	return rewinding;
}

float TimeRewind::getBufferedSeconds()
{
	return (float)snapshots.size() / (float)snapsPerSecond();
}

class $modify(TimeRewindKeys, CCKeyboardDispatcher)
{
	bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool arr, double time)
	{
		int rewindKey = Settings::get<int>("level/time_rewind/key", ImGuiKey_H);

		// Las repeticiones de tecla (arr) no cambian el estado: se mantiene apretada.
		if (!arr && ConvertKeyEnum(key) == rewindKey)
			holdingKey = down;

		return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, arr, time);
	}
};

class $modify(TimeRewindPlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool unk1)
	{
		clearAll();
		return PlayLayer::init(level, unk1);
	}

	void resetLevel()
	{
		snapshots.clear();
		rewinding = false;
		accum = 0.f;
		stepCounter = 0;
		PlayLayer::resetLevel();
	}

	void onQuit()
	{
		clearAll();
		PlayLayer::onQuit();
	}
};

class $modify(TimeRewindLayer, GJBaseGameLayer)
{
	void update(float dt)
	{
		auto pl = PlayLayer::get();

		if (!pl || (GJBaseGameLayer*)pl != this || ShowTrajectory::isSimulation)
			return GJBaseGameLayer::update(dt);

		if (holdingKey && allowed(pl) && !snapshots.empty())
		{
			rewinding = true;

			accum += dt * rewindSpeed() * (float)snapsPerSecond();
			int pops = (int)std::floor(accum);
			accum -= (float)pops;

			if (pops > 0 && snapshots.size() > 1)
			{
				int removable = std::min<int>(pops, (int)snapshots.size() - 1);
				for (int i = 0; i < removable; i++)
					snapshots.pop_back();

				// Se restaura solo el ultimo de los que se retrocedieron en este frame.
				Snapshot& target = snapshots.back();
				pl->loadFromCheckpoint(target.checkpoint);

				// Posicion/velocidad de fisica de los jugadores (si no, al soltar vuelven al sitio de antes).
				target.p1.apply(pl->m_player1, true);
				if (pl->m_gameState.m_isDualMode && pl->m_player2)
					target.p2.apply(pl->m_player2, true);

				stepCounter = 0;
			}

			// El tiempo queda congelado mientras se rebobina.
			return;
		}

		if (rewinding)
		{
			rewinding = false;
			accum = 0.f;
		}

		GJBaseGameLayer::update(dt);
	}

	void processCommands(float dt, bool isHalfTick, bool isLastTick)
	{
		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

		auto pl = PlayLayer::get();
		if (isHalfTick || rewinding || ShowTrajectory::isSimulation || !pl || (GJBaseGameLayer*)pl != this || !allowed(pl))
			return;

		int interval = std::max(1, (int)std::lround(Common::getTPS() / (float)snapsPerSecond()));

		if (++stepCounter < interval)
			return;

		stepCounter = 0;

		// createCheckpoint saca una copia completa del estado del juego (la misma que usa el modo practica).
		CheckpointObject* snap = pl->createCheckpoint();
		if (!snap)
			return;

		Snapshot entry;
		entry.checkpoint = snap;
		entry.p1.fromPlayer(pl->m_player1, true);
		if (pl->m_player2)
			entry.p2.fromPlayer(pl->m_player2, true);

		snapshots.push_back(std::move(entry));

		size_t limit = (size_t)maxSnapshots();
		while (snapshots.size() > limit)
			snapshots.pop_front();
	}
};
