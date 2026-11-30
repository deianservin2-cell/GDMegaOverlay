#include "Common.h"
#include "Settings.hpp"

#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

class $modify(HardStreak)
{
	void updateStroke(float dt)
	{
		if (Settings::get<bool>("player/trail/enabled", false))
		{
			float trailSize = Settings::get<float>("player/trail/size", 1.f);
			this->m_pulseSize = trailSize;

			if (Settings::get<bool>("player/trail/color/enabled", false))
			{
				float trailColor[3]{
					Settings::get<float>("player/trail/color/r", 1.f),
					Settings::get<float>("player/trail/color/g", 1.f),
					Settings::get<float>("player/trail/color/b", 1.f)
				};

				this->setColor({
					(GLubyte)(trailColor[0] * 255),
					(GLubyte)(trailColor[1] * 255),
					(GLubyte)(trailColor[2] * 255)}
				);
			}
		}

		HardStreak::updateStroke(dt);
	}
};

class $modify(PlayLayer)
{
	struct Fields {
		geode::Patch* AnticheatPatch = nullptr;
	};

	void resetLevel()
	{
		bool instantComplete = Settings::get<bool>("level/instant_complete", false);

		PlayLayer::resetLevel();

		if (instantComplete)
		{
			// NOTA: el parche original usaba la dirección 0x2DDC03 de 2.204.
			// En 2.2091 esa dirección es incorrecta, así que se omite el parche.
			this->playPlatformerEndAnimationToPos({ .0f, 105.f }, true);
		}
	}
};
