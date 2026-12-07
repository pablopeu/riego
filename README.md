# Riego ESP32

Controlador de dos zonas para reemplazar un Rain Bird E-Class. Arranca con el automático pausado en una instalación nueva. El horario es de Buenos Aires (UTC−3). Con un DS3231 válido, el automático funciona aunque se caigan el Wi-Fi o Telegram.

## Circuito de baja tensión

![Circuito de 24 VCA con el fusible, los dos SSR de salida CA y el común de las dos válvulas](docs/img/circuito-valvulas.svg)

![Alimentación de 5 V, conexiones del DS3231, entradas SSR a 3,3 V, LED Wi-Fi y pulsador de recuperación](docs/img/circuito-control.svg)

Los diagramas muestran las conexiones desde el secundario aislado. Antes de conectar las válvulas, verificá la fuente, la compatibilidad de las salidas SSR con 24 VCA y que las zonas queden apagadas durante el arranque. [Mapa de borneras y pruebas de banco](docs/cableado.md)

## Compilar y cargar

Instalá [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html). Desde la raíz del repositorio:

```sh
pio run -e esp32dev
pio test -e native
pio device list
pio run -e esp32dev -t upload --upload-port /dev/ttyUSB0
pio device monitor --port /dev/ttyUSB0 --baud 115200
```

Usá el puerto de tu ESP32 o su ruta en `/dev/serial/by-id/`. En Linux el dispositivo normalmente pertenece a `dialout`. Si tu usuario ya está en ese grupo pero la terminal todavía no lo tomó, ejecutá `sg dialout` para abrir una shell con ese grupo. Cerrá el monitor antes de grabar. Si se queda en «Connecting», mantené BOOT presionado, pulsá y soltá EN y soltá BOOT al empezar la escritura.

## Portal de configuración

