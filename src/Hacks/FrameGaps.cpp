#include "FrameGaps.h"
#include "ShowTrajectory.h"
#include "GapScan.h"
#include "../Common.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>
#include <vector>

using namespace geode::prelude;

namespace
{
	constexpr int HARD_MAX_TICKS = 30;
	constexpr int HARD_MAX_HORIZON = 400;

	cocos2d::CCLabelBMFont* labelP1 = nullptr;
	cocos2d::CCLabelBMFont* labelP2 = nullptr;

	struct SimPath
	{
		std::vector<CCPoint> points;
		bool safe = false;
	};

	ccColor4F settingColor(const std::string& key, ccColor4F def)
	{
		return {
			Settings::get<float>(key + "/r", def.r),
			Settings::get<float>(key + "/g", def.g),
			Settings::get<float>(key + "/b", def.b),
			Settings::get<float>(key + "/a", def.a)};
	}

	// Color by window size: 1 = red, 2 = orange, 3 = yellow, 4+ = green
	ccColor3B windowColor(int window)
	{
		if (window <= 0) return {120, 120, 120};
		if (window == 1) return {255, 40, 60};
		if (window == 2) return {255, 140, 0};
		if (window == 3) return {255, 230, 0};
		if (window <= 5) return {120, 255, 80};
		return {0, 230, 255};
	}

	// Simulates: wait `delay` ticks with no input, then do the action (press/release),
	// and keep going up to the horizon. Saves the path from the moment of the action.
	SimPath simulate(PlayerObject* sim, PlayerObject* base, bool holding, bool release, int delay, int horizon, float dt)
	{
		SimPath path;
		auto pl = PlayLayer::get();
		if (!sim || !base || !pl)
			return path;

		sim->spawnFromPlayer(base, false);
		sim->setVisible(false);
		sim->m_gravityMod = base->m_gravityMod;
		if (holding)
			sim->pushButton(PlayerButton::Jump);
		if (base->m_isOnGround)
			sim->m_isOnGround = true;

		ShowTrajectory::simulationDead = false;
		path.points.reserve(horizon + 1);

		int total = delay + horizon;
		for (int i = 0; i < total; i++)
		{
			if (i >= delay)
				path.points.push_back(sim->getPosition());

			pl->checkCollisions(sim, dt, false);
			if (ShowTrajectory::simulationDead)
			{
				sim->setVisible(false);
				return path; // safe = false
			}

			if (i == delay)
				release ? sim->releaseButton(PlayerButton::Jump) : sim->pushButton(PlayerButton::Jump);

			sim->update(dt);
			sim->updateSpecial(dt);
			sim->updateRotation(dt);
			sim->setVisible(false);
		}

		path.points.push_back(sim->getPosition());
		path.safe = true;
		return path;
	}

	cocos2d::CCLabelBMFont* getLabel(bool p2)
	{
		auto& lbl = p2 ? labelP2 : labelP1;
		if (!lbl)
		{
			lbl = cocos2d::CCLabelBMFont::create("", "bigFont.fnt");
			lbl->retain();
		}
		return lbl;
	}

	void attachLabel(cocos2d::CCLabelBMFont* lbl)
	{
		auto node = FrameGaps::getDrawNode();
		if (node->getParent() && lbl->getParent() != node->getParent())
		{
			lbl->removeFromParent();
			node->getParent()->addChild(lbl, node->getZOrder() + 1);
		}
	}

