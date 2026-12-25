#include "FrameGaps.h"
#include "ShowTrajectory.h"
#include "GapScan.h"
#include "SmartClickAssist.h"
#include "MacroWindows.h"
#include "SimPool.h"
#include "../Common.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <map>
#include <vector>

using namespace geode::prelude;

namespace
{
	constexpr int HARD_MAX_TICKS = 30;
	constexpr int HARD_MAX_HORIZON = 400;

	// ---- Frame Window Counter ----
	// "Would pressing/releasing at tick T survive?" for each absolute tick (per player)
	std::map<int, char> safePress[2], safeRelease[2];

	struct Marker
	{
		CCPoint pos;
		int window;
		cocos2d::CCLabelBMFont* lbl;
	};
	std::deque<Marker> markers;

	// HUD rows, same as the showcases: 9-10, 7-8, 5-6, 4, 3, 2, 1
	const char* rowNames[7] = {"9-10:", "7-8:", "5-6:", "4:", "3:", "2:", "1:"};
	const ccColor3B rowColors[7] = {
		{125, 120, 255}, {110, 190, 255}, {110, 230, 120}, {255, 255, 255},
		{255, 235, 90}, {255, 175, 60}, {255, 85, 75}};
	int rowCounts[7] = {};
	cocos2d::CCLabelBMFont* rowName[7] = {};
	cocos2d::CCLabelBMFont* rowValue[7] = {};

	int rowOf(int window)
	{
		if (window <= 0 || window > 10) return -1;
		if (window >= 9) return 0;
		if (window >= 7) return 1;
		if (window >= 5) return 2;
		return 7 - window; // 4->3, 3->4, 2->5, 1->6
	}

	size_t macroShown = 0; // macro results already counted in this attempt

	void countInput(CCPoint pos, int window, CCNode* parent, int z)
	{
		FrameGaps::counts[std::clamp(window, 0, 31)]++;
		FrameGaps::totalInputs++;

		int row = rowOf(window);
		if (row >= 0)
		{
			rowCounts[row]++;
			if (rowValue[row])
			{
				float sc = Settings::get<float>("frame_counter/hud_scale", 0.6f);
				rowValue[row]->stopAllActions();
				rowValue[row]->setScale(sc * 1.35f);
				rowValue[row]->runAction(CCEaseOut::create(CCScaleTo::create(0.25f, sc), 2.f));
			}
		}

		if (!Settings::get<bool>("frame_counter/markers", true) || !parent)
			return;
		auto lbl = CCLabelBMFont::create(std::to_string(window).c_str(), "bigFont.fnt");
		lbl->retain();
		lbl->setScale(0.45f);
		lbl->setColor(row >= 0 ? rowColors[row] : ccColor3B{150, 150, 150});
		lbl->setPosition(pos + CCPoint{-24.f, 0.f});
		parent->addChild(lbl, z);
		markers.push_back({pos, window, lbl});
		while (markers.size() > 60)
		{
			if (markers.front().lbl) { markers.front().lbl->removeFromParent(); markers.front().lbl->release(); }
			markers.pop_front();
		}
	}

	void clearMarkers()
	{
		for (auto& m : markers)
			if (m.lbl) { m.lbl->removeFromParent(); m.lbl->release(); }
		markers.clear();
	}

	void resetRun()
	{
		clearMarkers();
		for (auto& m : safePress) m.clear();
		for (auto& m : safeRelease) m.clear();
		for (auto& c : rowCounts) c = 0;
		macroShown = 0;
	}