1. Conectá la placa por USB y reiniciala con EN. Si todavía no tiene Wi-Fi ni token del bot configurados, el ESP32 abre la red **Riego Allende** sin contraseña.
2. Desde el celular, conectate a **Riego Allende** y tocá la notificación para iniciar sesión en la red. Si no aparece, mantené la conexión aunque el teléfono avise que no hay internet y escribí [http://192.168.4.1/](http://192.168.4.1/) en el navegador.
3. Ingresá el nombre y la clave de tu red de 2,4 GHz. Pegá el token de BotFather y completá hasta cinco IDs numéricos. El primer ID que cargues en el orden del formulario será el administrador. Enviá el formulario. Un ID vacío queda sin acceso. Con la lista vacía o sin token, el equipo no consulta Telegram.
4. El LED parpadea mientras el portal está abierto. Queda fijo al conectar al Wi-Fi y apagado si se desconecta, independientemente de Telegram.
5. Comprobá la fecha y hora con `/estado`, configurá el horario y, después de verificar los SSR en banco, enviá `/activar`.

El portal cierra al guardar la configuración o después de diez minutos. Una pérdida de conexión no lo abre por sí sola si ya hay un nombre de red o un token guardado. El token y la lista se guardan en la NVS del ESP32. El token no se devuelve al navegador ni se escribe en el monitor serie.

### Recuperar el acceso sin USB

1. Conectá un pulsador normalmente abierto entre **GPIO 4** y **GND**. Mantenelo apretado **5 segundos** hasta que parpadee el LED.
2. Conectate a **Riego Allende** y abrí [http://192.168.4.1/](http://192.168.4.1/). Para cambiar solo el Wi-Fi, completá sus campos y dejá Telegram vacío. Para conservar una configuración existente, dejá vacíos sus campos. Si ingresás IDs nuevos, cargá la lista completa y poné primero al administrador.
3. Guardá. Si dejás vencer la ventana de diez minutos, el equipo vuelve a intentar la configuración anterior. El horario de riego se conserva y el DS3231 sigue gobernando el automático durante la ventana.

Por USB, `config` vuelve a abrir una ventana de alta si todavía faltan Wi-Fi y token. `borrar-config` borra el Wi-Fi, el token y los IDs y abre un alta nueva. Ambos comandos usan el monitor serie a 115200 baudios.

### Obtener los IDs de Telegram

Hacé este paso con el ESP32 apagado o con el bot sin configurar. Cada persona abre el chat privado del bot y envía `/start`. Corré esto en tu computadora y pegá el token cuando se lo pida. La entrada queda oculta y el token no forma parte del comando ni de su historial.

```sh
python3 - <<'PY'
import getpass
import json
import urllib.error
import urllib.request

token = getpass.getpass("Token de BotFather: ").strip()
if not token:
    raise SystemExit("Falta el token.")
try:
    with urllib.request.urlopen(
        "https://api.telegram.org/bot" + token + "/getUpdates", timeout=10
    ) as reply:
        updates = json.load(reply)["result"]
except urllib.error.HTTPError as exc:
    raise SystemExit(f"Telegram respondió con HTTP {exc.code}. Revisá el token o si el bot usa webhook.") from None
except (urllib.error.URLError, TimeoutError):
    raise SystemExit("No se pudo conectar con Telegram.") from None
for item in updates:
    message = item.get("message", {})
    sender = message.get("from", {})
    if message.get("chat", {}).get("type") == "private" and message.get("text") == "/start":
        print(sender.get("first_name", ""), sender["id"])
PY
```

El valor que se carga es el ID de `message.from.id`. Antes de aceptar cualquier comando, el ESP32 comprueba que provenga de un chat privado y que ese remitente esté autorizado. El bot usa HTTPS con validación del certificado. Descarta la cola de Telegram al arrancar o reconectar y acepta mensajes de hasta 30 segundos. Usa un bot dedicado a este controlador. Un webhook u otro proceso que consulte el mismo bot interfiere con la recepción. [Telegram Bot API](https://core.telegram.org/bots/api#getupdates)

### Valores iniciales opcionales por USB

Copiá `include/secrets.example.h` a `include/secrets.h` para definir valores iniciales de fábrica antes de compilar. Con dos usuarios ficticios se vería así:

```cpp
#define TELEGRAM_BOT_TOKEN "123456789:REEMPLAZAR_POR_TOKEN_REAL"
#define TELEGRAM_ALLOWED_USER_IDS {123456789012LL, 987654321123LL}
```

Usá la plantilla vacía si vas a hacer el alta automática desde el celular. Un token preconfigurado ya cuenta como configuración del bot. Los valores guardados en NVS tienen prioridad sobre la plantilla. El pulsador permite cargar las credenciales del router desde el celular aunque el token ya esté configurado.

## Comandos

Mandá `/menu` en el chat privado del bot para mostrar el teclado persistente. La primera fila muestra **Activar automático** o **Desactivar automático** a la izquierda y **Riego manual** o **Detener riego** a la derecha, según el estado. El botón vuelve a **Riego manual** cuando el ciclo termina.

En la segunda fila están **Programar horario** y **Estado**. Tocá **Programar horario** y escribí `06:30 12 8` en el chat para guardar las 06:30 con 12 minutos en la zona 1 y 8 en la zona 2. Para **Riego manual**, escribí `1 5` si querés regar la zona 1 durante cinco minutos. El teclado sigue visible mientras escribís. Tenés tres minutos para enviar los datos o podés mandar `/cancelar`.

La última fila muestra **Ayuda** y, solo para el administrador, **Agregar usuario**. El selector de Telegram permite elegir a una persona para autorizarla. Esa persona puede abrir el bot y enviar `/menu`. Si preferís usar el ID, sigue disponible `/agregar_usuario`. [Teclados de Telegram](https://core.telegram.org/bots/api#replykeyboardmarkup)

| Comando | Acción |
| --- | --- |
| `/estado` | Muestra modo automático, reloj, horario, minutos, próximo turno y riego en curso. |
| `/programar 06:30 12 8` | Guarda 06:30 y las duraciones de las zonas 1 y 2, de 1 a 60 minutos. Conserva el modo actual. |
| `/activar` | Habilita el próximo turno futuro. |
| `/apagar` | Corta el ciclo y guarda la pausa en NVS. |
| `/manual 1 5` | Arranca la zona 1 durante cinco minutos si no hay un ciclo en curso. |
| `/detener` | Corta el ciclo y conserva el modo automático o pausado. |
| `/agregar_usuario 123456789` | Agrega y guarda un ID autorizado, hasta un máximo de cinco usuarios en total. Solo el administrador puede usarlo. |
| `/menu` | Muestra el teclado de botones y la ayuda. |
| `/ayuda` | Muestra comandos y ejemplos. |

El administrador es el primer ID de la lista, haya salido del portal o de la plantilla de fábrica. Los IDs agregados por Telegram quedan al final y mantienen sus permisos tras reiniciar. Los demás usuarios autorizados pueden seguir usando los comandos de riego.

El automático ejecuta zona 1, un segundo con las dos salidas apagadas y zona 2. Guarda la fecha local antes de abrir la primera válvula y omite el turno si coincide con un ciclo manual. Un reloj inválido bloquea el automático. Cuando hay internet, el ESP32 corrige la hora del DS3231 por NTP. El RTC guarda UTC y admite fechas desde 2024 hasta el final de 2037 con este núcleo de Arduino-ESP32.

Durante el riego automático, el ESP32 guarda en NVS la etapa y el tiempo pendiente al cambiar de zona y cada diez segundos. Si vuelve la alimentación con el RTC válido y la última marca tiene menos de 60 segundos, retoma la etapa pendiente. La diferencia incluye el tiempo entre el último guardado y el corte, por lo que un corte cerca del minuto puede quedar fuera. El guardado reserva hasta once segundos de riego para evitar repetir ese tramo. Después de un corte puede quedar sin regar parte de esa reserva.

Los cortes largos, los reinicios por software o watchdog, un cambio de firmware, `/detener` y `/apagar` descartan la reanudación. Los ciclos manuales tampoco se retoman. El botón EN puede registrarse como un encendido en esta placa. Antes de usarlo durante una prueba de riego, detené el ciclo con `/detener`.

Al terminar las dos zonas de un ciclo automático, el bot envía un aviso a los usuarios autorizados que ya usaron su chat privado. Si termina un riego manual, solo avisa a quien lo inició y vuelve a mostrar el botón **Riego manual**. El bot no envía resúmenes periódicos ni avisos de finalización para ciclos interrumpidos.

## Pruebas

`pio test -e native` ejercita el controlador con reloj y NVS simulados, incluyendo secuencia, intervalo de un segundo, apagado offline, reinicios, pausas, falla al guardar, cambios de hora, autorización y vencimiento. Para validar los contactos, el RTC, la red y Telegram en la instalación, seguí las [pruebas de banco](docs/cableado.md#pruebas-de-banco).
