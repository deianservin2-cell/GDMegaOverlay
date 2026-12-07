#pragma once

namespace DeathHeatmap
{
	// Borra todas las muertes guardadas del nivel actual.
	void clearCurrent();
	int getTotalDeaths();
	// Porcentaje aproximado de la zona donde mas moriste (-1 si no hay muertes).
	float getHardestPercent();
}
