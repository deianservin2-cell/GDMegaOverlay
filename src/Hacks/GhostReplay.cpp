#include "GhostReplay.h"
#include "ShowTrajectory.h"
#include "../Settings.hpp"
#include "../FsCompat.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <fstream>
#include <filesystem>
#include <vector>
#include <cstdint>

using namespace geode::prelude;

namespace
{
	enum GhostMode : uint8_t
	{
		MODE_CUBE = 0,
		MODE_SHIP,
		MODE_BALL,
		MODE_UFO,
		MODE_WAVE,
		MODE_ROBOT,
		MODE_SPIDER,
		MODE_SWING
	};

	struct GhostFrame
	{
		float x, y, rot, sx, sy;
		uint8_t mode;
	};

	constexpr uint32_t MAGIC = 0x47485332; // "GHS2" (los fantasmas viejos sin modo se ignoran)
	constexpr float START_X_LIMIT = 200.f;  // si el primer frame esta mas lejos, el intento empezo en un startpos

	std::vector<GhostFrame> best;      // mejor intento guardado
	float bestPercent = 0.f;

	std::vector<GhostFrame> current;   // intento en curso
	bool currentValid = true;          // false si el intento no cuenta (startpos, practica...)
	size_t step = 0;

	PlayerObject* ghost = nullptr;
	uint8_t ghostMode = MODE_CUBE;
	std::string levelKey;

	uint8_t getMode(PlayerObject* p)
	{
		if (p->m_isShip) return MODE_SHIP;
		if (p->m_isBall) return MODE_BALL;
		if (p->m_isBird) return MODE_UFO;
		if (p->m_isDart) return MODE_WAVE;
		if (p->m_isRobot) return MODE_ROBOT;
		if (p->m_isSpider) return MODE_SPIDER;
		if (p->m_isSwing) return MODE_SWING;
		return MODE_CUBE;
	}

	bool enabled()
	{
		return Settings::get<bool>("level/ghost_replay", false);
	}

	std::string makeLevelKey(GJGameLevel* level)
	{
		if (!level)
			return "";

		int id = level->m_levelID.value();
		if (id > 0)
			return std::to_string(id);

		std::string name = "local_";
		for (char c : std::string(level->m_levelName))
			name += std::isalnum((unsigned char)c) ? c : '_';
		return name;
	}

	std::filesystem::path ghostPath(const std::string& key)
	{
		return toFs(Mod::get()->getSaveDir()) / "ghosts" / (key + ".bin");
	}

	void saveBest()
	{
		if (levelKey.empty() || best.empty())
			return;

		std::error_code ec;
		std::filesystem::create_directories(ghostPath(levelKey).parent_path(), ec);

		std::ofstream out(ghostPath(levelKey), std::ios::binary | std::ios::trunc);
		if (!out)
			return;

		uint32_t magic = MAGIC;
		uint64_t count = best.size();
		out.write((const char*)&magic, sizeof(magic));
		out.write((const char*)&bestPercent, sizeof(bestPercent));
		out.write((const char*)&count, sizeof(count));
		out.write((const char*)best.data(), count * sizeof(GhostFrame));
	}

	void loadBest()
	{
		best.clear();
		bestPercent = 0.f;

		if (levelKey.empty())
			return;

		std::ifstream in(ghostPath(levelKey), std::ios::binary);
		if (!in)
			return;

		uint32_t magic = 0;
		float percent = 0.f;
		uint64_t count = 0;

		in.read((char*)&magic, sizeof(magic));
		in.read((char*)&percent, sizeof(percent));
		in.read((char*)&count, sizeof(count));

		if (!in || magic != MAGIC || count == 0 || count > 50'000'000)
			return;

		std::vector<GhostFrame> data(count);
		in.read((char*)data.data(), count * sizeof(GhostFrame));
		if (!in)
			return;

		best = std::move(data);
		bestPercent = percent;
	}

	void setGhostOpacity(CCNode* node, GLubyte opacity, ccColor3B color)
	{
		if (auto rgba = typeinfo_cast<CCRGBAProtocol*>(node))
		{
			rgba->setOpacity(opacity);
			rgba->setColor(color);
		}

		if (auto children = node->getChildren())
			for (auto child : CCArrayExt<CCNode*>(children))
				setGhostOpacity(child, opacity, color);
	}

	void toggleMode(PlayerObject* p, uint8_t mode, bool on)
	{
		switch (mode)
		{
			case MODE_SHIP:   p->toggleFlyMode(on, true); break;
			case MODE_BALL:   p->toggleRollMode(on, true); break;
			case MODE_UFO:    p->toggleBirdMode(on, true); break;
			case MODE_WAVE:   p->toggleDartMode(on, true); break;
			case MODE_ROBOT:  p->toggleRobotMode(on, true); break;
			case MODE_SPIDER: p->toggleSpiderMode(on, true); break;
			case MODE_SWING:  p->toggleSwingMode(on, true); break;
			default: break;
		}
	}

