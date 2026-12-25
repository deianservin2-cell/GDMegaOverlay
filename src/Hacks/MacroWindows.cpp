#include "MacroWindows.h"
#include "ShowTrajectory.h"
#include "GapScan.h"
#include "SimPool.h"
#include "../Common.h"
#include "../Settings.hpp"
#include "../Macrobot/Macrobot.h"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>
#include <fstream>
#include <iterator>
#include <filesystem>
#include <cstring>
#include <portable-file-dialogs.h>

using namespace geode::prelude;

namespace
{
	using Clock = std::chrono::steady_clock;

	struct In
	{
		int frame;
		bool down;
	};

	// Player state at the start of a tick (data, not a PlayerObject)
	struct Snap
	{
		SimPool::State state;
		int tick = -1;
	};

	std::vector<In> inputs;         // only player 1 jump inputs, sorted
	std::vector<In> fileInputs;     // inputs from the loaded .gdr2 (if any)
	bool useFile = false;

	// ---- GDR2 reader (official GDReplayFormat v2 format) ----
	struct Reader
	{
		const std::vector<uint8_t>& d;
		size_t i = 0;
		bool ok = true;
		uint64_t var()
		{
			uint64_t r = 0;
			for (int s = 0; s < 64; s += 7)
			{
				if (i >= d.size()) { ok = false; return r; }
				uint8_t b = d[i++];
				r |= (uint64_t)(b & 0x7F) << s;
				if (!(b & 0x80)) break;
			}
			return r;
		}
		std::string str()
		{
			size_t n = (size_t)var();
			if (i + n > d.size()) { ok = false; return {}; }
			std::string v(d.begin() + i, d.begin() + i + n);
			i += n;
			return v;
		}
		void skip(size_t n) { if (i + n > d.size()) { ok = false; i = d.size(); } else i += n; }
		template <typename T> T raw() // big endian
		{
			T v{};
			if (i + sizeof(T) > d.size()) { ok = false; return v; }
			uint8_t buf[sizeof(T)];
			for (size_t k = 0; k < sizeof(T); k++) buf[k] = d[i + sizeof(T) - 1 - k];
			std::memcpy(&v, buf, sizeof(T));
			i += sizeof(T);
			return v;
		}
	};
	std::vector<Snap> ring;         // last N+1 ticks of the replay
	std::vector<GameObject*> interactables;
	PlayerObject* replay = nullptr; // = ShowTrajectory::player1, follows the macro exactly
	PlayerObject* test = nullptr;   // = ShowTrajectory::player2, used for each test
	bool replayHolding = false;
	int replayTick = 0;
	size_t nextInput = 0;   // next input the replay will apply
	size_t current = 0;     // input being analyzed
	int job = -1;           // offset index being tested (-1 = not analyzing any)
	std::vector<char> safe; // result of each offset of the current input
	std::vector<float> offsets;

	int N = 12;        // ticks back/forward to test
	int K = 80;        // sub-steps per tick
	int H = 240;       // ticks to simulate after the input to confirm survival
	float dt = 0.25f;
	int endTick = 0;
	int startTick = 0; // first tick with a saved snapshot
	Clock::time_point startTime;

	class Runner : public CCNode
	{
	public:
		static Runner* get()
		{
			static Runner* r = nullptr;
			if (!r) { r = new Runner(); r->init(); }
			return r;
		}
		void update(float) override;
	};

	void freePlayers()
	{
		// the players belong to Show Trajectory: nothing is destroyed, only hidden
		if (replay) replay->setVisible(false);
		if (test) test->setVisible(false);
		replay = nullptr;
		test = nullptr;
		ring.clear();
	}

	void resetInteractables(float x)
	{
		auto it = std::lower_bound(interactables.begin(), interactables.end(), x - 90.f,
			[](GameObject* o, float v) { return o->getPositionX() < v; });
		for (; it != interactables.end() && (*it)->getPositionX() < x + 90.f; ++it)
		{
			(*it)->m_isActivated = false;
			if (auto e = typeinfo_cast<EnhancedGameObject*>(*it))
			{
				e->m_activated = false;
				e->m_activatedByPlayer1 = false;
				e->m_activatedByPlayer2 = false;
			}
		}
	}

	void physics(PlayerObject* p, float step)
	{
		p->update(step);
		p->updateSpecial(step);
		p->updateRotation(step);
		p->setVisible(false);
	}

	void applyInput(PlayerObject* p, bool down)
	{
		down ? p->pushButton(PlayerButton::Jump) : p->releaseButton(PlayerButton::Jump);
	}

