#pragma once

#include <cocos2d.h>

class PlayerObject;
class GJBaseGameLayer;

// Frame Gaps / Accurate Gaps:
// Each frame, simulates the player's next action (press if you are not holding,
// release if you are) delayed by 0, 1, 2 ... N physics ticks. Every simulation that
// survives is a valid tick; consecutive valid ticks make up the "frame window".
// Draws the fan of possible trajectories, the safe corridor between them, and a
// counter on top of the player (1F, 2F, ...).
namespace FrameGaps
{
	struct Result
	{
		int window = 0;     // consecutive valid ticks starting from the first valid one
		int firstSafe = -1; // first tick where the action is safe (-1 = none)
		bool release = false;
	};

	inline Result lastP1;
	inline Result lastP2;

	// Frame Window Counter: how many inputs you made with each window (index = ticks, 0 = impossible)
	inline int counts[32] = {};
	inline int totalInputs = 0;
	void resetCounter();
	bool counterEnabled();

	cocos2d::CCDrawNode* getDrawNode();
	cocos2d::CCDrawNode* getScanNode();
	bool enabled();
	void update(GJBaseGameLayer* layer);
	void hide();
}