	// Transforma el fantasma al modo de juego indicado (sin efectos).
	void setGhostMode(uint8_t mode)
	{
		if (!ghost || mode == ghostMode)
			return;

		toggleMode(ghost, ghostMode, false);
		toggleMode(ghost, mode, true);
		ghostMode = mode;

		// Al cambiar de modo se muestran otros sprites: hay que volver a aplicarles la transparencia.
		setGhostOpacity(ghost, 110, ccColor3B{120, 220, 255});
	}

	void finishAttempt(float percent)
	{
		bool improved = currentValid && !current.empty() && percent > bestPercent;

		if (improved)
		{
			best = current;
			bestPercent = percent;
			saveBest();
		}
	}

	void resetAttempt()
	{
		current.clear();
		currentValid = true;
		step = 0;

		if (ghost)
		{
			ghost->setVisible(false);
			setGhostMode(MODE_CUBE);
		}
	}
}

void GhostReplay::clearCurrent()
{
	best.clear();
	bestPercent = 0.f;

	if (!levelKey.empty())
	{
		std::error_code ec;
		std::filesystem::remove(ghostPath(levelKey), ec);
	}

	if (ghost)
		ghost->setVisible(false);
}

bool GhostReplay::hasGhost()
{
	return !best.empty();
}

float GhostReplay::getBestPercent()
{
	return bestPercent;
}

class $modify(GhostPlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool unk1)
	{
		ghost = nullptr;
		bool res = PlayLayer::init(level, unk1);

		levelKey = makeLevelKey(level);
		loadBest();
		resetAttempt();

		auto pl = PlayLayer::get();
		if (res && pl && pl->m_objectLayer)
		{
			auto gm = GameManager::get();
			ghost = PlayerObject::create(gm->getPlayerFrame(), gm->getPlayerShip(), pl, pl, true);
			ghost->retain();
			ghost->updatePlayerRollFrame(gm->getPlayerBall());
			ghost->updatePlayerBirdFrame(gm->getPlayerBird());
			ghost->updatePlayerDartFrame(gm->getPlayerDart());
			ghost->updatePlayerRobotFrame(gm->getPlayerRobot());
			ghost->updatePlayerSpiderFrame(gm->getPlayerSpider());
			ghost->updatePlayerSwingFrame(gm->getPlayerSwing());
			ghostMode = MODE_CUBE;
			ghost->setVisible(false);
			pl->m_objectLayer->addChild(ghost);
			setGhostOpacity(ghost, 110, ccColor3B{120, 220, 255});
		}

		return res;
	}

	void resetLevel()
	{
		PlayLayer::resetLevel();
		resetAttempt();
	}

	void destroyPlayer(PlayerObject* player, GameObject* obj)
	{
		PlayLayer::destroyPlayer(player, obj);

		if (ShowTrajectory::isSimulation || !enabled())
			return;

		// Solo cuenta si el jugador realmente murio (no con noclip) y sin modo practica.
		if (player == m_player1 && m_player1 && m_player1->m_isDead && !m_isPracticeMode)
			finishAttempt(this->getCurrentPercent());
	}

	void levelComplete()
	{
		PlayLayer::levelComplete();

		if (enabled() && !m_isPracticeMode)
			finishAttempt(100.f);
	}

	void onQuit()
	{
		if (ghost)
		{
			ghost->removeFromParent();
			ghost->release();
			ghost = nullptr;
		}

		PlayLayer::onQuit();
	}
};

class $modify(GhostGameLayer, GJBaseGameLayer)
{
	void processCommands(float dt, bool isHalfTick, bool isLastTick)
	{
		GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);

		auto pl = PlayLayer::get();
		if (isHalfTick || ShowTrajectory::isSimulation || !pl || (GJBaseGameLayer*)pl != this || !ghost)
			return;

		if (!enabled())
		{
			ghost->setVisible(false);
			return;
		}

		if (Macrobot::playerMode == Macrobot::PLAYBACK)
			currentValid = false;

		if (pl->m_isPracticeMode)
			currentValid = false;

		auto p = m_player1;
		if (!p)
			return;

		// Grabar el intento actual
		if (currentValid)
		{
			GhostFrame f{p->getPositionX(), p->getPositionY(), p->getRotation(), p->getScaleX(), p->getScaleY(), getMode(p)};

			if (step == 0 && f.x > START_X_LIMIT)
				currentValid = false; // empezo en un startpos
			else
				current.push_back(f);
		}

		// Dibujar el fantasma del mejor intento
		if (step < best.size())
		{
			const auto& g = best[step];
			ghost->setVisible(true);
			setGhostMode(g.mode);
			ghost->setPosition({g.x, g.y});
			ghost->setRotation(g.rot);
			ghost->setScaleX(g.sx);
			ghost->setScaleY(g.sy);
		}
		else
		{
			ghost->setVisible(false);
		}

		step++;
	}
};
