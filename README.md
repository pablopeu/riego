# Riego

Riego controla dos zonas desde el navegador de tu celular. Elegís a qué hora y qué días regar, y cuánto tiempo necesita cada zona. El equipo guarda tus cambios y se encarga del riego aunque cierres la página, te vayas de casa o se corte Internet. Es un proyecto personal, gratuito y de código abierto.

## Primera conexión

1. Acercate al equipo y abrí **Wi-Fi** en los ajustes del celular.
2. Elegí la red **Riego** e ingresá la contraseña de fábrica **`riego123`**.
3. Si aparece una ventana para iniciar sesión en la red, abrila. Si no aparece, abrí Safari o Chrome y escribí **`http://192.168.4.1`** en la barra de direcciones. Si el celular avisa que la red no tiene Internet, elegí mantener la conexión.
4. En **Elegí tu contraseña**, ingresá una clave personal de 8 a 63 caracteres. Podés usar letras sin tildes, números, espacios y símbolos. Tocá **Guardar contraseña**.
5. Volvé a los ajustes de Wi-Fi y conectate a **Riego** con tu nueva contraseña. Si el celular sigue usando la anterior, elegí **Olvidar esta red** en iPhone u **Olvidar** en Android y conectate de nuevo. Volvé a abrir **`http://192.168.4.1`**.

![Primera conexión. Pantalla «Elegí tu contraseña» con el campo de contraseña personal y el botón Guardar contraseña.](docs/img/alta-local.png)

El aviso de inicio de sesión depende del celular y puede tardar unos segundos. En iPhone, si el aviso dejó de aparecer después de elegir **Sin Internet**, podés olvidar la red y conectarte de nuevo. La dirección **`http://192.168.4.1`** permite abrir la misma pantalla directamente.

La clave de fábrica solo sirve para preparar el acceso. La pantalla de control se habilita después de elegir tu clave personal. En las siguientes conexiones, el celular puede recordar la nueva clave y la pantalla se abre directamente.

## Programá el riego

Si arriba dice **Reloj sin configurar**, tocá el engranaje, entrá a **Fecha y hora** y elegí **Sincronizar con este dispositivo**. Riego toma la hora de tu celular cuando tocás ese botón. La hora local viene ajustada a Buenos Aires. Si vivís en otro huso horario, podés cambiarlo en esa misma sección.

1. En **Programación**, tocá **Hora de inicio** y elegí a qué hora empieza el riego.
2. Tocá los **días de riego** que quieras. Los días seleccionados quedan resaltados. La primera **M** es martes y la segunda, miércoles. Si dejás todos los días desmarcados, el equipo queda sin turnos.
3. Usá **−** y **+** para elegir cuántos minutos regará cada zona, entre 1 y 60.
4. Tocá **Guardar programación**. Esperá el mensaje **Programación guardada**.
5. Activá **Riego automático** con el interruptor de arriba. Debajo de **Estado del sistema** vas a ver el próximo turno.

![Pantalla principal de Riego en la demostración. Muestra el interruptor automático, el próximo turno, el horario, los días elegidos, las dos duraciones y los botones de riego manual y detención.](docs/img/control-local.png)

En cada turno, Riego hace primero la **Zona 1**, espera un segundo con las dos válvulas cerradas y sigue con la **Zona 2**. Si ya pasó la hora de hoy cuando activás el automático, el equipo espera el siguiente turno futuro.

## Regá ahora, detené o suspendé

| Cuando quieras… | Tocá… |
| --- | --- |
| Regar una zona ahora | **Zona 1** o **Zona 2** en **Riego manual**. Al lado de cada botón figura la duración guardada. |
| Cortar el riego en curso | **Detener riego**. El próximo turno y la programación quedan guardados. |
| Suspender los próximos turnos, por ejemplo si está lloviendo | Apagá el interruptor de **Riego automático**. También se corta cualquier riego que esté en curso. Volvé a activarlo cuando quieras retomar. |

