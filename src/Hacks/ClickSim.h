#pragma once

class GJBaseGameLayer;

// Motor comun de simulacion: predice si el jugador sobrevive segun cuando se pulse o se suelte el boton.
namespace ClickSim
{
	struct Plan
	{
		bool startHeld = false; // el boton ya esta apretado al empezar
		int pressAt = -1;       // paso en el que se pulsa (-1 = nunca)
		int releaseAt = -1;     // paso en el que se suelta (-1 = nunca)
	};

	// true mientras el mod reenvia un clic/soltada propios, para que ningun otro hack los intercepte.
	inline bool injecting = false;

	float getGameFPS();
	int getMaxFrames();    // min(60, FPS del juego)
	int stepsPerFrame();   // pasos de fisica por frame

	// Simula hacia delante. Devuelve el paso en el que muere, o -1 si sobrevive los 'horizon' pasos.
	// En dual (un solo jugador) se simulan los dos jugadores y se devuelve la peor muerte.
	int simulate(GJBaseGameLayer* layer, bool player1, const Plan& plan, int horizon);

	inline bool survives(GJBaseGameLayer* layer, bool player1, const Plan& plan, int horizon)
	{
		return simulate(layer, player1, plan, horizon) < 0;
	}

	constexpr int DEFAULT_HORIZON = 60;
}
