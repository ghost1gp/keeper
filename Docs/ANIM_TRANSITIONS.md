# Transiciones de animación de los brazos (ABP_Arms)

Cómo quedó, revisado nodo por nodo con `cg_dumpABP`, que vuelca el grafo al log con la etiqueta `[ABPDUMP]`.

## Orden de capas

1. La máquina de estados **Locomotion** tiene los estados Idle, Walk, Jog, Sprint y SuperSprint. Cada estado es un
   MDA con tres clips (base, pose_l y pose_r).
2. Encima van las acciones (fire, reload, inspect, raise/drop, ADS up/down…) por MDA, los Two Bone IK de las manos y
   el RefPoseConvert.
3. Después va la capa por hueso del brazo izquierdo (Layered blend per bone, desde `j_clavicle_le`), que se usa para
   los gestos.
4. Al final, antes de Output Pose, está el **Dead Blending**: la mezcla inercial de UE 5.5. Recibe las peticiones de
   inercialización de toda la cadena.

## Qué se hace en cada cambio

- **Transiciones de la máquina de estados (las 20):** usan la lógica *Inertialization* con curva Hermite (ease-in/out).
  Duran 0,25 s si entra o sale un sprint o un super sprint, y 0,2 s el resto. Antes eran Standard Blend de 0,2 s; con
  una mezcla estándar, cortar una animación a mitad de camino (disparar o apuntar corriendo) daba tirones.
  El comando `cg_abpBlendPolish [rápido] [largo]` las vuelve a ajustar.
- **Blend Poses by bool (los 3):** usan inercialización con curva Hermite.
- **Acciones del arma:** cada cambio de acción pide 0,2 s de mezcla inercial (`cg_actionInertia`) con curva Hermite.
  Hay dos excepciones: entre tiro y tiro no se mezcla, y las transiciones de locomoción ya traen sus propios clips
  `*_to_*` de IW.
- **El Dead Blending se ajustó desde código.** De fábrica prolonga la velocidad de cada hueso con una vida media de 1 s
  y también extrapola la escala. En cortes rápidos eso podía tirar el brazo fuera de la pantalla, o llevar la escala a 0
  y hacer desaparecer el brazo. Ahora la vida media es de 0,08 s y hay topes de 150 cm/s y 180°/s, todos ajustables con
  `cg_inertia*`. La escala se interpola en línea recta, sin extrapolar.

## Lo que no aplica a los brazos de primera persona

- **Sync groups / sync markers:** sirven para que los pies no patinen entre walk, jog y run. Los brazos de primera
  persona no tienen pies ni ciclo de pasos. Además, cada estado mezcla tres clips de IW (base, pose_l y pose_r) de
  largos distintos, y sincronizarlos por tiempo normalizado deformaría las capas. Los cambios walk, jog y sprint ya
  tienen los clips de transición de IW y la inercialización. Esto sí corresponde al ABP del cuerpo en tercera persona,
  cuando lo hagamos.
- **Upper body vs lower body (layered blend desde la columna):** los brazos no tienen tren inferior. Toda la malla es
  "upper body", y las acciones ya entran encima de la locomoción. La capa por hueso que existe es la del brazo izquierdo
  para los gestos.
