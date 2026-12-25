#pragma once

#include <cocos2d.h>
#include <cstdint>
#include <string>

// Accurate Gaps (full level scan):
// Uses the game's own physics. Every tick, from each possible player state it tries
// "hold" and "release", removes states that die, merges duplicates (same height,
// vertical speed and gamemode) and moves on. Works for every gamemode and portal.
// At the end it goes backwards and keeps only the states that reach the end alive.
// Green = survival corridor, red = death, blue = your path.
// The scan is spread across frames so the game doesn't freeze.
namespace GapScan
{
	inline bool scanning = false;
	inline bool hasScan = false;
	inline bool reachedEnd = false;
	inline float progress = 0.f;
	inline uint64_t statesSimulated = 0;
	inline uint64_t statesUnique = 0;
	inline int ticksScanned = 0;
	inline double scanMs = 0;
	inline std::string lastError;

	bool start();  // starts the scan from the current player position (ideally at 0%, paused)
	void cancel();
	void clear();
	void draw(cocos2d::CCDrawNode* node);
	void recordPath(cocos2d::CCPoint pos);
	void resetPath();
}
