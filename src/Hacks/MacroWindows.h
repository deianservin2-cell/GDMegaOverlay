#pragma once

#include <cocos2d.h>
#include <cstdint>
#include <string>
#include <vector>

// Frame Window Counter from a macro (offline analysis, zero lag while playing):
// Replays the loaded macro with a simulated player. For every click/release, it
// moves that input back and forward in fractions of a tick (e.g. 80 steps per tick
// x 24 ticks = ~2000 simulations per input) and checks whether you still survive.
// The contiguous range around the original input is its frame window.
namespace MacroWindows
{
	struct InputResult
	{
		int frame = 0;          // macro tick
		bool down = true;       // press or release
		cocos2d::CCPoint pos;   // where it happened
		int window = 0;         // valid whole ticks (240 Hz)
		float exactWindow = 0;  // sub-tick precise window (CBF style)
		bool desync = false;    // the original input already dies in the simulation
	};

	inline bool analyzing = false;
	inline bool hasResult = false;
	inline float progress = 0.f;
	inline uint64_t simulations = 0;
	inline double elapsedMs = 0;
	inline std::string lastError;
	inline std::vector<InputResult> results;

	inline std::string loadedInfo; // info about the loaded .gdr2

	bool loadGdr2(const std::string& path); // loads a .gdr2 replay (Eclipse, etc.)
	bool openFileDialog();                  // opens a file picker to choose the .gdr2
	bool start(); // macro loaded, level at 0% and paused
	void cancel();
	void clear();
}
