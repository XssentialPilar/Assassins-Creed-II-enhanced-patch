# Sala cooperativa experimental de Assassin’s Creed II

La sala funciona sobre la partida de la edición Steam compatible con el parche. Permite reservar dos plazas, elegir un perfil y marcarse como listo. El adaptador de Anvil lee la posición de Ezio cuando su entidad está cargada. En modo de red cada instalación conserva su propia simulación y puede ver las coordenadas que comunica la otra.

## Abrir la sala

En la compilación con `--coop`, pulsa **Ctrl + Alt + F8** con el juego enfocado para abrir o cerrar la sala. En local, el primer dispositivo que se une ocupa J1 y el siguiente ocupa J2. En red, el anfitrión ocupa J1 y el invitado J2. Cada dispositivo cambia únicamente las preferencias de su plaza.

| Acción de la sala | Teclado | Xbox | PlayStation |
| --- | --- | --- | --- |
| Unirse | F9 | Start / Menú | Start / Options |
| Cambiar entre Ezio y Asesino | F10 | LB | L1 |
| Alternar listo | F7 | A | Cruz |
| Liberar la plaza | Ctrl + F9 | Back / Vista | Select / Share / Create |

Las selecciones son perfiles de sala. La campaña conserva el control de su personaje y sigue respondiendo a sus teclas y botones habituales mientras la sala está abierta. La desconexión de un mando libera su plaza. Volver a pulsar el botón de unión permite ocupar una plaza disponible.

## Dos instalaciones en una red privada

Crea `AC2Coop.ini` junto a `AssassinsCreedIIGame.exe`. El anfitrión e invitado deben usar la misma versión del prototipo. La configuración se vuelve a leer al abrir la sala.

```ini
[Coop]
Mode=host
Address=192.168.1.20
Port=33231
Key=REEMPLAZAR_POR_32_DIGITOS_HEXADECIMALES
StartOpen=0
```

1. En el anfitrión pon su dirección IPv4 local en `Address`. El ejemplo usa una dirección ilustrativa. Genera una clave de sesión con `python -c "import secrets; print(secrets.token_hex(16))"`.
2. En el invitado pon `Mode=guest` y los mismos valores de dirección, puerto y clave. La conexión directa requiere que el puerto UDP del anfitrión sea accesible desde el invitado.
3. Abre la sala en ambos equipos y une un dispositivo en cada uno. Al cargar partidas, la línea inferior muestra las coordenadas del compañero cuando su jugador está disponible. Pueden pertenecer a ciudades distintas.
4. Para regresar al modo local usa `Mode=local` y vuelve a abrir la sala. En local los mandos y el teclado permanecen en el mismo proceso.

Los mensajes llevan una firma HMAC-SHA-256 con la clave de sesión. Las coordenadas y las selecciones viajan en claro. El envío está limitado a diez actualizaciones por segundo. Tras 3,5 segundos sin noticias del otro extremo, la sala descarta la posición anterior e inicia una nueva negociación.

## Compilación y comprobaciones

Añade `--coop` al comando de compilación para mandos y audio de [BUILD.md](../BUILD.md). La DLL experimental se genera en una carpeta independiente, con el sufijo `-coop`. Ejecuta `ac2_coop_smoke.exe` desde esa carpeta para comprobar la propiedad de las plazas, el lector de posición y el transporte real sobre la interfaz de bucle local. Para probar la ruta de los mandos, copia el ejecutable de prueba y `SDL3.dll` a una carpeta temporal, crea allí un `AC2Coop.ini` con `Mode=local` y `StartOpen=1` en la sección `[Coop]`, y ejecuta `ac2_coop_smoke.exe --virtual-pads`. La prueba registra dos mandos SDL virtuales y comprueba la unión, la selección independiente, la disponibilidad y la desconexión.

En el juego, el registro `%TEMP%/ac2-display-trace-<PID>.csv` anota `coop_lobby`, `coop_local_actor`, `coop_peer` y `coop_peer_actor` únicamente cuando cambia su disponibilidad. El lector comprueba la versión, el tipo de la entidad y su mundo antes de publicar una posición. Las referencias de datos proceden del trabajo sobre esta edición de AC II. [AC2AP](https://github.com/TomDouaud/AssassinsCreed2AP/blob/HEAD/client/src/game.hpp) · [Objetos de AC II](https://github.com/fthomys/AssassinsCreed2-Rich-Presence/blob/HEAD/docs/memory-layout.md)

## Alcance de esta revisión

Se abrió la sala en una partida real a 1920 × 1200 y J1 se unió con el teclado. Con el juego como anfitrión, un cliente de prueba independiente en el mismo PC recibió **230 posiciones distintas de Ezio** durante el movimiento. El cliente envió una posición fija de J2. La sala mostró sus datos y los retiró al expirar la conexión. La prueba automatizada de teclado también cubre una pulsación completa entre dos fotogramas, la repetición al mantener pulsado y la pérdida de foco. Se comprobó la asignación independiente de dos mandos con dispositivos SDL virtuales. Quedan pendientes una sesión con dos mandos físicos y la conexión entre dos PC.

Para jugar juntos en el mismo mundo falta que Anvil cree y retire un segundo actor, que le asigne movimiento, colisión y animación, y que conserve al primer jugador al cargar otra zona. El ejecutable contiene los nombres `SpawnPlayerParams` y `ActionSetPlayerEntityBuilder`. En los archivos instalados aparecen `_Ezio` en `DataPC.forge` y `CU_Bartolomeo`, `CU_Machiavelli` y `CU_Gilberto_LaVolpe` en `DataPC_Villa.forge`. Sigue pendiente identificar qué recurso permite crear un personaje controlable adicional y conservar a Ezio. El siguiente criterio de aceptación es mover y detener a cada personaje de forma independiente en la misma escena. La segunda cámara, la pantalla dividida, los guardias y objetivos compartidos y las invitaciones por Internet dependen de etapas posteriores.