Mientras riega una zona, **Estado del sistema** muestra cuál está activa y cuánto tiempo le queda. Podés regar manualmente aunque el automático esté suspendido o la hora del equipo esté sin configurar. Si la pantalla dice **Sin conexión**, volvé a conectarte a la red de Riego y revisá el estado del equipo antes de enviar otra orden.

## Entrá desde el Wi-Fi de tu casa

Si preferís entrar sin cambiar de red, conectate a **Riego** y abrí el engranaje. En **Wi-Fi doméstico**, marcá **Conectar al router**, escribí o buscá tu red de 2,4 GHz, ingresá su contraseña y tocá **Guardar conexión**. Cuando diga **Conectado**, cambiá el celular al Wi-Fi de tu casa y abrí **`http://riego.local`**. Si ese nombre no abre, usá la dirección numérica que aparece en **Wi-Fi doméstico**.

Para ingresar desde tu casa, usá la **contraseña personal de Riego**, la misma que elegiste en la primera conexión. El navegador recuerda la sesión mediante una cookie durante 30 días. **Olvidar red** borra la conexión guardada al router. La red propia de Riego sigue disponible si el router se apaga o si cambiás de proveedor.

## Cambiá o recuperá tu contraseña

- **Si todavía podés entrar**, abrí el engranaje, entrá en **Red Wi-Fi propia**, escribí la nueva contraseña personal y tocá **Guardar red propia**. Si estabas conectado directamente a Riego, volvé a conectarte con la nueva clave.
- **Si olvidaste la clave**, mantené presionado cinco segundos el pulsador de recuperación del gabinete. El equipo vuelve a llamarse **Riego**, recupera la clave **`riego123`** y olvida la red doméstica. Repetí los pasos de **Primera conexión** para elegir otra clave. Se conservan los horarios, los días, las duraciones y el estado del automático. Si el equipo estaba regando, sigue hasta completar el ciclo.

## Si se corta la luz

Tu programación queda guardada. La pila del reloj mantiene la hora mientras el equipo está apagado. Si vuelve la luz poco después de un corte durante un turno automático, Riego puede retomar la parte que faltaba. Si el corte dura más, el equipo espera al próximo turno. Un riego manual interrumpido por un corte se inicia de nuevo solo si lo pedís.

---

## Construcción, firmware y pruebas

### Componentes y circuito

ESP32 clásico de 38 pines, RTC DS3231 con pila, módulo de dos relés electromecánicos con alimentación y entradas de 3,3 V para las válvulas de 24 VCA, LED, pulsador de recuperación, alimentación regulada de 5 V y regulador de 3,3 V para el módulo de relés. El LED de GPIO 18 queda encendido cuando está activa la red propia.

![Plano general. El secundario de 24 VCA alimenta las válvulas y, por un puente y un step-down, la electrónica.](docs/img/circuito-general.svg)

