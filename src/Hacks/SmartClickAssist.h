#pragma once

namespace SmartClickAssist
{
	// FPS a los que corre el juego (los de Settings si estan activados, si no el objetivo de GD).
	float getGameFPS();

	// Maximo de frames de ayuda permitido: nunca mas que los FPS del juego, ni mas de 60.
	int getMaxFrames();

	void drawWindow();
}
