# Físicas y personajes en AC II

## Compatibilidad de físicas

La compilación con `--high-refresh` limita el juego a 60 FPS de forma predeterminada. Puedes seleccionar una frecuencia de pantalla superior. El límite usa un temporizador de alta resolución en la ruta de presentación de Direct3D 9. Tras una carga o una pausa, el siguiente fotograma inicia un intervalo nuevo. Anvil conserva su espera original y el paso original de Havok.

Con `ExperimentalUnlocked=1` y una pantalla configurada en el juego por encima de 60 Hz, el parche quita la espera de Anvil y pasa a Havok el intervalo de simulación del fotograma, con un máximo de 50 ms. `DeformableTiming=1` activa además los ajustes para ropa, objetos flexibles y amortiguación de huesos articulados. El paso fijo de 33,33 ms de los cuerpos deformables pasa a seguir el intervalo medido por Anvil, calibrado para conservar el comportamiento a 60 FPS. En la ropa también se corrigen las velocidades que alimentan al solver. Los coeficientes de amortiguación se convierten según el tiempo de simulación para conservar su efecto acumulado.

`DeformableTiming=0` permite comparar con el modo desbloqueado de Havok exclusivamente. La ruta experimental sigue pendiente de validación en las plataformas oscilantes y en la misión del planeador.

## Combate y reacciones

`FasterRegroup=1` (valor predeterminado) acorta de 2 a 1,5 segundos el temporizador de `FightManager` al reconsiderar emparejamientos en encuentros con varios grupos y más de cuatro combatientes. Las misiones con su propio retraso siguen usando la rama del motor para ese caso. Usa `FasterRegroup=0` para conservar el temporizador original.

`ReactionCooldownMs` permite ajustar de 3000 a 4999 ms las dos esperas de `CSrvReactionCooldown`. Anvil decide qué personaje reacciona, ante qué evento y qué animación elige. Omite el valor o usa 5000 para conservar las esperas originales.

`AvoidancePaddingPercent` amplía el radio que reciben las cápsulas del sistema de evasión de Anvil. El valor 100 conserva el margen original. Los valores de 101 a 115 amplían el margen hasta un 15 %. Las formas empleadas para las colisiones físicas siguen usando el tamaño del motor.

Guarda `AC2Gameplay.ini` junto al ejecutable y reinicia para cambiar las opciones. Estos son los valores de la revisión experimental.

```ini
[Physics]
ExperimentalUnlocked=1
DeformableTiming=1

[Combat]
FasterRegroup=1

[NPC]
ReactionCooldownMs=4000
AvoidancePaddingPercent=108
```

## Comprobación

En la edición Steam a 1920 × 1200 y 180 Hz, las ventanas de 240 fotogramas del modo de compatibilidad registraron una mediana de 58,8 FPS. Las 23 muestras del paso entregado a Havok coincidieron con el valor original.

La revisión desbloqueada registró entre 62,1 y 85,4 FPS en 14 ventanas de 240 fotogramas en campaña. En esas ventanas hubo 21.138 ajustes de amortiguación de cuerpos deformables, 85.067 de huesos articulados y 140.082 actualizaciones de cápsulas de evasión al 108 % del radio original. Estas cifras cuentan llamadas del motor, con varias llamadas para un mismo objeto o personaje. El ajuste de combate cargó al iniciar. Los recorridos registrados quedaron pendientes de una comparación controlada de la respuesta de grupos y de la evasión de guardias y civiles.

En `%TEMP%/ac2-display-trace-<PID>.csv`, busca `physics_pacer_enabled` y `frame_cadence` para comprobar la cadencia. En `physics_step_us`, `x` es el intervalo de simulación, `y` el paso que calculó Anvil, `width` el paso entregado a Havok y `height` indica el modo desbloqueado. Las filas `npc_reaction_cooldown` y `combat_regroup` registran el número de veces que el juego usó cada ajuste desde la última muestra. Los eventos con sufijo `_applied` confirman la instalación del cambio.

Las filas `cloth_step_us` y `soft_body_step_us` registran el intervalo de Anvil en `x` y el paso entregado al solver en `y`, en microsegundos. `deformable_damping`, `hinge_damping` y `npc_avoidance_padding` cuentan las llamadas que aplicaron los nuevos valores.
