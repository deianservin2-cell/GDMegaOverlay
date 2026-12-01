// Tercera tanda de hacks por hooks (GD 2.2091 x64, sin direcciones fijas).
// Cada uno lee el Setting "patch/<nombre>" que activa la casilla de la ventana.

#include "../Settings.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/CCParticleSystemQuad.hpp>

using namespace geode::prelude;

static bool hackOn3(const char* name)
{
	return Settings::get<bool>(std::string("patch/") + name, false);
}

// No Respawn Blink: sin el efecto de aparicion del jugador al reaparecer.
class $modify(CH3Player, PlayerObject)
{
	void playSpawnEffect()
	{
		if (hackOn3("No Respawn Blink"))
			return;

		PlayerObject::playSpawnEffect();
	}
};

// No Portal Lightning: sin los rayos de los portales.
class $modify(CH3GameLayer, GJBaseGameLayer)
{
	void lightningFlash(CCPoint from, CCPoint to, ccColor3B color, float lineWidth, float duration, int displacement, bool flash, float opacity)
	{
		if (hackOn3("No Portal Lightning"))
			return;

		GJBaseGameLayer::lightningFlash(from, to, color, lineWidth, duration, displacement, flash, opacity);
	}
};

// No Object Pulse: el pulso de la musica se fija en un valor constante solo durante updateVisibility.
class $modify(CH3PlayLayer, PlayLayer)
{
	void updateVisibility(float dt)
	{
		auto fmod = FMODAudioEngine::get();

		if (!hackOn3("No Object Pulse") || !fmod || !m_audioEffectsLayer)
		{
			PlayLayer::updateVisibility(dt);
			return;
		}

		float savedPulse = fmod->m_pulse1;
		float savedScale = m_audioEffectsLayer->m_audioScale;

		fmod->m_pulse1 = 0.7f;
		m_audioEffectsLayer->m_audioScale = 0.7f;

		PlayLayer::updateVisibility(dt);

		fmod->m_pulse1 = savedPulse;
		m_audioEffectsLayer->m_audioScale = savedScale;
	}
};

// No Particles: no se dibuja ningun sistema de particulas (salvo la nieve del menu).
class $modify(CH3Particles, CCParticleSystemQuad)
{
	void draw()
	{
		if (hackOn3("No Particles") && !typeinfo_cast<CCParticleSnow*>(this))
			return;

		CCParticleSystemQuad::draw();
	}
};

// Smooth Editor Trail: la estela del jugador en el editor se dibuja en cada frame.
class $modify(CH3Editor, LevelEditorLayer)
{
	void postUpdate(float dt)
	{
		if (hackOn3("Smooth Editor Trail"))
			m_trailTimer = 69420.f;

		LevelEditorLayer::postUpdate(dt);
	}
};