	// Advances one tick. movedIdx = moved input (-1 = none), movedAt = its new time in ticks.
	// Returns false if it dies.
	bool tick(PlayLayer* pl, PlayerObject* p, int t, int movedIdx, double movedAt)
	{
		resetInteractables(p->getPositionX());
		ShowTrajectory::simulationDead = false;
		pl->checkCollisions(p, dt, false);
		if (ShowTrajectory::simulationDead)
			return false;

		// original inputs for this tick (except the moved one)
		auto it = std::lower_bound(inputs.begin(), inputs.end(), t, [](const In& a, int v) { return a.frame < v; });
		for (; it != inputs.end() && it->frame == t; ++it)
			if ((int)(it - inputs.begin()) != movedIdx)
				applyInput(p, it->down);

		// moved input: if it lands inside this tick, the tick is split in two (sub-frame)
		if (movedIdx >= 0 && movedAt >= t && movedAt < t + 1)
		{
			float f = (float)(movedAt - t);
			if (f > 0.0001f)
				physics(p, dt * f);
			applyInput(p, inputs[movedIdx].down);
			physics(p, dt * (1.f - f));
		}
		else
			physics(p, dt);

		return true;
	}

	// Simulates input `idx` moved by `off` ticks from the snapshot. true = survives.
	bool testOffset(PlayLayer* pl, const Snap& snap, int idx, float off)
	{
		SimPool::restore(test, snap.state);
		double movedAt = inputs[idx].frame + off;
		int last = std::min(endTick, inputs[idx].frame + H);
		for (int t = snap.tick; t <= last; t++)
		{
			MacroWindows::simulations++;
			if (!tick(pl, test, t, idx, movedAt))
				return false;
		}
		return true;
	}

	// tick the tests of an input start from (needs a saved snapshot)
	int fromTick(int idx)
	{
		return std::max({startTick, inputs[idx].frame - N, replayTick - (int)ring.size() + 2});
	}

	void prepareOffsets(int idx)
	{
		// can't cross the previous or next input
		float lo = (float)-N, hi = (float)N;
		if (idx > 0) lo = std::max(lo, (float)(inputs[idx - 1].frame - inputs[idx].frame) + 1.f / K);
		if (idx + 1 < (int)inputs.size()) hi = std::min(hi, (float)(inputs[idx + 1].frame - inputs[idx].frame) - 1.f / K);
		// and not before the oldest saved snapshot
		lo = std::max(lo, (float)(fromTick(idx) - inputs[idx].frame));

		offsets.clear();
		for (int j = (int)std::ceil(lo * K); j <= (int)std::floor(hi * K); j++)
			offsets.push_back((float)j / K);
		safe.assign(offsets.size(), 0);
	}

	void finishInput(int idx)
	{
		MacroWindows::InputResult r;
		r.frame = inputs[idx].frame;
		r.down = inputs[idx].down;
		r.pos = replay->getPosition();

		// contiguous range of safe offsets that contains 0
		int zero = -1;
		for (size_t i = 0; i < offsets.size(); i++)
			if (std::abs(offsets[i]) < 0.5f / K) zero = (int)i;

		if (zero < 0 || !safe[zero])
			r.desync = true;
		else
		{
			int a = zero, b = zero;
			while (a > 0 && safe[a - 1]) a--;
			while (b + 1 < (int)safe.size() && safe[b + 1]) b++;
			r.exactWindow = (float)(b - a + 1) / K;
			for (int i = a; i <= b; i++)
				if (std::abs(offsets[i] - std::round(offsets[i])) < 0.5f / K)
					r.window++;
		}
		MacroWindows::results.push_back(r);
	}

	void finish()
	{
		MacroWindows::analyzing = false;
		MacroWindows::hasResult = !MacroWindows::results.empty();
		MacroWindows::elapsedMs = std::chrono::duration<double, std::milli>(Clock::now() - startTime).count();
		CCScheduler::get()->unscheduleUpdateForTarget(Runner::get());
		freePlayers();
		if (auto pl = PlayLayer::get())
			pl->resetLevel();
	}

	Snap& snapAt(int t) { return ring[t % ring.size()]; }

