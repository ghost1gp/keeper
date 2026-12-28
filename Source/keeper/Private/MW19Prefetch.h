// MW19Prefetch.h
// Windows lee del disco el código de un programa recién cuando se ejecuta por primera vez, de a páginas. Con el motor en un disco mecánico cada
// función nueva costaba una vuelta de disco (11 ms a 5400 rpm) y se notaba: la primera agachada 46 ms, el primer disparo 52, la primera muerte 108 y
// 113 (medido con cg_hitchProbe, 2026-12-28). Acá se lee todo seguido, en un hilo aparte, mientras arranca el juego.
#pragma once

namespace MW19Prefetch
{
	/** Una vez, al arrancar el módulo. */
	void Start();
}
