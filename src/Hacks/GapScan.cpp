#include "GapScan.h"
#include "ShowTrajectory.h"
#include "../Common.h"
#include "../Settings.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_map>
#include <vector>

using namespace geode::prelude;

namespace
{
	using Clock = std::chrono::steady_clock;

	// What gets saved per tick for drawing and for the backward pass
	struct TickData
	{
		float x = 0.f;
		float halfH = 0.f;
		std::vector<float> ys;
		std::vector<uint16_t> parent; // index of the state in the previous tick
	};

	// Final result, compacted: green intervals per tick
	struct TickDraw
	{
		float x;
		std::vector<std::pair<float, float>> green;
	};

	struct Frontier
	{
		PlayerObject* obj;
		bool holding;
		uint16_t index; // index inside TickData::ys of its tick
	};

	struct Candidate
	{
		int slot;
		bool holding;
		uint16_t parent;
		float y;
		double vy;
	};

	std::vector<PlayerObject*> poolA, poolB;
	std::vector<Frontier> frontier;
	std::vector<TickData> data;
	std::vector<TickDraw> result;
	std::vector<CCPoint> path;
	std::vector<GameObject*> interactables; // portals, pads and orbs, sorted by X

	int cap = 400;
	float res = 0.5f;
	float dt = 0.25f;
	float levelEnd = 0.f;
	float maxY = 400.f;
	Clock::time_point startTime;

	class Runner : public CCNode
	{
	public:
		static Runner* get()
		{
			static Runner* r = nullptr;
			if (!r)
			{
				r = new Runner();
				r->init();
			}
			return r;
		}
		void update(float) override;
	};

	uint8_t modeOf(PlayerObject* p)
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

	uint64_t keyOf(PlayerObject* p, bool holding)
	{
		int64_t yb = (int64_t)std::lround(p->getPositionY() / res);
		int64_t vb = (int64_t)std::lround(p->m_yVelocity / 0.05);
		uint64_t k = (uint64_t)(yb & 0xFFFFF);
		k |= (uint64_t)(vb & 0xFFFFF) << 20;
		k |= (uint64_t)modeOf(p) << 40;
		k |= (uint64_t)p->m_isUpsideDown << 44;
		k |= (uint64_t)p->m_isOnGround << 45;
		k |= (uint64_t)holding << 46;
		k |= (uint64_t)(p->m_vehicleSize < 1.f) << 47;
		k |= (uint64_t)std::lround(p->m_playerSpeed * 10.f) << 48;
		return k;
	}

	PlayerObject* makePlayer(PlayLayer* pl)
	{
		auto p = PlayerObject::create(1, 1, pl, pl, true);
		p->retain();
		p->setVisible(false);
		pl->m_objectLayer->addChild(p);
		return p;
	}

	void freePools()
	{
		for (auto* v : {&poolA, &poolB})
		{
			for (auto p : *v)
			{
				p->removeFromParent();
				p->release();
			}
			v->clear();
		}
		frontier.clear();
	}

	// The same orb/portal can be used by thousands of simulated states:
	// clear its "already used" flag before each one.
	void resetInteractables(float x)
	{
		auto it = std::lower_bound(interactables.begin(), interactables.end(), x - 90.f,
			[](GameObject* o, float v) { return o->getPositionX() < v; });
		for (; it != interactables.end() && (*it)->getPositionX() < x + 90.f; ++it)
		{
			// field names in the 2.2091 bindings
			(*it)->m_isActivated = false;
			if (auto e = typeinfo_cast<EnhancedGameObject*>(*it))
			{
				e->m_activated = false;
				e->m_activatedByPlayer1 = false;
				e->m_activatedByPlayer2 = false;
			}
		}
	}

