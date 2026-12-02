# weapon-recoil Specification

## Purpose

Define el retroceso mecánico de cada arma: cuánto y cómo se mueve la mira (la dirección real del disparo) con cada
tiro, cómo vuelve sola, cómo la compensa el jugador y cómo reacciona al recibir daño, con valores propios de cada arma.

## Requirements

### Requirement: Kick por bala derivado de las stats del arma
Cada tiro SHALL subir la mira un ángulo igual a la subida media por segundo del arma (dato de su panel) dividida por sus
tiros por segundo, multiplicado por la escala de calibración del arma y por una variación al azar acotada por el arma.

#### Scenario: Subida media en fuego sostenido
- **WHEN** un arma con subida de 16,2°/s, 800 rpm y escala 1 dispara en automático sin variación al azar
- **THEN** cada bala sube la mira 16,2 / 13,33 ≈ 1,215°

#### Scenario: Variación acotada
- **WHEN** el arma tiene una variación al azar de 0,1
- **THEN** ningún tiro se aparta más de ±10 % del kick sin variación

### Requirement: Cadera y ADS calibrados por separado
El kick SHALL tener una escala propia para ADS respecto de cadera, y el sesgo lateral SHALL poder ser distinto en cadera
y en ADS. Si el arma no define un sesgo de cadera, la cadera SHALL usar el de ADS.

#### Scenario: M4 tira a la derecha solo desde la cadera
- **WHEN** la M4 dispara un cargador en cadera y luego otro en ADS sin compensar
- **THEN** en cadera la mira se corre a la derecha (~22 px cada ~53 px de subida, 640x360) y en ADS sube recta

#### Scenario: Sin sesgo de cadera definido
- **WHEN** un arma solo define el sesgo lateral de ADS
- **THEN** la cadera usa ese mismo sesgo

### Requirement: Sesgo lateral con rampa
El sesgo lateral del arma SHALL entrar de a poco y llegar a su valor completo en una cantidad de tiros definida por el
arma, así el comienzo de la ráfaga sube casi recto.

#### Scenario: Primer tiro casi recto
- **WHEN** un arma con sesgo a la derecha y rampa de 5 tiros dispara su primera bala
- **THEN** el corrimiento lateral por sesgo de esa bala es 0 y llega al valor completo en la quinta

### Requirement: Rampa de kick por bala
Las primeras N balas de una ráfaga SHALL patear un porcentaje del kick normal definido por el arma, que sube en línea
hasta el 100 %. Desde una bala M definida por el arma, el kick SHALL pasar a otro porcentaje. N = 0 o M = 0 desactivan
cada rampa.

#### Scenario: Arranque fuerte de la M4 en ADS
- **WHEN** la M4 dispara una ráfaga en ADS sin compensar
- **THEN** las 2 primeras balas suben ~21 px (1080p) cada una y las siguientes ~10 px

### Requirement: Factor de postura
El kick SHALL multiplicarse por un factor del arma para agachado y otro para cuerpo a tierra.

#### Scenario: Agachado patea menos
- **WHEN** un arma con factor de agachado 0,85 dispara agachado
- **THEN** cada bala sube el 85 % de lo que sube de pie

### Requirement: Subida continua entre tiros
El kick de cada bala SHALL repartirse en una fracción del intervalo entre tiros definida por el arma, con forma (golpe
inicial, rigidez, variación de ritmo y duración mínima) también definida por el arma. Los tramos SHALL solaparse para que
en fuego sostenido la mira se mueva en cada cuadro, sin cambiar el total por tiro.

#### Scenario: Sin escalones a 60 fps
- **WHEN** la M4 dispara en automático en ADS a 60 fps
- **THEN** la mira sube en cada cuadro de la ráfaga y ningún cuadro concentra más de la mitad del kick de un tiro

#### Scenario: El total no cambia
- **WHEN** se suma lo que subió la mira en los cuadros que siguen a un tiro aislado
- **THEN** el total es igual al kick de esa bala

### Requirement: Recuperación con velocidad y forma del arma
Después de la espera de recuperación del arma, la parte recuperable del retroceso SHALL volver hacia el punto de partida
sin superar la velocidad de control del arma (°/s por eje), con arranque suave y cola definidos por el arma. La mira
SHALL no alejarse del punto de partida ni pasarse de él mientras vuelve.

#### Scenario: Vuelta de la M4 en ADS
- **WHEN** la M4 suelta el gatillo tras una ráfaga en ADS sin compensar
- **THEN** la mira vuelve en ~0,5 s

#### Scenario: Sin pasarse
- **WHEN** la recuperación llega al punto de partida
- **THEN** la mira se detiene ahí, sin pasar al otro lado

### Requirement: Parte del retroceso que no vuelve
Una fracción del kick definida por el arma SHALL quedar sin recuperar al soltar el gatillo.

#### Scenario: M4 queda un poco arriba
- **WHEN** la M4 termina una ráfaga en ADS sin compensar y la recuperación se completa
- **THEN** la mira queda ~12 % de la subida vertical por encima del punto de partida

### Requirement: La compensación del jugador se descuenta
Lo que el jugador mueve la mira en contra del retroceso pendiente SHALL descontarse de lo que falta recuperar, en la
proporción que defina el arma.

#### Scenario: Compensación completa
- **WHEN** el jugador baja la mira todo lo que subió durante la ráfaga, con proporción 1
- **THEN** al soltar el gatillo la mira no se hunde por debajo de donde la dejó

### Requirement: Flinch según el arma
Al recibir daño, la mira SHALL desviarse un ángulo igual a clamp(daño × escala base, mínimo, máximo) × escala del tipo de
arma × (1 − resistencia al flinch del arma). La desviación SHALL volver sola por la recuperación del retroceso.

#### Scenario: Rifle sin resistencia
- **WHEN** un arma con escala de tipo 0,05 y resistencia 0 recibe 34 de daño
- **THEN** la mira se desvía 0,34° y vuelve sola

#### Scenario: Kastov con resistencia del panel
- **WHEN** la Kastov (resistencia 0,7) recibe el mismo golpe
- **THEN** la mira se desvía el 30 % de lo que se desvía un rifle sin resistencia

#### Scenario: M4 con resistencia del panel
- **WHEN** la M4 (resistencia 0,77, "estremecimiento recibido x0,23") recibe 34 de daño
- **THEN** la mira se desvía 0,34° x 0,23 ≈ 0,08°

### Requirement: Valores por arma con override de prueba
Cada parámetro de este comportamiento que cambia entre armas SHALL tomarse del arma equipada. Cada uno SHALL tener una
variable de consola que, en un valor negativo (por defecto), deja mandar al arma y, en cualquier otro valor, lo pisa
para todas las armas.

#### Scenario: Override en vivo
- **WHEN** se pone la variable de la cola de recuperación en 0,2
- **THEN** todas las armas recuperan con esa cola hasta que la variable vuelva a -1

#### Scenario: Dos armas distintas
- **WHEN** dos armas tienen distinta cola de recuperación y las variables están en -1
- **THEN** cada arma recupera con la suya

### Requirement: Sin regresión en las armas calibradas
Las armas ya calibradas SHALL producir la misma curva de retroceso medida que antes del cambio, salvo el flinch de las
armas que definen resistencia.

#### Scenario: Ráfaga M4 ADS igual que antes
- **WHEN** se repite con registro por cuadro la ráfaga ADS de la M4 usada para calibrar
- **THEN** la subida por bala, la rampa, el tiempo de vuelta y la parte que queda coinciden con la medición anterior
  dentro de la variación al azar
