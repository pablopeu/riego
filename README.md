# Riego ESP32

Controlador de dos zonas para reemplazar un Rain Bird E-Class. Arranca con el automático pausado en una instalación nueva. El horario es de Buenos Aires (UTC−3). Con un DS3231 válido, el automático funciona aunque se caigan el Wi-Fi o Telegram.

## Circuito de baja tensión

![Circuito de 24 VCA con el fusible, los contactos normalmente abiertos y el común de las dos válvulas](docs/img/circuito-valvulas.svg)

![Alimentación de 5 V, conexiones del DS3231, interfaz de los relés y LED Wi-Fi](docs/img/circuito-control.svg)

Los diagramas muestran las conexiones desde el secundario aislado. Antes de conectar las válvulas, verificá la fuente, los niveles de entrada del módulo y el estado de los contactos durante el arranque. [Mapa de borneras y pruebas de banco](docs/cableado.md)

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

1. Conectá la placa por USB, abrí el monitor serie y reiniciá con EN. El ESP32 muestra el nombre `Riego-xxxxxx` y una contraseña aleatoria propia de la placa.
2. Desde el celular, conectate a ese Wi-Fi y abrí [http://192.168.4.1/](http://192.168.4.1/). Si el teléfono advierte que la red no tiene internet, elegí mantener la conexión.
3. Ingresá el nombre y la clave de tu red de 2,4 GHz. Pegá el token de BotFather y completá hasta cinco IDs numéricos. Enviá el formulario. Un ID vacío queda sin acceso. Con la lista vacía o sin token, el equipo no consulta Telegram.
4. El LED parpadea mientras el portal está abierto. Queda fijo al conectar al Wi-Fi y apagado si se desconecta, independientemente de Telegram.
5. Comprobá la fecha y hora con `/estado`, configurá el horario y, después de verificar los relés en banco, enviá `/activar`.

El portal inicial cierra al conectar o a los diez minutos. Si cambia el router, abre otra ventana tras cinco minutos sin Wi-Fi. También podés enviar `config` por USB, seguido de Enter, para abrirlo de inmediato y cambiar el token o la lista. El portal conserva una contraseña Wi-Fi y un token existentes cuando dejás sus campos vacíos y mantenés la misma red para el Wi-Fi. Para quitar el token, marcá **Borrar el token guardado**. El token y la lista se guardan en la NVS del ESP32. El token no se devuelve al navegador ni se escribe en el monitor serie.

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

Editá ese archivo privado, recompilá y grabá por USB para cambiar los valores de fábrica. Una vez guardada una configuración en el portal, sus valores en NVS tienen prioridad y se pueden cambiar sin recompilar. El proyecto compila con la plantilla vacía.

## Comandos

| Comando | Acción |
| --- | --- |
| `/estado` | Muestra modo automático, reloj, horario, minutos, próximo turno y riego en curso. |
| `/programar 06:30 12 8` | Guarda 06:30 y las duraciones de las zonas 1 y 2, de 1 a 60 minutos. Conserva el modo actual. |
| `/activar` | Habilita el próximo turno futuro. |
| `/apagar` | Corta el ciclo y guarda la pausa en NVS. |
| `/manual 1 5` | Arranca la zona 1 durante cinco minutos si no hay un ciclo en curso. |
| `/detener` | Corta el ciclo y conserva el modo automático o pausado. |
| `/ayuda` | Muestra comandos y ejemplos. |

El automático ejecuta zona 1, un segundo con las dos salidas apagadas y zona 2. Guarda la fecha local antes de abrir la primera válvula. Si se corta la alimentación o el ESP32 se reinicia, las zonas quedan apagadas y el controlador espera un turno futuro. También omite el turno si coincide con un ciclo manual. Un reloj inválido bloquea el automático. Cuando hay internet, el ESP32 corrige la hora del DS3231 por NTP y guarda UTC; la hora admite fechas desde 2024 hasta el final de 2037 con este núcleo de Arduino-ESP32.

## Pruebas

`pio test -e native` ejercita el controlador con reloj y NVS simulados, incluyendo secuencia, intervalo de un segundo, apagado offline, reinicios, pausas, falla al guardar, cambios de hora, autorización y vencimiento. Para validar los contactos, el RTC, la red y Telegram en la instalación, seguí las [pruebas de banco](docs/cableado.md#pruebas-de-banco).
