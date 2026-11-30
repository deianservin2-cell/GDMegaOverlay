#include "PhysicsBypass.h"
#include "Settings.hpp"
#include "Macrobot/Macrobot.h"
#include <Geode/modify/PlayLayer.hpp>
#include "Common.h"

class $modify(PlayLayer)
{
	bool init(GJGameLevel* p0, bool p1)
	{
		PhysicsBypass::timestamp = p0->m_timestamp;

		return PlayLayer::init(p0, p1);
	}

	void resetLevel()
	{
		PlayLayer::resetLevel();
		PhysicsBypass::calculateTickrate();
	}
};

void PhysicsBypass::calculateTickrate()
{
	float tps = Common::getTPS();
	// NOTA: 0x49D548 es una dirección de 2.204; en 2.2091 apunta a otro lugar.
	// Se deja comentada hasta encontrar la dirección correcta del delta de tiempo.
	// util::Write<float>(base::get() + 0x49D548, 1.f / tps);

	if (PlayLayer::get() && PlayLayer::get()->m_level->m_timestamp > 0)
	{
		float timestampMultiplier = (tps / 240.f);
		PlayLayer::get()->m_level->m_timestamp = PhysicsBypass::timestamp * timestampMultiplier;
		// m_unk1f8 ya no existe en GJGameState (2.2091); se omite el escalado de pasos.
	}
}
