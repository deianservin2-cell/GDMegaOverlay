#include "DeathHeatmap.h"
#include "ShowTrajectory.h"
#include "../Settings.hpp"
#include "../FsCompat.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

#include <fstream>
#include <filesystem>
#include <vector>
#include <map>
#include <algorithm>
#include <cstdint>

using namespace geode::prelude;

namespace
{
	struct DeathPoint
	{
		float x, y, percent;
	};

	constexpr uint32_t MAGIC = 0x44485450; // "DHTP"
	constexpr float BIN_SIZE = 20.f;       // las muertes cercanas se agrupan en celdas de 20x20
	constexpr size_t MAX_BINS_DRAWN = 4000;

	std::vector<DeathPoint> deaths;
	std::string levelKey;
	CCDrawNode* drawNode = nullptr;
	float hardestPercent = -1.f;

	bool enabled()
	{
		return Settings::get<bool>("level/death_heatmap", false);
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

	std::filesystem::path deathsPath(const std::string& key)
	{
		return toFs(Mod::get()->getSaveDir()) / "deaths" / (key + ".bin");
	}

	void loadDeaths()
	{
		deaths.clear();

		if (levelKey.empty())
			return;

		std::ifstream in(deathsPath(levelKey), std::ios::binary | std::ios::ate);
		if (!in)
			return;

		auto size = (size_t)in.tellg();
		in.seekg(0);

		uint32_t magic = 0;
		in.read((char*)&magic, sizeof(magic));
		if (!in || magic != MAGIC)
			return;

		size_t count = (size - sizeof(magic)) / sizeof(DeathPoint);
		if (count == 0 || count > 20'000'000)
			return;

		deaths.resize(count);
		in.read((char*)deaths.data(), count * sizeof(DeathPoint));
		if (!in)
			deaths.clear();
	}

	void appendDeath(const DeathPoint& p)
	{
		if (levelKey.empty())
			return;

		auto path = deathsPath(levelKey);
		std::error_code ec;
		std::filesystem::create_directories(path.parent_path(), ec);

		bool isNew = !std::filesystem::exists(path, ec);

		std::ofstream out(path, std::ios::binary | std::ios::app);
		if (!out)
			return;

		if (isNew)
		{
			uint32_t magic = MAGIC;
			out.write((const char*)&magic, sizeof(magic));
		}

		out.write((const char*)&p, sizeof(p));
	}

	struct Bin
	{
		int count = 0;
		float sumX = 0, sumY = 0, sumPercent = 0;
	};

	void rebuild()
	{
		hardestPercent = -1.f;

		if (!drawNode)
			return;

		drawNode->clear();

		if (!enabled() || deaths.empty())
			return;

		std::map<std::pair<int, int>, Bin> bins;
		for (const auto& d : deaths)
		{
			auto& b = bins[{(int)std::floor(d.x / BIN_SIZE), (int)std::floor(d.y / BIN_SIZE)}];
			b.count++;
			b.sumX += d.x;
			b.sumY += d.y;
			b.sumPercent += d.percent;
		}

		std::vector<Bin> list;
		list.reserve(bins.size());
		for (auto& [k, b] : bins)
			list.push_back(b);

		// Las mas mortales ultimo, para que se dibujen encima.
		std::sort(list.begin(), list.end(), [](const Bin& a, const Bin& b) { return a.count < b.count; });

		int maxCount = list.back().count;
		hardestPercent = list.back().sumPercent / (float)list.back().count;

		size_t start = list.size() > MAX_BINS_DRAWN ? list.size() - MAX_BINS_DRAWN : 0;

		for (size_t i = start; i < list.size(); i++)
		{
			const Bin& b = list[i];
			float ratio = maxCount > 1 ? (float)(b.count - 1) / (float)(maxCount - 1) : 1.f;
			CCPoint pos = {b.sumX / b.count, b.sumY / b.count};

			float radius = 5.f + 11.f * ratio;
			float alpha = 0.35f + 0.55f * ratio;

			// halo rojo (naranja si hay pocas muertes, rojo intenso si hay muchas)
			drawNode->drawDot(pos, radius, ccc4f(1.f, 0.55f * (1.f - ratio), 0.f, alpha));

			// nucleo brillante en las zonas mas mortales
			if (ratio > 0.5f)
				drawNode->drawDot(pos, radius * 0.45f, ccc4f(1.f, 0.9f, 0.8f, 0.95f));
		}
	}
}

void DeathHeatmap::clearCurrent()
{
	deaths.clear();

	if (!levelKey.empty())
	{
		std::error_code ec;
		std::filesystem::remove(deathsPath(levelKey), ec);
	}

	rebuild();
}

int DeathHeatmap::getTotalDeaths()
{
	return (int)deaths.size();
}

float DeathHeatmap::getHardestPercent()
{
	return hardestPercent;
}

class $modify(HeatmapPlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool unk1)
	{
		drawNode = nullptr;
		bool res = PlayLayer::init(level, unk1);

		levelKey = makeLevelKey(level);
		loadDeaths();

		auto pl = PlayLayer::get();
		if (res && pl && pl->m_debugDrawNode && pl->m_debugDrawNode->getParent())
		{
			drawNode = CCDrawNode::create();
			drawNode->retain();
			pl->m_debugDrawNode->getParent()->addChild(drawNode);
			drawNode->setZOrder(pl->m_debugDrawNode->getZOrder());
		}

		rebuild();
		return res;
	}

	void destroyPlayer(PlayerObject* player, GameObject* obj)
	{
		PlayLayer::destroyPlayer(player, obj);

		if (ShowTrajectory::isSimulation || !enabled() || m_isPracticeMode)
			return;

		// Solo muertes reales (con noclip el jugador no muere) de los jugadores del nivel.
		if (!player || (player != m_player1 && player != m_player2) || !player->m_isDead)
			return;

		DeathPoint p{player->getPositionX(), player->getPositionY(), this->getCurrentPercent()};
		deaths.push_back(p);
		appendDeath(p);
		rebuild();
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