	void updateHUD(PlayLayer* pl, bool show)
	{
		auto win = CCDirector::sharedDirector()->getWinSize();
		float scale = Settings::get<float>("frame_counter/hud_scale", 0.6f);
		float step = 44.f * scale;
		for (int i = 0; i < 7; i++)
		{
			if (!rowName[i])
			{
				rowName[i] = CCLabelBMFont::create(rowNames[i], "bigFont.fnt");
				rowValue[i] = CCLabelBMFont::create("0", "bigFont.fnt");
				rowName[i]->retain();
				rowValue[i]->retain();
				rowName[i]->setAnchorPoint({0.f, 0.5f});
				rowValue[i]->setAnchorPoint({0.f, 0.5f});
			}
			for (auto l : {rowName[i], rowValue[i]})
			{
				if (l->getParent() != pl)
				{
					l->removeFromParent();
					pl->addChild(l, 1000);
				}
				l->setVisible(show);
				l->setColor(rowColors[i]);
			}
			if (!show)
				continue;
			float y = win.height - 20.f * scale / 0.6f - i * step;
			rowName[i]->setScale(scale);
			rowName[i]->setPosition({8.f, y});
			rowValue[i]->setPosition({8.f + 110.f * scale / 0.6f * 0.95f, y});
			rowValue[i]->setString(std::to_string(rowCounts[i]).c_str());
			if (rowValue[i]->numberOfRunningActions() == 0)
				rowValue[i]->setScale(scale);
		}
	}

	void drawMarkers(cocos2d::CCDrawNode* node)
	{
		for (auto& m : markers)
		{
			int row = rowOf(m.window);
			ccColor3B c = row >= 0 ? rowColors[row] : ccColor3B{150, 150, 150};
			// green ring like the showcases for 5-6 (row 2); each row keeps its color
			ccColor4F col = {c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f};
			constexpr int SEG = 28;
			float r = 11.f;
			for (int i = 0; i < SEG; i++)
			{
				float a0 = i * 6.2831853f / SEG, a1 = (i + 1) * 6.2831853f / SEG;
				node->drawSegment(m.pos + CCPoint{std::cos(a0) * r, std::sin(a0) * r},
								  m.pos + CCPoint{std::cos(a1) * r, std::sin(a1) * r}, 1.4f, col);
			}
		}
	}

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

	float simDt()
	{
		float dt = ShowTrajectory::frameDt;
		return dt > 0.f ? dt : 60.f / std::max(1.f, Common::getTPS()); // same units as PlayerObject::update
	}

	int counterHorizon()
	{
		return std::clamp(Settings::get<int>("frame_counter/horizon", 60), 10, 400);
	}

	// Would doing the action after `delay` ticks survive? (light simulation, no drawing)
	bool safeDelay(PlayerObject* base, bool holding, int delay)
	{
		bool prev = ShowTrajectory::isSimulation;
		ShowTrajectory::isSimulation = true;
		bool ok = simulate(ShowTrajectory::player1, base, holding, holding, delay, counterHorizon(), simDt()).safe;
		ShowTrajectory::isSimulation = prev;
		ShowTrajectory::simulationDead = true;
		return ok;
	}