	void Runner::update(float)
	{
		auto pl = PlayLayer::get();
		if (!MacroWindows::analyzing || !pl)
		{
			MacroWindows::analyzing = false;
			CCScheduler::get()->unscheduleUpdateForTarget(this);
			freePlayers();
			return;
		}

		float budget = Settings::get<float>("frame_counter/analyze_budget_ms", 30.f);
		auto t0 = Clock::now();

		bool prevSim = ShowTrajectory::isSimulation, prevScan = GapScan::scanning;
		ShowTrajectory::isSimulation = true;
		GapScan::scanning = true; // allows portals/orbs/pads inside the simulation

		while (std::chrono::duration<float, std::milli>(Clock::now() - t0).count() < budget)
		{
			if (job >= 0)
			{
				// testing offsets of the current input
				int idx = (int)current;
				int from = fromTick(idx);
				safe[job] = testOffset(pl, snapAt(from), idx, offsets[job]);
				job++;
				if (job >= (int)offsets.size())
				{
					finishInput(idx);
					job = -1;
					current++;
				}
				continue;
			}

			if (current >= inputs.size() || replayTick > endTick)
			{
				ShowTrajectory::isSimulation = prevSim;
				GapScan::scanning = prevScan;
				finish();
				return;
			}

			// save snapshot of this tick (before anything else, so the
			// inputs of this same tick have a state to start from)
			auto& s = snapAt(replayTick);
			if (s.tick != replayTick)
			{
				s.state = SimPool::capture(replay, replayHolding);
				s.tick = replayTick;
			}

			// the replay reached the next input: analyze it before applying it
			if (replayTick == inputs[current].frame && current == nextInput)
			{
				prepareOffsets((int)current);
				nextInput++;
				if (offsets.empty())
				{
					// no room to move it (inputs stuck together): it isn't counted
					MacroWindows::InputResult r;
					r.frame = inputs[current].frame;
					r.down = inputs[current].down;
					r.pos = replay->getPosition();
					r.desync = true;
					MacroWindows::results.push_back(r);
					current++;
				}
				else
					job = 0;
				continue;
			}

			// keep track of whether it is holding
			for (auto& in : inputs)
				if (in.frame == replayTick) replayHolding = in.down;

			if (!tick(pl, replay, replayTick, -1, 0))
			{
				MacroWindows::lastError = "The macro dies in the simulation (desync) at tick " + std::to_string(replayTick);
				ShowTrajectory::isSimulation = prevSim;
				GapScan::scanning = prevScan;
				finish();
				return;
			}
			replayTick++;
			// skip inputs from other ticks already passed (e.g. several in the same tick)
			while (nextInput < inputs.size() && inputs[nextInput].frame < replayTick && nextInput < current)
				nextInput++;
		}

		MacroWindows::progress = inputs.empty() ? 1.f : (float)current / inputs.size();
		ShowTrajectory::isSimulation = prevSim;
		GapScan::scanning = prevScan;
		ShowTrajectory::simulationDead = true;
	}
}

bool MacroWindows::loadGdr2(const std::string& path)
{
	std::ifstream f(std::filesystem::path(reinterpret_cast<const char8_t*>(path.c_str())), std::ios::binary); // UTF-8 path (accents)
	if (!f)
	{
		lastError = "Could not open the file";
		return false;
	}
	std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	if (data.size() < 4 || std::memcmp(data.data(), "GDR", 3) != 0)
	{
		lastError = "Not a valid .gdr2 file";
		return false;
	}

	Reader r{data, 3};
	uint64_t version = r.var();
	std::string tag = r.str();
	std::string author = r.str();
	r.str(); // description
	float duration = r.raw<float>();
	r.var(); // gameVersion
	double fps = r.raw<double>();
	r.var(); r.var(); r.var(); // seed, coins, ldm
	bool platformer = r.var() != 0;
	std::string bot = r.str();
	r.var(); // bot version
	r.var(); // level id
	std::string level = r.str();
	r.skip((size_t)r.var()); // extension
	uint64_t deaths = r.var();
	for (uint64_t k = 0; k < deaths && r.ok; k++) r.var();
	uint64_t total = r.var();
	uint64_t p1Left = r.var();

	if (!r.ok || version != 2)
	{
		lastError = "Unsupported .gdr2 format (version " + std::to_string(version) + ")";
		return false;
	}

	fileInputs.clear();
	uint64_t prev = 0;
	while (r.i < data.size() && r.ok)
	{
		uint64_t packed = r.var();
		uint64_t delta; int button; bool down;
		if (platformer) { delta = packed >> 3; button = (int)((packed >> 1) & 3); down = packed & 1; }
		else { delta = packed >> 1; button = 1; down = packed & 1; }
		if (!tag.empty())
			r.skip((size_t)r.var()); // input extension
		bool player2 = p1Left == 0;
		uint64_t frame = prev + delta;
		if (button == 1 && !player2)
			fileInputs.push_back({(int)frame, down});
		prev = frame;
		if (p1Left > 0 && --p1Left == 0)
			prev = 0;
	}
	std::stable_sort(fileInputs.begin(), fileInputs.end(), [](const In& a, const In& b) { return a.frame < b.frame; });

	useFile = !fileInputs.empty();
	if (!useFile)
	{
		lastError = "The file has no player 1 jump inputs";
		return false;
	}
	if (std::abs(fps - Common::getTPS()) > 0.5)
		lastError = "Warning: the replay is at " + std::to_string((int)fps) + " TPS and the game at " + std::to_string((int)Common::getTPS());
	else
		lastError.clear();

	char buf[256];
	snprintf(buf, sizeof(buf), "%s | %s | %s | %.1fs | %d inputs",
		level.c_str(), author.c_str(), bot.c_str(), duration, (int)fileInputs.size());
	loadedInfo = buf;
	(void)total;
	return true;
}

