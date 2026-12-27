# shot_match: comparar un tiro de keeper con el mismo tiro del video

Python 3.12 con opencv, scipy y soundfile. Todo lee y escribe en su propia carpeta: copiarla a una temporal antes de usarla.
La ruta del video está en `trk.py` (`V`). Para el audio, extraer antes la pista del video a `<nombre>.wav`.

| Archivo | Para qué |
|---|---|
| `rec.ps1 -Weapon AR15 -Tag x -Steps "idle 3","fire+rec 0.03","idle+rec 1"` | Graba keeper cuadro por cuadro (60 Hz fijos) en `kf\x\00001.png`. Solo se graban los pasos con `+rec`. |
| `trk.py` | Sigue el arma en pantalla (posición, escala, giro) en el video (`vid`) o en keeper (`kf`). |
| `kt.py <tag> ka\|arads\|hip <cuadro de reposo> <desde> <hasta> <paso>` | Tabla por cuadro de una captura. |
| `blink.py <tag>...` | Busca cosas que aparecen un solo cuadro (así salió el cargador que parpadeaba). El fogonazo también da alto. |
| `match2.py <wav> <umbral> <arma>` | Encuentra cada tiro y qué wav original y tono sonó. |
| `full.py <wav> <escena> <arma> ads\|hip <patrón de aire> <t0> <t1>` | Separa cada tiro en capas con su ganancia y retardo. |
| `recs.ps1 -Weapon -Tag -Fits <escenas> -Pose ads\|hip` | Graba el audio de keeper con el mismo calendario de tiros que el video. |
| `cmpk.py <escenas ref> <escenas keeper> <recorte>` | Diferencia en dB por ventana y banda, con el mismo recorte y AAC del video. || `swp.ps1 -W AR15 -Tag x -Sets "cvar v;cvar v",...` + `swr.py x "nombre\|nombre" [ndirs]` | Miras caminando apuntando: graba y sigue aro y poste **sobre la imagen** (`gap.py`). Si cambian los materiales, la plantilla sale de una captura nueva (línea `imread` de `swr.py`). |