	// Lightweight mode for the counter: each frame only checks the ticks of that frame
	void recordLight(GJBaseGameLayer* layer, PlayerObject* base, bool isP2)
	{
		if (!base || base->m_isDead || !ShowTrajectory::player1)
			return;
		bool holding = isP2 ? ShowTrajectory::p2Down : ShowTrajectory::p1Down;
		int spf = std::max(1, (int)std::lround(Common::getTPS() / SmartClickAssist::getGameFPS()));
		int T = (int)std::lround(layer->m_gameState.m_levelTime * Common::getTPS());
		auto& tl = holding ? safeRelease[isP2 ? 1 : 0] : safePress[isP2 ? 1 : 0];
		for (int d = 0; d < spf; d++)
			tl[T + d] = safeDelay(base, holding, d) ? 1 : 0;
		tl.erase(tl.begin(), tl.lower_bound(T - 300));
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

		float dt = simDt();

		std::vector<SimPath> paths;
		paths.reserve(maxTicks + 1);
		for (int d = 0; d <= maxTicks; d++)
			paths.push_back(simulate(ShowTrajectory::player1, base, holding, holding, d, horizon, dt));

		// Save the safety timeline for the counter (absolute ticks)
		{
			int T = (int)std::lround(layer->m_gameState.m_levelTime * Common::getTPS());
			auto& tl = holding ? safeRelease[isP2 ? 1 : 0] : safePress[isP2 ? 1 : 0];
			for (int d = 0; d <= maxTicks; d++)
				tl[T + d] = paths[d].safe ? 1 : 0;
			tl.erase(tl.begin(), tl.lower_bound(T - 300));
		}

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
	resetRun();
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
	if (!pl || (GJBaseGameLayer*)pl != layer || ShowTrajectory::isSimulation || GapScan::scanning || MacroWindows::analyzing)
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

	bool hud = counterEnabled() && Settings::get<bool>("frame_counter/show_hud", true);
	updateHUD(pl, hud);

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

	if (counterEnabled())
		drawMarkers(node);

	if (counterEnabled() && MacroWindows::hasResult)
	{
		// Macro analyzed: only show the results, zero simulations while playing
		bool releases = Settings::get<bool>("frame_counter/count_releases", false);
		int maxTicks = std::clamp(Settings::get<int>("player/frame_gaps/max_ticks", 12), 1, 30);
		int now = (int)std::lround(layer->m_gameState.m_levelTime * Common::getTPS());
		auto& res = MacroWindows::results;
		while (macroShown < res.size() && res[macroShown].frame <= now)
		{
			auto& r = res[macroShown++];
			if ((r.down || releases) && !r.desync && r.window > 0 && r.window <= maxTicks)
				countInput(r.pos, r.window, node->getParent(), node->getZOrder() + 1);
		}
	}

	if (enabled())
	{
		lastP1 = runForPlayer(layer, layer->m_player1, false);

		if (layer->m_gameState.m_isDualMode)
			lastP2 = runForPlayer(layer, layer->m_player2, true);
		else if (labelP2)
			labelP2->setVisible(false);
	}
	else if (!MacroWindows::hasResult)
	{
		// counter only: minimal work per frame
		recordLight(layer, layer->m_player1, false);
		if (layer->m_gameState.m_isDualMode)
			recordLight(layer, layer->m_player2, true);
	}

	ShowTrajectory::isSimulation = prev;
	ShowTrajectory::simulationDead = true;
}

// button state as the counter sees it (doesn't depend on the order of other hooks)
static bool counterDown[2] = {false, false};

class $modify(FrameGapsGameLayer, GJBaseGameLayer)
{
	void handleButton(bool down, int button, bool player1)
	{
		auto pl = PlayLayer::get();
		int who = (!player1 && this->m_levelSettings && this->m_levelSettings->m_twoPlayerMode) ? 1 : 0;
		bool wasDown = counterDown[who];
		if (button == 1)
			counterDown[who] = down;
		if (button == 1 && FrameGaps::counterEnabled() && !MacroWindows::hasResult && pl && (GJBaseGameLayer*)pl == this && !ShowTrajectory::isSimulation)
		{
			bool isP2 = who == 1;
			bool holding = wasDown;
			bool countReleases = Settings::get<bool>("frame_counter/count_releases", false);
			PlayerObject* base = isP2 ? this->m_player2 : this->m_player1;

			if (down != holding && (down || countReleases) && base && !base->m_isDead)
			{
				// Window = valid ticks before + after the click, contiguous
				auto& tl = down ? safePress[isP2 ? 1 : 0] : safeRelease[isP2 ? 1 : 0];
				int T = (int)std::lround(this->m_gameState.m_levelTime * Common::getTPS());
				auto safeAt = [&](int t) { auto it = tl.find(t); return it != tl.end() && it->second; };

				int maxTicks = std::clamp(Settings::get<int>("player/frame_gaps/max_ticks", 12), 1, 30);

				// Forward: computed now, only once per click, stops at the first deadly tick
				int window = 0;
				for (int d = 0; d <= maxTicks; d++)
				{
					if (!safeDelay(base, holding, d))
						break;
					window++;
				}
				// Backward: from the history saved each frame
				if (window > 0)
					for (int t = T - 1; safeAt(t) && window <= maxTicks; t--) window++;

				// Only clicks that matter: if every tested tick was safe, the input was free
				if (window > 0 && window <= maxTicks)
					countInput(base->getPosition(), window, FrameGaps::getDrawNode()->getParent(), FrameGaps::getDrawNode()->getZOrder() + 1);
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
		resetRun();
		MacroWindows::clear();
		for (int i = 0; i < 7; i++)
		{
			if (rowName[i]) rowName[i]->removeFromParent();
			if (rowValue[i]) rowValue[i]->removeFromParent();
		}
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
		counterDown[0] = counterDown[1] = false;
		if (Settings::get<bool>("frame_counter/reset_on_death", true))
			resetRun();
		else
			clearMarkers();
		PlayLayer::resetLevel();
	}
};
