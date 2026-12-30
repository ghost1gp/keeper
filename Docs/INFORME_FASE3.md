# Informe de la fase 3 (2026-12-29)

Imágenes en `Saved/fase3_tools/informe/` y `Saved/fase3_tools/fotos/`.

## Antes y después

| Qué | Antes | Ahora |
|---|---|---|
| Sombra propia mirando arriba: brillo medio de brazos y arma, sol 25° atrás | 49,6 | 72,7 (71,8 sin sombra propia) |
| Sprint de la MP5 contra el video | 105 px de error | 33 px |
| Congelada al reaparecer | 321-362 ms | 5-8 ms |
| Cuadros de más de 25 ms (12 jugadores, 1080p) | 54 de 1330 | 0 de 3549 |
| Campo de tiro, GPU | 18,3 ms | 14,6 ms |
| Bots en Regular | 24-26 % de puntería | 8,7 %; vida mediana 28 s |
| Armistice, 12 jugadores | 14,6 ms (68 fps) en el editor | 12,2 ms (82 fps) en el paquete |

## Cambios de comportamiento
- Disparar corta el sprint; con el gatillo apretado no se corre. Sprint a disparo: Kastov 210 ms, AR15 180, MP5 110.
- V ya no es golpe: es E o Mouse 5. F1 no vuelve atrás: Esc o F3.
- Las teclas se cambian en Opciones. Se quitaron `Content/_main/inputs/IA_*` e `IMC_Default` (están en git, antes de f8ef2bc).
- Sensibilidad en la escala de MW19. El giro viejo equivale a 17,80 y quedó puesto en las opciones del editor. Los perfiles de MWII/MWIII de
  Ghost usan 10,75 y 10,3. Apuntando se gira 23 % más lento que antes; multiplicador de ADS 1,30 lo devuelve.
- Armas soltadas: duran 60 s; pasar por encima de una igual a la que llevás da sus balas.
- Tumbarse en el aire espera a caer.
- Recargar, inspeccionar, sacar y guardar mueven la vista (62 % de la cámara del clip, medido en el video).

## Corregido de paso
- Cierre al cargar mapas (DEVICE_HUNG): falla de Unreal 5.5 en RTX 30/40, esquivada durante la carga; más de 22 arranques sin cierres. El
  controlador 621.01 de NVIDIA podría resolverla; el instalado es 617.42.
- Error propio: entre 491bbc6 y 854594a los disparos del jugador casi no se oían, por un bus de audio sin padre.
- Después de un slide con W apretada el juego seguía creyendo que corrías.
- El arma en las manos nunca aparecía en la propia sombra del piso.

## Hecho sin referencia: revisar a ojo
- **De memoria, con texturas y sonidos de MW19:** tabla de puntos, cuenta regresiva, pantalla final, pantalla de carga, armado de partida,
  diálogo de salir, aviso de zona y pantalla de cegado/aturdido.
- **Estimaciones propias:** daño 50 y alcance 1,27 m de culatazo y puños; reacción y puntería de bots; puntos de medallas (menos baja 125 y
  primera sangre / quemarropa 25, vistos en video); volúmenes de casi todo lo nuevo; tiempos de los gestos en reposo; curvas del mando;
  movimiento de los blancos y portones; límite fuera de zona 5 s (el script de MW19 dice 3).
- La AR15 esprinta a 6,92 m/s, muy por encima de Kastov (6,1) y MP5 (5,6). Corregido después: `Docs/MOVEMENT_SPEEDS.md`.
- BBQ es de SpecGru según las fuentes; está en KorTac para equilibrar. Scorch, sin confirmar.
- MP5, cuchillo y puños no tienen gestos en reposo: IW no trae versión de subfusil.
- Sprint con cuchillo y puños: las manos asoman un instante por paso, como el clip de MWIII. No hay video para comparar.
- M4 y Kastov: el FOV de cadera quedó en 70; en el video de MW19 la M4 se parece más a 85 (`cg_viewmodelFov 85` para probar).
- El menú no tiene música: lo exportado son trozos de 0,6 s. Tampoco hay voces del locutor.
- King (`mp_m_king`) quedó como nivel completo, sin pulir y con 2 puntos de aparición provisionales.

## Sin probar
- Sonidos nuevos de oído (blancos, portones, recoger y soltar): solo medidos o cargados.
- Campo de tiro en red. Vibración del mando.
- Rendimiento de la versión Shipping (los 82 fps son de la Development).
- Paquete en otra PC.

## Fuentes
- Granadas: https://mein-mmo.de/en/cod-warzone-the-best-grenade-for-every-situation-details-tips-for-use,528565 ·
  https://www.youtube.com/watch?v=E7stg5wlWf4 (tiempos)
- Controles: https://blog.activision.com/call-of-duty/2019-10/Getting-Started-in-Modern-Warfare-Controls-and-Settings ·
  https://blog.activision.com/call-of-duty/2019-10/Getting-Started-in-Modern-Warfare-Controls-and-Settings-PC
- Sensibilidad: https://steamdb.com/en/tools/sens-converter/call-of-duty ·
  https://gamingpromax.com/tools/sensitivity-converter/modern-warfare-2019/ ·
  https://www.mouse-sensitivity.com/n/call-of-duty-modern-warfare-2019-warzone/
- Giro del mando (dvars de MW2): https://www.se7ensins.com/forums/threads/mw2-vars.1870610/
- Operadores: https://www.callofduty.com/guides/multiplayer-pre-game/call-of-duty-modern-warfare-iii-play-multiplayer-operators-factions-guide ·
  https://www.ginx.tv/en/full-operators-list · https://gameranx.com/?p=478500 ·
  https://www.pcgamer.com/call-of-duty-modern-warfare-3-operators-unlock
- Cierre de Unreal: https://forums.unrealengine.com/t/gpu-hang-probably-another-nodeandclustercull-issue/2655968 ·
  https://forums.unrealengine.com/t/5-5-gpu-crash-device-hung-nodeandclustercull-recommended-action/2649934
