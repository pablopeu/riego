# Cableado y puesta en marcha

El esquema empieza en el secundario aislado. Verificá la etiqueta, medí su tensión en CA en vacío y con carga, y confirmá la tensión y corriente de arranque de los dos solenoides antes de conectarlos. Identificá y etiquetá los tres conductores en sus bornes originales. El [manual adjunto](../Riego%20Manual%20Rain-Bird.pdf), sección XVI, páginas impresas 14–15, identifica el secundario de 24 VCA, el común `C`, las estaciones y `MV`.

## Esquema de baja tensión

```text
Secundario aislado (24 VCA nominales)
  A ───┬──────────────────────────────────────── común de válvulas C
       └─────────────────────────── ~ etapa 5 V CC
  B ───┬─ fusible válvulas ─┬─ COM1 → NO1 ──── conductor zona 1
       │                   └─ COM2 → NO2 ──── conductor zona 2
       └─ protección electrónica ── ~ etapa 5 V CC

  Etapa regulada 5 V ──┬─────────── 5V/VIN ESP32
                       └─ regulador 3,3 V ── VCC del módulo de relés
  Retorno de 5 V ─────────────────── GND lógico (ESP32, RTC y módulo de relés)
  ESP32 3V3 ──────────────────────── VCC RTC y pull-ups de SDA/SCL
```

`C` es el retorno de campo de ambos solenoides. Cableá `COM` y `NO` de cada relé en serie con su solenoide. Dejá `NC` libre para que las válvulas queden sin alimentación cuando las bobinas del módulo estén desenergizadas. Mantené el secundario y el común de campo separados del GND lógico.

| Cable o terminal original | Destino |
| --- | --- |
| Primer borne `24 VAC` | Rama A del secundario. Conectar al común de campo y a una entrada CA de la fuente de 5 V. |
| Segundo borne `24 VAC` | Rama B del secundario. Derivar mediante el fusible de válvulas a los bornes `COM1` y `COM2` del módulo y mediante la protección de electrónica a la otra entrada CA de la fuente. |
| `C` | Rama A. Confirmá por borne aunque el color coincida con el del manual. |
| Estación `1` | Borne `NO1` del módulo. |
| Estación `2` | Borne `NO2` del módulo. |
| `MV` y estaciones restantes | Libres. |

## ESP32, RTC y control de los relés

