// Septima tanda: Place Over por hook (GD 2.2091 x64).

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>

using namespace geode::prelude;

// Place Over: EditorUI::onCreateObject llama a typeExistsAtPosition y, si ya hay un objeto igual en esa
// posicion, no crea el nuevo. Aqui siempre se responde "no existe".
class $modify(CH7Editor, LevelEditorLayer)
{
	bool typeExistsAtPosition(int objectID, CCPoint position, bool flipX, bool flipY, float rotation)
	{
		if (Settings::get<bool>("patch/Place Over", false))
			return false;

		return LevelEditorLayer::typeExistsAtPosition(objectID, position, flipX, flipY, rotation);
	}
};
