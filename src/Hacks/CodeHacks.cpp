// Hacks de res/hacks/player.json y level.json reimplementados con hooks de Geode
// (sin direcciones fijas, validos para GD 2.2091 x64).
// Cada hack lee el Setting "patch/<nombre>" que activa la casilla de la ventana.

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/ShaderLayer.hpp>

using namespace geode::prelude;

static bool hackOn(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// NoClip: se ejecuta lo mas cerca posible de la funcion original, para que Labels
// ("noclip dead") pueda apagar el setting temporalmente antes de llegar aqui.
class $modify(NoClipPlayLayer, PlayLayer)
{
	static void onModify(auto& self)
	{
		(void)self.setHookPriority("PlayLayer::destroyPlayer", geode::Priority::Last);
	}

	void destroyPlayer(PlayerObject* player, GameObject* object)
	{
		if (hackOn("NoClip"))
			return;

		PlayLayer::destroyPlayer(player, object);
	}
};

class $modify(CodeHacksPlayerObject, PlayerObject)
{
	void playDeathEffect()
	{
		if (hackOn("No Death Effect"))
			return;

		PlayerObject::playDeathEffect();
	}

	void playSpiderDashEffect(cocos2d::CCPoint from, cocos2d::CCPoint to)
	{
		if (hackOn("No Spider Dash"))
			return;

		PlayerObject::playSpiderDashEffect(from, to);
	}

	void toggleGhostEffect(GhostType type)
	{
		if (hackOn("No Ghost Trail"))
			type = GhostType::Disabled;

		PlayerObject::toggleGhostEffect(type);
	}
};

class $modify(CodeHacksShaderLayer, ShaderLayer)
{
	void visit()
	{
		if (hackOn("No Shaders"))
		{
			CCNode::visit();
			return;
		}

		ShaderLayer::visit();
	}
};