bool MacroWindows::openFileDialog()
{
	auto res = pfd::open_file("Choose replay", "", {"GD Replay", "*.gdr2 *.gdr", "All", "*"}).result();
	if (res.empty())
		return false;
	return loadGdr2(res[0]);
}

void MacroWindows::clear()
{
	if (analyzing)
		cancel();
	results.clear();
	hasResult = false;
	progress = 0.f;
	simulations = 0;
}

void MacroWindows::cancel()
{
	if (!analyzing)
		return;
	analyzing = false;
	CCScheduler::get()->unscheduleUpdateForTarget(Runner::get());
	freePlayers();
	lastError = "Analysis cancelled";
	if (auto pl = PlayLayer::get())
		pl->resetLevel();
}

bool MacroWindows::start()
{
	clear();
	lastError.clear();

	auto pl = PlayLayer::get();
	if (!pl || !pl->m_player1)
	{
		lastError = "You need to be inside the level";
		return false;
	}

	inputs.clear();
	if (useFile)
		inputs = fileInputs; // the .gdr2 the player loaded
	else
		for (auto& a : Macrobot::macro.inputs)
			if (a.button == 1 && !a.player2)
				inputs.push_back({(int)a.frame, a.down});
	std::stable_sort(inputs.begin(), inputs.end(), [](const In& a, const In& b) { return a.frame < b.frame; });
	if (inputs.empty())
	{
		lastError = "Load a .gdr2 first (or a macro in Macrobot)";
		return false;
	}

	N = std::clamp(Settings::get<int>("frame_counter/analyze_range", 12), 1, 60);
	K = std::clamp(Settings::get<int>("frame_counter/analyze_substeps", 80), 1, 1000);
	H = std::clamp(Settings::get<int>("frame_counter/analyze_horizon", 120), 10, 5000);
	dt = ShowTrajectory::frameDt;
	if (dt <= 0.f)
		dt = 60.f / std::max(1.f, Common::getTPS());
	endTick = inputs.back().frame + H;

	interactables.clear();
	for (auto obj : CCArrayExt<GameObject*>(pl->m_objects))
	{
		if (!obj) continue;
		auto t = obj->m_objectType;
		if (t != GameObjectType::Solid && t != GameObjectType::Hazard && t != GameObjectType::AnimatedHazard
			&& t != GameObjectType::Slope && t != GameObjectType::Decoration)
			interactables.push_back(obj);
	}
	std::sort(interactables.begin(), interactables.end(),
		[](GameObject* a, GameObject* b) { return a->getPositionX() < b->getPositionX(); });

	replay = ShowTrajectory::player1;
	test = ShowTrajectory::player2;
	if (!replay || !test)
	{
		lastError = "Simulated players missing (re-enter the level)";
		return false;
	}
	ring.assign(N + 2, {});

	replay->spawnFromPlayer(pl->m_player1, false);
	replay->m_gravityMod = pl->m_player1->m_gravityMod;
	replay->m_yVelocity = pl->m_player1->m_yVelocity;
	replay->m_isOnGround = pl->m_player1->m_isOnGround;
	replay->setVisible(false);
	test->spawnFromPlayer(pl->m_player1, false);
	test->setVisible(false);
	replayHolding = false;
	replayTick = (int)std::lround(pl->m_gameState.m_levelTime * Common::getTPS()); // same count as Macrobot
	startTick = replayTick;
	nextInput = 0;
	current = 0;
	job = -1;
	// inputs before the current tick can't be analyzed: skip them
	while (current < inputs.size() && inputs[current].frame < replayTick)
	{
		replayHolding = inputs[current].down;
		current++;
		nextInput++;
	}
	if (replayHolding)
		replay->pushButton(PlayerButton::Jump);

	startTime = Clock::now();
	analyzing = true;
	CCScheduler::get()->scheduleUpdateForTarget(Runner::get(), 0, false);
	return true;
}
