# Implementá un controlador de riego doméstico con ESP32

Reemplazá mi Rain Bird E-Class por un controlador sencillo. En temporada de lluvias dejo el automático apagado. Cuando lo activo, todos los días a una sola hora riega primero la zona 1 y, cuando termina, la zona 2. Cada zona tiene su propia duración. Usá un ESP32 clásico tipo NodeMCU de 38 pines, un RTC DS3231 con pila y una placa Arduino de cuatro relés. La interfaz es un bot de Telegram en español y un LED de Wi‑Fi. La primera versión prescinde de pantalla, encoder y botones en el gabinete.

## Cableado y alimentación

- Tomá como referencia el manual adjunto `Riego Manual Rain-Bird.pdf`, sección XVI, páginas impresas 14–15. El E-Class documenta 24 VCA en el secundario, un borne común de válvulas `C` y un cable por estación. La instalación confirmada tiene tres cables de campo: un común `C` y un conductor por cada uno de los dos solenoides. El borne `MV` queda libre. Antes de conectar, verificá la etiqueta y la salida del transformador y las características de las bobinas. Identificá los tres cables por su borne en el Rain Bird.
- Para dos solenoides de 24 VCA normalmente cerrados, conectá una rama del secundario al común de campo `C` y la otra, protegida por fusible, al borne COM de cada relé usado. Conectá NO1 y NO2 a sus respectivos cables de zona. Dejá libres los contactos de los otros dos canales y sus entradas en estado inactivo. Mostrá que `C` de campo, COM de cada relé y GND lógico son bornes con funciones distintas.
- Desde el mismo secundario, obtené 5 V CC regulados para el DevKit y la placa de relés. Especificá una etapa apta para 24 VCA o un puente rectificador y filtro seguidos de un buck. Dimensioná con la tensión máxima en vacío, tolerancia del transformador, transitorios y corriente de arranque. Usá como referencia que 24 VCA nominales tienen unos 34 V de pico antes del puente. Verificá que el transformador tenga margen en VA para una válvula en arranque y la electrónica simultáneamente. Limitá el esquema a baja tensión a partir del secundario aislado.
- Documentá cómo verificar que los contactos admiten la carga inductiva real y cómo elegir supresión bidireccional para las bobinas de CA. Confirmá la compatibilidad de las entradas del módulo de relés con 3,3 V y proponé una interfaz si la necesitan. Asegurá mediante el circuito de entrada o la habilitación de la placa que los relés queden abiertos durante arranque, reset y caída de tensión, incluso con los GPIO en alta impedancia. Validá esa condición sin válvulas conectadas.
- Proponé un pinout para el ESP32 clásico. Usá GPIO 21/22 para SDA/SCL y verificá que los pull-ups del RTC queden a 3,3 V. Para los relés y el LED, elegí GPIO de salida que no sean pines de arranque. El LED queda fijo si hay conexión Wi‑Fi, parpadea durante el alta por AP y queda apagado si está desconectado. El LED indica Wi‑Fi, aunque Telegram esté caído.

## Funcionamiento

- Guardá hora diaria, duración de cada zona y automático activo o pausado en NVS. Primera puesta en marcha con el automático pausado. Usá hora local de Buenos Aires para el horario. Mantené el RTC en UTC, sincronizalo por NTP cuando esté disponible y verificá fecha y bandera de pérdida de hora. Con reloj inválido, bloqueá el automático e indicá el motivo en el estado. Con RTC válido, el automático sigue funcionando sin Wi‑Fi, internet ni Telegram.
- Implementá una sola máquina de estados para el riego automático y manual. Apagá la zona 1, dejá aproximadamente un segundo con ambas apagadas y recién después activá la zona 2. Medí las duraciones con reloj monotónico. Limitá cada zona a 1–60 minutos. El manejo de Wi‑Fi, Telegram, DNS o TLS debe tener tiempos límite y quedar fuera del camino que apaga los relés.
- Ejecutá como máximo un ciclo **automático** por fecha local. Registrá la fecha de inicio en NVS antes de energizar la primera válvula. Si falla ese guardado, mantené las salidas apagadas. Tras reset o corte, arrancá con ambas apagadas y esperá el próximo horario futuro. No reanudes ciclos ni recuperes turnos perdidos. Aplicá el mismo criterio cuando se activa el automático, cambia el horario o se corrige la hora. Un arranque durante el minuto programado tampoco debe iniciar riego. Si un ciclo manual coincide con el horario diario, omití ese turno. Los cambios de duración aplican al ciclo siguiente.