	FrameGaps::Result runForPlayer(GJBaseGameLayer* layer, PlayerObject* base, bool isP2)
	{
		FrameGaps::Result res;
		if (!base || !ShowTrajectory::player1 || base->m_isDead)
			return res;

		bool holding = isP2 ? ShowTrajectory::p2Down : ShowTrajectory::p1Down;
		res.release = holding;

		int maxTicks = std::clamp(Settings::get<int>("player/frame_gaps/max_ticks", 12), 1, HARD_MAX_TICKS);
		int horizon = std::clamp(Settings::get<int>("player/frame_gaps/horizon", 120), 10, HARD_MAX_HORIZON);
		int mode = Settings::get<int>("player/frame_gaps/render_mode", 0); // 0 corridor+lines, 1 lines, 2 borders, 3 counter only
		bool showUnsafe = Settings::get<bool>("player/frame_gaps/show_unsafe", true);
		float lineWidth = Settings::get<float>("player/frame_gaps/line_width", 0.6f);

		ccColor4F safeCol = settingColor("player/frame_gaps/safe_color", {0.f, 1.f, 0.6f, 0.9f});
		ccColor4F deathCol = settingColor("player/frame_gaps/death_color", {1.f, 0.1f, 0.3f, 0.35f});
		ccColor4F fillCol = safeCol;
		fillCol.a = Settings::get<float>("player/frame_gaps/fill_opacity", 0.18f);

		float dt = ShowTrajectory::frameDt;
		if (dt <= 0.f)
			dt = 1.f / Common::getTPS();

		std::vector<SimPath> paths;
		paths.reserve(maxTicks + 1);
		for (int d = 0; d <= maxTicks; d++)
			paths.push_back(simulate(ShowTrajectory::player1, base, holding, holding, d, horizon, dt));

		// Window = consecutive valid ticks from the first one
		for (int d = 0; d <= maxTicks; d++)
		{
			if (paths[d].safe)
			{
				if (res.firstSafe < 0)
					res.firstSafe = d;
				res.window++;
			}
			else if (res.firstSafe >= 0)
				break;
		}

		auto node = FrameGaps::getDrawNode();

		if (!FrameGaps::enabled())
			return res; // only the counter is on: compute without drawing

		if (mode != 3)
		{
			// Filled corridor: quads between consecutive safe paths
			if (mode == 0)
			{
				for (int d = 0; d + 1 <= maxTicks; d++)
				{
					auto& a = paths[d];
					auto& b = paths[d + 1];
					if (!a.safe || !b.safe)
						continue;
					size_t n = std::min(a.points.size(), b.points.size());
					for (size_t i = 0; i + 1 < n; i += 2)
					{
						size_t j = std::min(i + 2, n - 1);
						CCPoint quad[4] = {a.points[i], a.points[j], b.points[j], b.points[i]};
						node->drawPolygon(quad, 4, fillCol, 0.f, fillCol);
					}
				}
			}

			for (int d = 0; d <= maxTicks; d++)
			{
				auto& p = paths[d];
				if (p.points.size() < 2)
					continue;
				if (!p.safe && !showUnsafe)
					continue;

				// "Borders" mode: only the first and last valid path (window limits)
				bool border = p.safe && (d == res.firstSafe || d == res.firstSafe + res.window - 1);
				if (mode == 2 && p.safe && !border)
					continue;

				ccColor4F col = p.safe ? safeCol : deathCol;
				float w = border ? lineWidth * 1.8f : lineWidth;
				for (size_t i = 0; i + 1 < p.points.size(); i++)
					node->drawSegment(p.points[i], p.points[i + 1], w, col);

				if (!p.safe) // X where it dies
				{
					CCPoint e = p.points.back();
					node->drawSegment(e + CCPoint{-3, -3}, e + CCPoint{3, 3}, 0.8f, deathCol);
					node->drawSegment(e + CCPoint{-3, 3}, e + CCPoint{3, -3}, 0.8f, deathCol);
				}
			}
		}

		// Counter on top of the player
		auto lbl = getLabel(isP2);
		attachLabel(lbl);
		if (Settings::get<bool>("player/frame_gaps/show_counter", true))
		{
			std::string txt;
			if (res.firstSafe < 0)
				txt = "X";
			else
			{
				txt = std::to_string(res.window);
				if (res.window > maxTicks)
					txt += "+";
				txt += res.release ? "F R" : "F";
				if (res.firstSafe > 0)
					txt += " +" + std::to_string(res.firstSafe);
			}
			lbl->setString(txt.c_str());
			lbl->setColor(windowColor(res.firstSafe < 0 ? 0 : res.window));
			lbl->setScale(Settings::get<float>("player/frame_gaps/counter_scale", 0.35f));
			lbl->setPosition(base->getPosition() + CCPoint{0, 22});
			lbl->setVisible(true);
		}
		else
			lbl->setVisible(false);

		return res;
	}
}

cocos2d::CCDrawNode* FrameGaps::getDrawNode()
{
	static cocos2d::CCDrawNode* instance = nullptr;
	if (!instance)
	{
		instance = cocos2d::CCDrawNode::create();
		instance->retain();
	}
	return instance;
}

cocos2d::CCDrawNode* FrameGaps::getScanNode()
{
	static cocos2d::CCDrawNode* instance = nullptr;
	if (!instance)
	{
		instance = cocos2d::CCDrawNode::create();
		instance->retain();
	}
	return instance;
}

bool FrameGaps::counterEnabled()
{
	return Settings::get<bool>("frame_counter/enabled", false);
}

