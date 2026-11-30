#include "SafeMode.h"

#include <Geode/modify/EndLevelLayer.hpp>

#include <Geode/Utils.hpp>
#include <Geode/platform/windows.hpp>

#include <Geode/Geode.hpp>

#include "../util.hpp"
#include "../Settings.hpp"

#include "Common.h"

using namespace geode::prelude;
using namespace SafeMode;

class $modify(EndLevelLayer)
{
	void customSetup()
	{
		EndLevelLayer::customSetup();

		if (
			!Settings::get<bool>("level/safe_mode/enabled") ||
			!Settings::get<bool>("level/safe_mode/endscreen_enabled")
			) return;

		auto layer = reinterpret_cast<CCLayer*>(this->getChildren()->objectAtIndex(0));
		CCLabelBMFont* endScreenMessageLabel = nullptr;
		TextArea* endScreenTextArea = nullptr;


		CCObject* object;
		for (auto object : CCArrayExt<CCObject*>(layer->getChildren()))
		{
			if (auto textArea = dynamic_cast<TextArea*>(object); textArea)
				endScreenTextArea = textArea;
			else if (
				auto messageLabel = dynamic_cast<CCLabelBMFont*>(object);
				messageLabel
			) {
				std::string labelText = messageLabel->getString();

				if (
					!labelText.starts_with("Attempts: ") && !labelText.starts_with("Jumps: ") &&
					!labelText.starts_with("Time: ") && !labelText.starts_with("Points: ")
					)
					endScreenMessageLabel = messageLabel;
			}
		}

		// TODO: Create a CCLabelBMFont if both of these are false

		if (endScreenTextArea)
			endScreenTextArea->setString("- Safe Mode -");

		if (endScreenMessageLabel)
			endScreenMessageLabel->setString("- Safe Mode -");
	}
};

void SafeMode::updateAuto()
{
	if (Settings::get<bool>("level/safe_mode/auto", false))
		Mod::get()->setSavedValue<bool>("level/safe_mode/enabled", Common::isCheating);

	updateState();
}

void SafeMode::updateState()
{
	for (auto& patch : patches)
	{
		if (!patch)
			continue;

		if (Settings::get<bool>("level/safe_mode/enabled"))
		{
			if (!patch->isEnabled())
				patch->enable();
		}
		else
		{
			if (patch->isEnabled())
				patch->disable();
		}
	}
}

$execute
{
	// Los offsets de opcodes[] son de GD 2.204 (32 bits). GD 2.2091 es de 64 bits,
	// asi que esas direcciones no sirven: parchearlas corrompe el juego.
	// Se dejan desactivados hasta tener las direcciones de 2.2091 x64.
	log::warn("SafeMode: parches desactivados (offsets de 2.204 no validos en 2.2091 x64)");
}
