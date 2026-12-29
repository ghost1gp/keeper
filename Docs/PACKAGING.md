# Empaquetar el juego (Windows)

`Scripts\package.ps1` compila, cocina y arma. Resultado: `Saved\StagedBuilds\Windows\keeper.exe` (carpeta completa, se puede mover).

| Comando | Para qué |
|---|---|
| `package.ps1` | Development: con consola y comandos `cg_*` |
| `package.ps1 -Rapido` | cocina solo lo que cambió |
| `package.ps1 -Conf Shipping -SoloArmar` | versión final con lo ya cocinado |
| `package.ps1 -Copiar E:\keeper` | además copia el resultado |

## Qué entra
- Mapas: `L_Frontend` (arranque), `proto`, `mp_br_tut` (Armistice), `mp_m_king`; y todo `/Game/_main`. Un mapa nuevo se agrega en
  `Config/DefaultGame.ini` → `MapsToCook`. Lo que se carga por ruta desde el código tiene que estar en `/Game/_main` o en esa lista.
- Los planos del minimapa (`Content/_main/ui/minimap/*.mm`) van como archivos sueltos (`DirectoriesToAlwaysStageAsUFS`).
- Solo DirectX 12. Los sombreadores de DirectX 11 duplicarían tiempo y tamaño.

## Lo que hay que saber
- **Código**: el juego se compila sin editor. `GetActorLabel`, `ADirectionalLight::GetComponent` y `GetDataModel` no existen ahí
  (usar `GetActorNameOrLabel`, `GetLightComponent`, o `WITH_EDITOR`).
- **`-skipbuildeditor`**: RunUAT exige los .pdb de todos los complementos e IWToUE vino compilado sin el suyo. El script compila el
  editor aparte, antes.
- **Avisos esperados al cocinar**: 12 materiales de IW sin textura (nombres sin `MI_`, no se usan) y `NOGConvert.usf is invalid`
  (IWToUE registra su carpeta tarde). No cambian la imagen.
- **Opciones del jugador**: el juego empaquetado las guarda en `keeper\Saved\Config\Windows\GameUserSettings.ini` de su carpeta, no en
  las del editor.
- **Imagen de arranque**: `Content/Splash/Splash.bmp` (`Scripts/match/splash.py`). Icono: `Build/Windows/Application.ico`.

## Primera versión (2026-12-29)
- 28 min la primera vez, casi todo sombreadores; 3,4 GB.
- Menú, partida con bots, pausa, opciones, granadas y reaparición: iguales al editor (diferencia media 0,4-2 de 255 en las imágenes).
- Suites de `Scripts/tests` contra el empaquetado: iguales al editor.
- Armistice, 12 jugadores, 1080p, RTX 3070: 12,2 ms por cuadro (82 fps), p99 17,1 ms, ningún cuadro de más de 25 ms. En el editor
  (`-game`): 14,6 ms (68 fps), p99 19,8.
- Arranque hasta el menú: 27-33 s desde el disco mecánico.

## Segunda versión (2026-12-29, con el sprint nuevo)
- Development, `-Rapido`: unos 25 min. Shipping con lo ya cocinado (`-Conf Shipping -SoloArmar`): unos 9 min; 3,5 GB.
- Hasta el menú y cerrar: 34 s la primera vez desde el disco mecánico, 9 s desde un SSD (copia recién hecha), 7-8 s con todo en memoria.
- Disparos y recargas de las tres armas a 0,3 dB o menos del editor. Dos jugadores en red, campo de tiro y partida: bien.
- Shipping probado sin consola, manejando la ventana con teclas: imagen de arranque, menú, partida con bots, pausa. El primer arranque abre
  en pantalla completa sin bordes a la resolución del escritorio.
- **Shipping guarda las opciones en `%LOCALAPPDATA%\keeper\Saved`** (Development, en `keeper\Saved` de su carpeta). Las del editor no se copian.