void FrameGaps::resetCounter()
{
	for (auto& c : counts) c = 0;
	totalInputs = 0;
}

bool FrameGaps::enabled()
{
	return Settings::get<bool>("player/frame_gaps/enabled", false);
}

void FrameGaps::hide()
{
	getDrawNode()->clear();
	getDrawNode()->setVisible(false);
	if (labelP1) labelP1->setVisible(false);
	if (labelP2) labelP2->setVisible(false);
}

void FrameGaps::update(GJBaseGameLayer* layer)
{
	auto pl = PlayLayer::get();
	if (!pl || (GJBaseGameLayer*)pl != layer || ShowTrajectory::isSimulation || GapScan::scanning)
		return hide();

	// Accurate Gaps map (full scan)
	auto scanNode = getScanNode();
	scanNode->clear();
	if (GapScan::hasScan && Settings::get<bool>("player/gap_scan/show", true))
	{
		if (!layer->m_player1->m_isDead)
			GapScan::recordPath(layer->m_player1->getPosition());
		scanNode->setVisible(true);
		GapScan::draw(scanNode);
	}
	else
		scanNode->setVisible(false);

	if (!enabled() && !counterEnabled())
		return hide();

	auto node = getDrawNode();
	node->setVisible(true);
	node->clear();
	if (!enabled())
	{
		if (labelP1) labelP1->setVisible(false);
		if (labelP2) labelP2->setVisible(false);
	}

	bool prev = ShowTrajectory::isSimulation;
	ShowTrajectory::isSimulation = true;

	lastP1 = runForPlayer(layer, layer->m_player1, false);

	if (layer->m_gameState.m_isDualMode)
		lastP2 = runForPlayer(layer, layer->m_player2, true);
	else if (labelP2)
		labelP2->setVisible(false);

	ShowTrajectory::isSimulation = prev;
	ShowTrajectory::simulationDead = true;
}

class $modify(FrameGapsGameLayer, GJBaseGameLayer)
{
	void handleButton(bool down, int button, bool player1)
	{
		auto pl = PlayLayer::get();
		if (button == 1 && FrameGaps::counterEnabled() && pl && (GJBaseGameLayer*)pl == this && !ShowTrajectory::isSimulation)
		{
			bool isP2 = !player1 && this->m_levelSettings->m_twoPlayerMode;
			bool holding = isP2 ? ShowTrajectory::p2Down : ShowTrajectory::p1Down;
			auto& r = isP2 ? FrameGaps::lastP2 : FrameGaps::lastP1;
			bool countReleases = Settings::get<bool>("frame_counter/count_releases", true);
			// only count the result if it matches this action (press vs release)
			// and the player didn't already have a valid window that "started later"
			if (down != holding && r.release == !down && (down || countReleases) && r.firstSafe == 0)
			{
				FrameGaps::counts[std::clamp(r.window, 0, 31)]++;
				FrameGaps::totalInputs++;
			}
			else if (down != holding && r.release == !down && (down || countReleases) && r.firstSafe < 0)
			{
				FrameGaps::counts[0]++;
				FrameGaps::totalInputs++;
			}
		}
		GJBaseGameLayer::handleButton(down, button, player1);
	}

	void updateCamera(float dt)
	{
		FrameGaps::update(this);
		GJBaseGameLayer::updateCamera(dt);
	}
};

class $modify(FrameGapsPlayLayer, PlayLayer)
{
	bool init(GJGameLevel* level, bool unk1)
	{
		// labels from the previous level were destroyed along with it
		if (labelP1) { labelP1->removeFromParent(); }
		if (labelP2) { labelP2->removeFromParent(); }

		if (!PlayLayer::init(level, unk1))
			return false;

		GapScan::clear();
		if (Settings::get<bool>("frame_counter/reset_on_level", true))
			FrameGaps::resetCounter();

		auto scanNode = FrameGaps::getScanNode();
		scanNode->removeFromParent();
		this->m_debugDrawNode->getParent()->addChild(scanNode);
		scanNode->setZOrder(this->m_debugDrawNode->getZOrder() - 1);
		scanNode->setVisible(false);

		auto node = FrameGaps::getDrawNode();
		node->removeFromParent();
		this->m_debugDrawNode->getParent()->addChild(node);
		node->setZOrder(this->m_debugDrawNode->getZOrder() + 1);
		FrameGaps::hide();
		return true;
	}

	void resetLevel()
	{
		GapScan::resetPath();
		PlayLayer::resetLevel();
	}
};