Las señales de uso actual quedan en la hilera derecha del ESP32 de 38 pines, visto de frente con el USB abajo. Los pines reservados para el encoder quedan en la izquierda. Guiate por los números GPIO impresos en tu placa. [Pinout del ESP32-DevKitC V4](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#pin-layout)

| ESP32 clásico | Conexión |
| --- | --- |
| GPIO 21 | SDA del DS3231. |
| GPIO 22 | SCL del DS3231. |
| GPIO 23 | Entrada `IN1` del relé de la zona 1, activa en alto a 3,3 V. |
| GPIO 19 | Entrada `IN2` del relé de la zona 2, activa en alto a 3,3 V. |
| GPIO 18 | Ánodo del LED Wi-Fi a través de una resistencia de 330–1 kΩ provisional. Cátodo a GND lógico. |
| GPIO 4 | Pulsador de recuperación normalmente abierto entre GPIO 4 y GND lógico. |
| GND | GND del módulo de relés, unido al GND lógico. |
| 3V3, GND | VCC y GND del DS3231. Medí ambos pull-ups I²C a 3,3 V, incluidos los del módulo. Usá una pila compatible con él. |
| 5V/VIN, GND | Fuente de 5 V regulados según el modelo de DevKit. En banco usá una sola fuente de alimentación para el ESP32 o verificá que tu placa aísle USB de VIN. |

El módulo optoacoplado elegido especifica alimentación y disparo a 3,3 V. Poné el selector de ambos canales en **HIGH** y alimentá el módulo con 3,3 V regulados desde la fuente de 5 V. Compartí GND con el ESP32 y mantené las dos salidas de 3,3 V separadas si usás un regulador aparte para el módulo. Dimensioná ese regulador para las bobinas y el circuito del módulo. Confirmá en banco el nivel de disparo y la corriente de entrada con la placa recibida. [Ficha del módulo elegido](https://www.mercadolibre.com.ar/modulo-relay-rele-2-canales-optoacoplado-33v-high-y-low-ht/up/MLAU225339556)

Colocá un pull-down externo de **10 kΩ provisional** entre cada señal y GND lógico para mantener la entrada baja cuando el GPIO esté en alta impedancia. Verificá que los dos relés permanezcan inactivos durante arranque, reset y caída de alimentación. Si la placa llega a activar un relé en alguna de esas condiciones, corregí la etapa de control antes de conectar las válvulas. [Guía de hardware ESP32](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32/schematic-checklist.html) · [Hoja de datos DS3231](https://www.analog.com/media/en/technical-documentation/data-sheets/ds3231.pdf)

El firmware habilita el pull-up interno de GPIO 4. Conectá un pulsador normalmente abierto entre GPIO 4 y GND lógico. En reposo la entrada queda en alto y al pulsar pasa a bajo. Para ese pulsador alcanza con la resistencia interna. Mantenelo pulsado cinco segundos para restaurar el acceso de fábrica y olvidar el router. La programación y el ciclo en curso se conservan.

## Conectores para una ampliación futura

Podés dejar dos conectores sin montar. El firmware actual usa el bus I²C para el reloj y deja libres los tres GPIO del encoder.

| Conector | Pin del periférico | Conexión |
| --- | --- | --- |
| Display I²C | VCC, GND | 3V3 lógico y GND. Elegí un módulo que funcione a 3,3 V. |
| Display I²C | SDA, SCL | GPIO 21 y 22 respectivamente, en paralelo con el DS3231. |
| Encoder mecánico | A (CLK), B (DT) | GPIO 25 y GPIO 26 respectivamente. |
| Encoder mecánico | SW | GPIO 27, si el encoder tiene pulsador. |
| Encoder mecánico | Común, GND | GND lógico. Si es un módulo con VCC para sus pull-ups, conectalo a 3V3 lógico. |

El DS3231 usa la dirección `0x68`. Elegí un display con dirección distinta de las ya presentes y verificá que los pull-ups de SDA y SCL queden a 3,3 V. Si ambos módulos traen pull-ups, contá su resistencia equivalente en paralelo al verificar el bus. Para un encoder de contactos secos, la futura implementación puede habilitar los pull-ups internos en A, B y SW. El pulsador de recuperación conserva su GPIO 4. [Pinout del ESP32-DevKitC V4](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#pin-layout)

## Fuente y componentes

- ESP32 clásico de 38 pines, DS3231 con pila, módulo de dos relés electromecánicos a 3,3 V, regulador para el módulo, LED, resistencias y un pulsador normalmente abierto.
- Transformador existente si tiene margen, fuente de 5 V apta para entrada de 24 VCA o puente, filtro y buck, fusibles, borneras y supresores bidireccionales. Los valores y referencias son provisionales hasta identificar transformador, bobinas y relés.
- Como referencia, 24 VCA nominales alcanzan unos 34 V de pico antes del puente. Dimensioná puente, capacitor y buck para el pico máximo medido en vacío más tolerancia y transitorios. Comprobá que el filtrado mantenga la entrada del buck en rango bajo carga y que el puente y el fusible toleren la irrupción del capacitor. Medí la corriente RMS de entrada de la fuente de 5 V y sumale la corriente de arranque de una válvula según su ficha. Usá la VA del secundario y confirmá su margen y la caída de tensión durante el arranque real. Elegí fusibles para proteger cable y fuente según la corriente medida y sus curvas.
- Confirmá la capacidad de los contactos `COM` y `NO` para la carga inductiva real a 24 VCA, incluida la corriente de arranque del solenoide. La corriente máxima de la publicación por sí sola no especifica esa capacidad. Elegí la supresión bidireccional (MOV, TVS o red RC para CA) según las fichas del relé y del solenoide.

## Pruebas de banco

1. Con los solenoides desconectados, probá cada contacto `COM–NO` con una carga de 24 VCA durante arranque, reset con EN y caída de alimentación. Medí la corriente de carga para detectar pulsos y comprobá que en reposo ambos contactos queden abiertos.
2. Conectate al AP de fábrica y verificá que todavía se bloqueen las operaciones sobre las válvulas. Completá el alta en iPhone y Android, probando tanto la apertura del portal como el acceso manual a `http://192.168.4.1`. Reconectate con la clave personal y verificá que entre directamente.
3. Desde **Configuración**, sincronizá el reloj con el celular. Con la carga de prueba, programá las zonas a un minuto y elegí un turno cercano para el día actual. Medí que se apague la zona 1, que ambas queden apagadas un segundo y que solo después se active la zona 2. Probá **Detener riego** durante una zona activa y durante la pausa.
4. Durante un riego manual, cerrá el navegador, alejá el celular o apagá el router. Medí que el relé se desactive al llegar al límite de un minuto. Con el RTC válido, dejá iniciar el siguiente turno con el router apagado.
5. Cortá la alimentación del ESP32 durante unos 30 segundos en medio de un automático. Con la pila del RTC conectada, verificá que retome la parte pendiente sin repetir una zona terminada. Repetí con un corte superior a 60 segundos y confirmá que espere al próximo turno. Reiniciá en el minuto programado sin un ciclo iniciado y comprobá que las salidas sigan apagadas. Cortá la alimentación del RTC y retirale la pila para verificar el bloqueo del automático. Probá manual y después sincronizá la hora desde el celular.
6. Configurá el router desde el AP. Desde la red doméstica, verificá la IP y el acceso por `riego.local`, el pedido de contraseña y que se recuerde la sesión al volver a abrir el navegador. Dejá una sesión abierta y recuperá el acceso con el pulsador durante un ciclo. Una pulsación corta debe conservar la red. Al mantenerlo cinco segundos, verificá que cambie a las credenciales de fábrica, olvide el router, mantenga la programación y deje el ciclo activo. Volvé a personalizar la clave.
7. Probá la señal con el gabinete cerrado. Hacé una prueba con las válvulas solo después de verificar las salidas con la carga de prueba.