	void finish()
	{
		auto pl = PlayLayer::get();
		GapScan::scanning = false;
		CCScheduler::get()->unscheduleUpdateForTarget(Runner::get());

		// Backward pass: only states that have a living descendant at the end
		int T = (int)data.size();
		result.clear();
		result.resize(T);
		if (T > 0)
		{
			std::vector<char> aliveNext(data[T - 1].ys.size(), 1), alive;
			for (int t = T - 1; t >= 0; t--)
			{
				auto& d = data[t];
				result[t].x = d.x;

				// green intervals: center position +- hitbox, merging the ones that touch
				std::vector<std::pair<float, float>> iv;
				for (size_t i = 0; i < d.ys.size(); i++)
					if (aliveNext[i])
						iv.push_back({d.ys[i] - d.halfH, d.ys[i] + d.halfH});
				std::sort(iv.begin(), iv.end());
				for (auto& v : iv)
				{
					if (!result[t].green.empty() && v.first <= result[t].green.back().second + res)
						result[t].green.back().second = std::max(result[t].green.back().second, v.second);
					else
						result[t].green.push_back(v);
					maxY = std::max(maxY, v.second);
				}

				if (t > 0)
				{
					alive.assign(data[t - 1].ys.size(), 0);
					for (size_t i = 0; i < d.ys.size(); i++)
						if (aliveNext[i])
							alive[d.parent[i]] = 1;
					aliveNext.swap(alive);
				}
			}
		}
		data.clear();
		data.shrink_to_fit();

		GapScan::ticksScanned = T;
		GapScan::hasScan = T > 0;
		GapScan::scanMs = std::chrono::duration<double, std::milli>(Clock::now() - startTime).count();
		if (!GapScan::hasScan)
			GapScan::lastError = "No valid states found";
		else if (!GapScan::reachedEnd)
			GapScan::lastError = "No state reaches the end (impossible from here, or the limit was hit)";

		freePools();

		if (pl && Settings::get<bool>("player/gap_scan/reset_after", true))
			pl->resetLevel(); // undoes any side effects the simulation left behind
	}

	// Advances the whole frontier by one tick. Returns false when finished.
	bool stepTick(PlayLayer* pl)
	{
		auto& src = frontier;
		std::vector<Candidate> cands;
		cands.reserve(src.size() * 2);
		std::unordered_map<uint64_t, int> seen;
		seen.reserve(src.size() * 2);

		auto& nextPool = (src.empty() || std::find(poolA.begin(), poolA.end(), src[0].obj) != poolA.end()) ? poolB : poolA;
		int slot = 0;
		bool anyAtEnd = false;
		float tickX = 0.f;

		for (auto& f : src)
		{
			for (int a = 0; a < 2; a++)
			{
				bool action = a == 1; // false = release, true = hold
				if (slot >= (int)nextPool.size())
					break;

				PlayerObject* c = nextPool[slot];
				c->spawnFromPlayer(f.obj, false);
				c->m_gravityMod = f.obj->m_gravityMod;
				c->m_yVelocity = f.obj->m_yVelocity;
				c->m_isOnGround = f.obj->m_isOnGround;
				if (f.holding)
					c->pushButton(PlayerButton::Jump);

				resetInteractables(f.obj->getPositionX());
				ShowTrajectory::simulationDead = false;
				GapScan::statesSimulated++;

				pl->checkCollisions(c, dt, false);
				if (ShowTrajectory::simulationDead)
					continue;

				if (action != f.holding)
					action ? c->pushButton(PlayerButton::Jump) : c->releaseButton(PlayerButton::Jump);

				c->update(dt);
				c->updateSpecial(dt);
				c->updateRotation(dt);
				c->setVisible(false);

				if (c->getPositionX() >= levelEnd)
					anyAtEnd = true;
				tickX = c->getPositionX();

				uint64_t k = keyOf(c, action);
				if (seen.count(k))
					continue; // duplicate state: it's already being simulated
				seen[k] = slot;
				cands.push_back({slot, action, f.index, c->getPositionY(), c->m_yVelocity});
				slot++;
			}
		}

		if (cands.empty())
			return false; // everything died

		// Too many states: keep a sample spread across height and speed
		std::vector<Candidate> kept;
		if ((int)cands.size() > cap)
		{
			std::sort(cands.begin(), cands.end(), [](auto& x, auto& y) { return x.y != y.y ? x.y < y.y : x.vy < y.vy; });
			kept.reserve(cap);
			for (int i = 0; i < cap; i++)
				kept.push_back(cands[(size_t)i * cands.size() / cap]);
		}
		else
			kept.swap(cands);

		TickData td;
		td.x = tickX;
		CCRect r = nextPool[kept[0].slot]->getObjectRect();
		td.halfH = r.size.height / 2.f;
		td.ys.reserve(kept.size());
		td.parent.reserve(kept.size());

		frontier.clear();
		for (auto& k : kept)
		{
			frontier.push_back({nextPool[k.slot], k.holding, (uint16_t)td.ys.size()});
			td.ys.push_back(k.y);
			td.parent.push_back(k.parent);
		}
		GapScan::statesUnique += kept.size();
		data.push_back(std::move(td));

		GapScan::progress = levelEnd > 0 ? std::clamp(tickX / levelEnd, 0.f, 1.f) : 0.f;

		if (anyAtEnd)
		{
			GapScan::reachedEnd = true;
			return false;
		}
		return true;
	}

