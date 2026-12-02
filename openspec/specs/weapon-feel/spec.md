# weapon-feel Specification

## Purpose

Define la respuesta visual de cada arma al disparar y al moverse (arma en pantalla y cámara): resortes, golpes por tiro,
peso al girar, respiración y hundimiento de la mira, con valores propios de cada arma y sin cambiar la dirección de la
mira que da el retroceso mecánico.

## Requirements

### Requirement: Lo visual no mueve la mira
Los resortes del arma en pantalla, el golpe de cámara por tiro y el roll de cámara SHALL no cambiar la dirección de la
mira del jugador (la que mueve el retroceso mecánico).

#### Scenario: Golpe de cámara sin desvío
- **WHEN** se dispara un tiro aislado y los resortes visuales vuelven al reposo
- **THEN** la dirección de la mira es la que dejó el retroceso mecánico, sin aporte de los resortes visuales

### Requirement: Impulso por bala sobre el arma en pantalla
Cada tiro SHALL empujar el arma en pantalla hacia atrás y un poco arriba, y girarla (cabeceo arriba, giro lateral de una
tabla armada al empezar cada ráfaga y roll al azar), con magnitudes propias del arma para cadera y para ADS. El arma SHALL
volver sola al reposo con la frecuencia y la amortiguación de resorte del arma.

#### Scenario: ADS más contenido que cadera
- **WHEN** la M4 dispara un tiro en cadera y otro en ADS
- **THEN** el empuje hacia atrás es de ~1,2 cm en cadera y ~0,45 cm en ADS, y en los dos casos el arma vuelve al reposo

#### Scenario: Ráfaga acumulada
- **WHEN** los tiros llegan antes de que el resorte vuelva al reposo
- **THEN** los impulsos se suman y la variación entre balas sale de esa suma

### Requirement: Fulcro según el modo
En cadera el arma en pantalla SHALL girar alrededor del hombro. En ADS SHALL girar alrededor del poste delantero de la
mira, así el poste casi no se mueve y el alza trasera se mueve más.

#### Scenario: Poste estable en ADS
- **WHEN** la M4 dispara en automático en ADS
- **THEN** el poste delantero no se aleja más de 10 px (1080p) del centro de la pantalla y el alza trasera se mueve más que el poste

### Requirement: Hundimiento de la mira en ráfaga ADS
En ADS cada tiro SHALL bajar la mira un ángulo definido por el arma, hasta un máximo del arma. Al soltar el gatillo SHALL
volver al centro con la constante de tiempo del arma.

#### Scenario: Hundimiento de la M4
- **WHEN** la M4 dispara una ráfaga larga en ADS
- **THEN** el poste delantero baja ~10 px (1080p) como máximo y vuelve al centro al soltar el gatillo

#### Scenario: Valores de otra arma
- **WHEN** otra arma define un máximo de hundimiento distinto
- **THEN** su mira baja hasta ese máximo y no hasta el de la M4

### Requirement: Golpe de cámara por tiro
Cada tiro SHALL dar a la cámara un golpe propio del arma (cabeceo y giro lateral al azar) que vuelve con la frecuencia y
la amortiguación de resorte del arma, con una escala aparte para cadera.

#### Scenario: Golpe de la M4 en ADS
- **WHEN** la M4 dispara un tiro en ADS
- **THEN** la cámara salta ~0,35° arriba y hasta ~0,45° de costado en el cuadro del tiro, y vuelve con una pasada de ~50 %

### Requirement: Peso del arma al girar
Al girar la cámara el arma en pantalla SHALL quedarse atrás y, al frenar, pasarse un poco y volver, con la frecuencia y
la amortiguación del arma. La cámara SHALL inclinarse hacia el lado del giro en proporción a la velocidad de giro, con
tope y frecuencia del arma, casi nada en ADS.

#### Scenario: Arma más pesada
- **WHEN** un arma tiene una frecuencia de atraso menor que otra y se gira igual con las dos
- **THEN** la de frecuencia menor se queda más atrás y tarda más en volver

### Requirement: Respiración
En reposo el arma en pantalla SHALL moverse con una respiración propia del arma (amplitud, ritmo y escala en ADS), que
SHALL bajar en ADS y al moverse.

#### Scenario: Menos respiración en ADS
- **WHEN** un arma con escala de respiración en ADS de 0,25 pasa de cadera a ADS quieta
- **THEN** la amplitud de la respiración baja a la cuarta parte

### Requirement: El codo absorbe la compresión
Cuando el retroceso empuja el arma hacia el cuerpo, el codo de apoyo SHALL abrirse y bajar en proporción al empuje y a
la escala del arma, sin que la mano se despegue del guardamanos.

#### Scenario: Mano pegada en ráfaga
- **WHEN** se dispara en automático en cadera
- **THEN** el codo izquierdo se mueve con cada tiro y la mano sigue sobre el guardamanos

### Requirement: Animación de disparo en ADS
En ADS, una fracción del movimiento de la mira que trae la animación de disparo, definida por el arma, SHALL cancelarse.
El resto de la animación (cerrojo, cargador, dedos) SHALL reproducirse entero.

#### Scenario: Cancelación parcial
- **WHEN** un arma con fracción 0,35 dispara en ADS
- **THEN** la mira se mueve el 65 % de lo que la movería la animación sola y el cerrojo se anima completo

### Requirement: Igual a cualquier cuadros por segundo
Los resortes visuales SHALL dar el mismo movimiento a 60 y a 144 fps y SHALL no volverse inestables ante un cuadro muy
largo.

#### Scenario: Enganche
- **WHEN** un cuadro dura 200 ms en medio de una ráfaga
- **THEN** ni el arma ni la cámara salen disparadas y siguen volviendo al reposo

### Requirement: Mezcla al cambiar de arma
Al cambiar de arma todos los parámetros visuales SHALL ir hacia los del arma nueva con una constante de tiempo
configurable, sin saltos.

#### Scenario: Cambio de M4 a otra arma
- **WHEN** se cambia de la M4 a un arma con resortes distintos
- **THEN** los parámetros pasan a los nuevos de forma continua en ~0,25 s (constante de tiempo) y el arma no da un salto

### Requirement: Valores por arma con override y presets de prueba
Cada parámetro visual SHALL tomarse del arma equipada. Cada uno SHALL tener una variable de consola que en un valor
negativo (por defecto) deja mandar al arma y en otro valor lo pisa. Un comando de prueba SHALL aplicar presets de
arquetipo (SMG, AR, tirador) sobre el arma equipada sin modificar sus datos, y "off" SHALL volver a los datos del arma.

#### Scenario: Preset sin tocar el asset
- **WHEN** se aplica el preset de tirador y después "off"
- **THEN** mientras dura el preset el arma usa sus valores y después vuelve a los de su Data Asset, que no cambió

### Requirement: Valores por defecto de AR calibrado
Un arma que no define sus valores visuales SHALL usar los de la M4 calibrada contra MW19.

#### Scenario: Arma nueva sin configurar
- **WHEN** se agrega un arma sin tocar sus valores visuales
- **THEN** se siente igual que la M4
