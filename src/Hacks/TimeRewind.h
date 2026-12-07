#pragma once

namespace TimeRewind
{
	// true mientras se mantiene la tecla y el tiempo esta retrocediendo.
	bool isRewinding();
	// Cuantos segundos hay guardados ahora mismo para rebobinar.
	float getBufferedSeconds();
}