	void Runner::update(float)
	{
		auto pl = PlayLayer::get();
		if (!GapScan::scanning || !pl)
		{
			GapScan::scanning = false;
			CCScheduler::get()->unscheduleUpdateForTarget(this);
			freePools();
			return;
		}

		float budget = Settings::get<float>("player/gap_scan/budget_ms", 30.f);
		int maxTicks = Settings::get<int>("player/gap_scan/max_ticks", 100000);
		auto t0 = Clock::now();

		bool prev = ShowTrajectory::isSimulation;
		ShowTrajectory::isSimulation = true;

		bool more = true;
		while (more && std::chrono::duration<float, std::milli>(Clock::now() - t0).count() < budget)
		{
			more = stepTick(pl) && (int)data.size() < maxTicks;
		}

		ShowTrajectory::isSimulation = prev;
		ShowTrajectory::simulationDead = true;

		if (!more)
			finish();
	}
}

void GapScan::clear()
{
	if (scanning)
		cancel();
	hasScan = false;
	reachedEnd = false;
	progress = 0.f;
	result.clear();
	data.clear();
	path.clear();
	statesSimulated = 0;
	statesUnique = 0;
	ticksScanned = 0;
	maxY = 400.f;
}

void GapScan::cancel()
{
	if (!scanning)
		return;
	scanning = false;
	CCScheduler::get()->unscheduleUpdateForTarget(Runner::get());
	freePools();
	data.clear();
	lastError = "Scan cancelled";
	if (auto pl = PlayLayer::get())
		pl->resetLevel();
}

bool GapScan::start()
{
	clear();
	lastError.clear();

	auto pl = PlayLayer::get();
	if (!pl || !pl->m_player1 || pl->m_player1->m_isDead)
	{
		lastError = "You need to be inside a level (alive)";
		return false;
	}

	cap = std::clamp(Settings::get<int>("player/gap_scan/max_states", 400), 16, 30000);
	res = std::clamp(Settings::get<float>("player/gap_scan/resolution", 0.5f), 0.01f, 10.f);

	dt = ShowTrajectory::frameDt;
	if (dt <= 0.f)
		dt = 60.f / std::max(1.f, Common::getTPS());

	levelEnd = pl->m_levelLength > 0 ? pl->m_levelLength : 1e9f;

	interactables.clear();
	for (auto obj : CCArrayExt<GameObject*>(pl->m_objects))
	{
		if (!obj)
			continue;
		auto t = obj->m_objectType;
		if (t != GameObjectType::Solid && t != GameObjectType::Hazard && t != GameObjectType::AnimatedHazard
			&& t != GameObjectType::Slope && t != GameObjectType::Decoration)
			interactables.push_back(obj);
	}
	std::sort(interactables.begin(), interactables.end(),
		[](GameObject* a, GameObject* b) { return a->getPositionX() < b->getPositionX(); });

	// Two pools of simulated players (current tick / next tick)
	for (int i = 0; i < cap * 2; i++)
	{
		poolA.push_back(makePlayer(pl));
		poolB.push_back(makePlayer(pl));
	}

	poolA[0]->spawnFromPlayer(pl->m_player1, false);
	poolA[0]->m_gravityMod = pl->m_player1->m_gravityMod;
	poolA[0]->m_yVelocity = pl->m_player1->m_yVelocity;
	poolA[0]->m_isOnGround = pl->m_player1->m_isOnGround;
	poolA[0]->setVisible(false);

	TickData first;
	first.x = pl->m_player1->getPositionX();
	first.halfH = pl->m_player1->getObjectRect().size.height / 2.f;
	first.ys.push_back(pl->m_player1->getPositionY());
	first.parent.push_back(0);
	data.push_back(std::move(first));

	bool holding = ShowTrajectory::p1Down;
	if (holding)
		poolA[0]->pushButton(PlayerButton::Jump);
	frontier.push_back({poolA[0], holding, 0});

	startTime = Clock::now();
	scanning = true;
	CCScheduler::get()->scheduleUpdateForTarget(Runner::get(), 0, false);
	return true;
}