## Telegram y puesta en marcha

| Comando | Resultado |
| --- | --- |
| `/estado` | Automático activo o pausado, hora y validez del RTC, horario, minutos por zona, próximo turno y zona activa con tiempo restante. |
| `/programar 06:30 12 8` | Guarda de una vez la hora y los minutos de las zonas 1 y 2. Conserva el modo actual. |
| `/activar` | Habilita el automático para el próximo turno futuro. |
| `/apagar` | Detiene cualquier riego y deja el automático pausado incluso tras reiniciar. |
| `/manual 1 5` | Riega cinco minutos en la zona 1. Funciona también con el automático pausado, por pedido explícito. Rechazalo si ya hay un ciclo activo. |
| `/detener` | Corta el ciclo en curso y conserva el modo automático o pausado. |
| `/ayuda` | Muestra comandos y ejemplos. |

Configurá el primer Wi‑Fi desde el celular con un AP local temporal protegido por contraseña propia del equipo. Si cambia el router, ofrecé una ventana de AP tras varios minutos sin Wi‑Fi y cerrala por tiempo o al conectar. El riego programado sigue por RTC durante esa recuperación. Documentá cómo cargar el firmware por USB y recuperar el acceso.

### Archivo de secretos y usuarios autorizados

- Incluí `include/secrets.example.h` en el repositorio y agregá `/include/secrets.h` a `.gitignore`. En el README indicá cómo copiar la plantilla a `include/secrets.h`, pegar el token obtenido en `@BotFather` en `TELEGRAM_BOT_TOKEN` y completar `TELEGRAM_ALLOWED_USER_IDS` con uno o más IDs numéricos de Telegram de 64 bits. Mostrá un ejemplo ficticio con dos usuarios y dejá vacíos el token y la lista en la plantilla. Explicá que para agregar o quitar personas se edita el archivo local y se vuelve a compilar y cargar el firmware por USB. El firmware debe poder compilarse y regar por RTC sin el archivo privado, con Telegram deshabilitado.
- Antes de procesar cualquier comando, incluido `/ayuda` y `/estado`, exigí un mensaje de chat privado (`message.chat.type == "private"`) y verificá que el ID del remitente (`message.from.id`) esté en la lista. Ignorá mensajes sin remitente válido, de usuarios fuera de la lista y de grupos. No uses el nombre de usuario ni el ID del chat como sustituto del ID del remitente. Una lista vacía no autoriza a nadie. El bot no debe mostrar el token en sus respuestas ni en los logs.
- Explicá cómo obtener el ID de cada persona sin compartir el token con terceros. Con el ESP32 sin consultar el bot, cada persona abre el chat privado del bot y envía `/start`. Consultá `getUpdates` desde una computadora local, cargando el token sin incluirlo en el historial de la terminal, y leé `message.from.id` en el mensaje correspondiente. Incluí el procedimiento reproducible en el README.

Usá TLS con validación de certificado. Descartá órdenes de control vencidas o acumuladas antes de volver a estar en línea y evitá reejecutar una orden manual por entrega duplicada.

## Entregables y pruebas

Implementá el firmware con PlatformIO y Arduino-ESP32. Si el repositorio ya tiene una estructura de firmware, reutilizala. Entregá el código, configuración de compilación, esquema de baja tensión, tabla cable por cable, lista corta de componentes y procedimiento de puesta en marcha. Marcá como provisionales los valores o conexiones que dependan del transformador, las bobinas o el modelo exacto de relé. Incluí el mapa de migración desde las borneras del Rain Bird.

Compilá el firmware y probá la lógica del horario, el orden de las zonas, la parada, la pausa persistente, el rechazo de órdenes antiguas, la autorización de dos usuarios distintos, el rechazo de un tercero y de mensajes de grupo, el comportamiento con la lista vacía, el funcionamiento offline, el RTC inválido, el reinicio durante el horario y el corte durante un ciclo. Incluí pruebas de banco para comprobar el estado de los contactos durante reset, el intervalo con ambas zonas apagadas y el corte de una zona cuando Telegram no responde. Indicá cuáles pudiste ejecutar y cuáles requieren el hardware.
