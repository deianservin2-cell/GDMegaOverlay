#pragma once

#include <Geode/Geode.hpp>
#include <vector>

// Pool of simulated players, shared by GapScan and MacroWindows.
// IMPORTANT: they are NEVER destroyed during the level. Parts of a PlayerObject
// (trails, wave streak, particles) get registered in the level's batch nodes; if
// you remove/release the player, the game crashes on the next draw
// (CCSpriteBatchNode::swap). That's why they are only hidden and reused, the same
// as Show Trajectory does. When you enter a new level, the old ones go away with
// their PlayLayer.
namespace SimPool
{
	inline std::vector<PlayerObject*> pool;
	inline PlayLayer* owner = nullptr;

	inline PlayerObject* get(PlayLayer* pl, size_t index)
	{
		if (pl != owner)
		{
			pool.clear(); // belonged to the previous level (already destroyed with it)
			owner = pl;
		}
		while (pool.size() <= index)
		{
			auto p = PlayerObject::create(1, 1, pl, pl, true);
			p->setVisible(false);
			pl->m_objectLayer->addChild(p); // the layer keeps it alive until the level ends
			pool.push_back(p);
		}
		pool[index]->setVisible(false);
		return pool[index];
	}

	inline void hideAll()
	{
		for (auto p : pool)
			if (p) p->setVisible(false);
	}
}