void GapScan::resetPath()
{
	path.clear();
}

void GapScan::recordPath(CCPoint pos)
{
	if (!hasScan)
		return;
	if (path.empty() || ccpDistance(path.back(), pos) > 0.5f)
		path.push_back(pos);
	if (path.size() > 200000)
		path.erase(path.begin(), path.begin() + 50000);
}

void GapScan::draw(CCDrawNode* node)
{
	if (!hasScan || !node || result.empty())
		return;

	auto pl = PlayLayer::get();
	if (!pl || !pl->m_player1)
		return;

	float px = pl->m_player1->getPosition().x;
	float x0 = px - Settings::get<float>("player/gap_scan/view_behind", 300.f);
	float x1 = px + Settings::get<float>("player/gap_scan/view_ahead", 700.f);

	auto col = [](const char* key, ccColor4F def) {
		std::string k = key;
		return ccColor4F{
			Settings::get<float>(k + "/r", def.r), Settings::get<float>(k + "/g", def.g),
			Settings::get<float>(k + "/b", def.b), Settings::get<float>(k + "/a", def.a)};
	};
	ccColor4F red = col("player/gap_scan/death_color", {0.9f, 0.15f, 0.15f, 0.45f});
	ccColor4F green = col("player/gap_scan/safe_color", {0.3f, 0.95f, 0.45f, 0.6f});
	ccColor4F blue = {0.1f, 0.55f, 1.f, 0.85f};
	ccColor4F edge = {green.r * 0.45f, green.g * 0.7f, green.b * 0.45f, 1.f};

	// 1) everything red, the entire visible area of the level
	float sx0 = std::max(x0, result.front().x), sx1 = std::min(x1, result.back().x);
	float top = std::max(maxY + 300.f, 90.f + 1200.f);
	if (sx1 > sx0)
	{
		CCPoint bg[4] = {{sx0, 0.f}, {sx0, top}, {sx1, top}, {sx1, 0.f}};
		node->drawPolygon(bg, 4, red, 0.f, red);
	}

	// 2) green corridor
	auto first = std::lower_bound(result.begin(), result.end(), x0, [](const TickDraw& t, float v) { return t.x < v; });
	for (size_t t = first - result.begin(); t < result.size() && result[t].x <= x1; t++)
	{
		float xa = result[t].x;
		float xb = t + 1 < result.size() ? result[t + 1].x : xa + 1.f;
		if (xb < xa) xb = xa + 1.f;
		for (auto& [ya, yb] : result[t].green)
		{
			CCPoint q[4] = {{xa, ya}, {xa, yb}, {xb, yb}, {xb, ya}};
			node->drawPolygon(q, 4, green, 0.f, green);
			// dark outline along the top and bottom edges of the corridor
			node->drawSegment({xa, ya}, {xb, ya}, 0.6f, edge);
			node->drawSegment({xa, yb}, {xb, yb}, 0.6f, edge);
		}
	}

	// 3) your path in blue: a band the height of your hitbox (what your icon swept)
	float half = pl->m_player1->getObjectRect().size.height / 2.f;
	for (size_t i = 0; i + 1 < path.size(); i++)
	{
		if (path[i + 1].x < x0 || path[i].x > x1)
			continue;
		CCPoint a = path[i], b = path[i + 1];
		CCPoint band[4] = {{a.x, a.y - half}, {a.x, a.y + half}, {b.x, b.y + half}, {b.x, b.y - half}};
		node->drawPolygon(band, 4, blue, 0.f, blue);
	}
}