Consultá las [referencias y conexiones para el PCB](docs/cableado.md#alimentación-y-referencias-para-el-pcb) para elegir el puente, el filtro y el módulo step-down.

![Circuito de 24 VCA con fusible, dos relés con contactos COM y NO y el común de las válvulas.](docs/img/circuito-valvulas.svg)

![Alimentación de 5 V, DS3231, módulo de relés, LED, pulsador y conexiones reservadas para display I²C y encoder.](docs/img/circuito-control.svg)

Los esquemas parten del secundario aislado de 24 VCA. Consultá el [mapa de borneras, GPIO y pruebas de banco](docs/cableado.md). Un gabinete metálico puede reducir mucho el alcance de Wi-Fi. Probá la conexión con la tapa cerrada y acercate al equipo si la señal es débil.

### Compilación y carga inicial

Necesitás Python 3, [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html), un compilador C++ de C++17 para las pruebas nativas y, para la carga, un ESP32 clásico conectado por USB. Desde la raíz del repositorio:

```sh
pio run -e esp32dev
pio device list
pio run -e esp32dev -t upload --upload-port /dev/ttyUSB0
```

Reemplazá `/dev/ttyUSB0` por el puerto que muestra `pio device list`. En Linux puede ser necesario que tu usuario pertenezca a `dialout`. La carga incluye la interfaz web en la misma imagen. Después de grabar, completá **Primera conexión** desde el celular. En una instalación nueva, el automático arranca suspendido y las dos salidas apagadas.

La primera carga sobre Riego v1 migra la hora de inicio, las duraciones, el modo automático y el último día ejecutado, si encuentra una programación válida. Los siete días quedan seleccionados. Los accesos se configuran desde cero y se descartan los checkpoints de la versión anterior. Si la programación no se puede migrar con seguridad, el automático queda suspendido.

### Demostración sin ESP32

Desde la raíz del repositorio, con Python 3:

```sh
python3 scripts/demo.py
```

Abrí [http://127.0.0.1:8080/](http://127.0.0.1:8080/). La demostración usa el HTML, CSS y JavaScript del firmware, con una API simulada. Podés cambiar días y horarios, activar o suspender el automático, regar una zona con cuenta regresiva, detenerla y recorrer la configuración. Los cambios duran hasta que cierres el servidor con **Ctrl+C**.

Para probar la primera conexión, ejecutá `python3 scripts/demo.py --access setup`. Para probar el ingreso desde el router, usá `python3 scripts/demo.py --access home` y la contraseña de demostración `demo1234`. Se puede usar `--port` para elegir otro puerto.

### Organización del código

| Ruta | Contenido |
| --- | --- |
| `src/main.cpp`, `src/controller.cpp` | Entrada del firmware, temporización monotónica, control exclusivo de salidas y programación semanal. |
| `src/rtc.cpp`, `src/program_store.cpp` | Validación del DS3231, almacenamiento en UTC, esquema y migración. El firmware admite fechas de 2024 a 2037 inclusive. El huso es un desplazamiento fijo. |
| `src/connectivity.cpp`, `src/web_server.cpp`, `src/access.cpp` | Red propia WPA2, portal cautivo, conexión opcional de 2,4 GHz, mDNS y API HTTP. Las órdenes de riego pasan a la tarea de control mediante una cola. |
| `web/`, `scripts/embed_web.py` | Interfaz editable y empaquetado de recursos comprimidos dentro de la imagen. |
| `test/test_controller/`, `docs/cableado.md` | Pruebas nativas y procedimiento físico de banco. |

La interfaz HTTP está destinada a conexiones directas por la red propia o a redes domésticas de confianza. Usá DHCP para el acceso directo. Mantené el equipo dentro de tu red local, sin redirigir puertos hacia Internet. En modo AP+STA las dos redes comparten la radio. Las búsquedas de redes y las reconexiones pueden afectar temporalmente la comunicación con el navegador, mientras la tarea de riego sigue funcionando.

El equipo registra el día antes de energizar la primera válvula. Guarda checkpoints de ciclos automáticos al cambiar de zona y cada diez segundos. Un corte de alimentación puede reanudarse si el RTC avanza correctamente y el último checkpoint tiene menos de 60 segundos. La política reserva hasta once segundos para evitar repetir el tramo que pudo haber regado antes del corte. Los turnos vencidos, ciclos manuales y checkpoints de otra compilación se descartan. Si falla un guardado necesario durante un ciclo automático, el equipo corta las salidas y muestra el error. Una falla al guardar **Detener** o **Suspender** puede dejar el valor anterior en memoria persistente aunque el riego se haya cortado en el momento.

### Verificación

Desde la raíz del repositorio:

```sh
pio test -e native
pio test -e native --filter test_controller
```

La suite nativa cubre la secuencia, el intervalo entre zonas, el calendario semanal, el próximo turno, los cambios de hora, la pérdida de reloj, los reinicios, la recuperación breve y larga, la persistencia simulada, la migración y las reglas de acceso de la API. Las capturas se toman de la interfaz del equipo servida por la demostración. La radio, el portal cautivo en teléfonos reales, la pila del RTC, la conmutación de los relés y la recuperación con el pulsador requieren [pruebas de banco](docs/cableado.md#pruebas-de-banco).
