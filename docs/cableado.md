# Cableado y puesta en marcha

El esquema empieza en el secundario aislado. Verificá la etiqueta, medí su tensión en CA en vacío y con carga, y confirmá la tensión y corriente de arranque de los dos solenoides antes de conectarlos. Identificá y etiquetá los tres conductores en sus bornes originales. El [manual adjunto](../Riego%20Manual%20Rain-Bird.pdf), sección XVI, páginas impresas 14–15, identifica el secundario de 24 VCA, el común `C`, las estaciones y `MV`.

## Esquema de baja tensión

![Plano general del circuito, con rectificación de 24 VCA, filtro, step-down de 5 V y control de las dos válvulas.](img/circuito-general.svg)

```text
Secundario aislado (24 VCA nominales)
  A ───┬──────────────────────────────────────── común de válvulas C
       └─────────────────────────── ~ BR1
  B ───┬─ F1 ──────────────┬─ COM1 → NO1 ──── conductor zona 1
       │                   └─ COM2 → NO2 ──── conductor zona 2
       └─ F2 ────────────────────── ~ BR1

  BR1+ ── VRECT+ ──┬──────── VIN del step-down U1
                   └─ C1 (+)
  BR1− ── GND ─────┬──────── GND común de la electrónica
                   └─ C1 (−)

  U1 VOUT +5V ─────┬──────── JP1 ── 5V/VIN del ESP32
                   └─ U2 (3,3 V) ── VCC del módulo de relés
  ESP32 3V3 ──────────────── VCC RTC y pull-ups de SDA/SCL
```

`C` es el retorno de campo de ambos solenoides. Cableá `COM` y `NO` de cada relé en serie con su solenoide. Dejá `NC` libre para que las válvulas queden sin alimentación cuando las bobinas del módulo estén desenergizadas. Mantené el secundario y el común de campo separados del GND lógico.

| Cable o terminal original | Destino |
| --- | --- |
| Primer borne `24 VAC` | Rama A del secundario. Conectar al común de campo y a un borne `~` de BR1. |
| Segundo borne `24 VAC` | Rama B del secundario. Derivar mediante el fusible de válvulas a los bornes `COM1` y `COM2` del módulo y mediante F2 al otro borne `~` de BR1. |
| `C` | Rama A. Confirmá por borne aunque el color coincida con el del manual. |
| Estación `1` | Borne `NO1` del módulo. |
| Estación `2` | Borne `NO2` del módulo. |
| `MV` y estaciones restantes | Libres. |

## Alimentación y referencias para el PCB

El PCB recibe únicamente el **secundario aislado de 24 VCA**. El puente rectifica la rama electrónica y C1 filtra la salida antes del step-down. Las válvulas conservan su rama de **24 VCA**, conmutada por `COM–NO`.

| Ref. | Función y criterio de dimensionamiento |
| --- | --- |
| J1, J2 | Bornes de entrada A/B y de campo C/1/2. Elegí paso y corriente según los cables y las válvulas. |
| F1 | Fusible de la rama de válvulas. Dimensioná por la corriente de arranque de una bobina y la capacidad del cableado. |
| F2 | Fusible de electrónica, antes del puente. Elegí la curva para que tolere el arranque de C1 y limite una falla en esa rama. |
| BR1 | Puente rectificador de onda completa. Como punto de partida, **200 V de tensión inversa y 2 A nominales o más**. Verificá la corriente de pico de carga de C1 y la disipación con el encapsulado elegido. |
| C1 | Electrolítico de **1000 µF / 80 V** como valor inicial. Positivo a `VRECT+`, negativo a `GND`. Confirmá el rizado, la corriente de rizado admisible y el tamaño real del capacitor. |
| U1 | Módulo buck de **5 V fijos**. Tomá como referencia el **Pololu 5267**, con hasta 72 V CC de entrada en operación y 1,1 A continuos típicos a 48 V de entrada. Confirmá su corriente disponible a la tensión real y la temperatura del gabinete. Su pin EN queda libre para habilitarlo por defecto. [Ficha del módulo](https://www.pololu.com/product/5267) |
| U2 | Regulador de **3,3 V** alimentado desde `+5V`, para la placa de relés. Dimensioná según el consumo medido del módulo y seguí la ficha de U2 para los capacitores de entrada y salida. Si usás un regulador lineal, revisá su disipación de `(5 − 3,3) × I` en vatios, con I en amperes. |
| JP1 | Puente removible en la alimentación de 5 V del DevKit. Cerrado en servicio. Retiralo para aislar el pin 5V/VIN al programar por USB. |
| U3, K1/K2 | Módulos del ESP32 y de relés. Medí el paso y la separación de las hileras del DevKit y la posición de los bornes o conectores del módulo real antes de asignar huellas. |

Con **24 VCA nominales**, el pico del secundario es de unos **34 V** antes de descontar la caída en el puente. Si el transformador entrega **30 VCA en vacío**, el pico ideal llega a **42,4 V**. Por eso el plano usa un buck con margen sobre los 40 V del LM2596 común. El capacitor carga en cada semiciclo. A 50 Hz el rizado se repite a 100 Hz y, como primera aproximación, `ΔV ≈ I / (100 × C)`, con la corriente media del lado rectificado en amperes y C en faradios. Dimensioná con la tensión medida a plena carga y en vacío, incluidos arranque y corte de las válvulas. [Guía de rectificación de Hammond](https://www.hammfg.com/pdf/5c007.pdf) · [Ficha del LM2596](https://www.ti.com/lit/ds/symlink/lm2596.pdf)

### Redes de alimentación y colocación

| Red | Puntos que conecta |
| --- | --- |
| `AC_A` | J1 A, J2 C y un borne `~` de BR1. |
| `AC_B` | J1 B y las entradas de F1 y F2. |
| `AC_VALV`, `AC_RECT` | F1 a ambos `COM`. F2 al otro borne `~` de BR1. |
| `ZONA_1`, `ZONA_2` | `NO1` a J2/1 y `NO2` a J2/2, respectivamente. |
| `VRECT+` | BR1 positivo, C1 positivo y U1 VIN. |
| `GND` | BR1 negativo, C1 negativo y todos los retornos de CC. El común C queda en `AC_A`. |
| `+5V` | U1 VOUT, entrada de U2 y entrada de JP1. |
| `+5V_ESP` | Salida de JP1 y pin 5V/VIN del ESP32. |
| `+3V3_REL` | U2 OUT y VCC del módulo de relés. |
| `+3V3_LOG` | 3V3 del ESP32, RTC, bus I²C y conectores opcionales de lógica. |

- Ubicá BR1, C1 y U1 juntos. Mantené corto el lazo de carga del puente y el de entrada del buck. Si U1 va unido por cables, verificá en su ficha el capacitor de entrada local y medí los picos en VIN. [Notas de conexión de Pololu](https://www.pololu.com/product/5267)
- Llevá el retorno de U2 cerca del regulador de 5 V, de modo que la corriente de las bobinas no atraviese la referencia del RTC. Mantené los bornes y recorridos de CA apartados de I²C y del encoder. Dejá puntos de prueba en `VRECT+`, `+5V`, `+3V3_REL` y `GND`.
- Ubicá la antena del ESP32 al borde de la placa o sobresaliendo de ella. Si queda dentro del PCB, reservá la zona libre de cobre, pistas y componentes que indica Espressif. [Guía de disposición del ESP32](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32/pcb-layout-design.html)
- Antes de conectar el DevKit, medí **5 V** en U1 y **3,3 V** en U2 con una carga de prueba. Después probá con el ESP32 y las válvulas y comprobá que ninguna alimentación caiga fuera de rango cuando conmute un relé. Para programar por USB, desconectá los 24 VCA, comprobá que se descargó la salida de U1 y retirale el puente a JP1. [Alimentación del ESP32-DevKitC](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#power-supply-options)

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
- Transformador existente si tiene margen, puente rectificador, capacitor de filtro y módulo buck de 5 V, fusibles, borneras y supresores bidireccionales. Los valores y referencias son provisionales hasta identificar transformador, bobinas y relés.
- Confirmá el margen del transformador midiendo la corriente RMS total del secundario y la caída de tensión al arrancar una válvula con la electrónica encendida. La corriente de entrada del puente tiene pulsos de carga y requiere verificar el margen en VA del transformador.
- Confirmá la capacidad de los contactos `COM` y `NO` para la carga inductiva real a 24 VCA, incluida la corriente de arranque del solenoide. La corriente máxima de la publicación por sí sola no especifica esa capacidad. Elegí la supresión bidireccional (MOV, TVS o red RC para CA) según las fichas del relé y del solenoide.

## Pruebas de banco

1. Con los solenoides desconectados, probá cada contacto `COM–NO` con una carga de 24 VCA durante arranque, reset con EN y caída de alimentación. Medí la corriente de carga para detectar pulsos y comprobá que en reposo ambos contactos queden abiertos.
2. Conectate al AP de fábrica y verificá que todavía se bloqueen las operaciones sobre las válvulas. Completá el alta en iPhone y Android, probando tanto la apertura del portal como el acceso manual a `http://192.168.4.1`. Reconectate con la clave personal y verificá que entre directamente.
3. Desde **Configuración**, sincronizá el reloj con el celular. Con la carga de prueba, programá las zonas a un minuto y elegí un turno cercano para el día actual. Medí que se apague la zona 1, que ambas queden apagadas un segundo y que solo después se active la zona 2. Probá **Detener riego** durante una zona activa y durante la pausa.
4. Durante un riego manual, cerrá el navegador, alejá el celular o apagá el router. Medí que el relé se desactive al llegar al límite de un minuto. Con el RTC válido, dejá iniciar el siguiente turno con el router apagado.
5. Cortá la alimentación del ESP32 durante unos 30 segundos en medio de un automático. Con la pila del RTC conectada, verificá que retome la parte pendiente sin repetir una zona terminada. Repetí con un corte superior a 60 segundos y confirmá que espere al próximo turno. Reiniciá en el minuto programado sin un ciclo iniciado y comprobá que las salidas sigan apagadas. Cortá la alimentación del RTC y retirale la pila para verificar el bloqueo del automático. Probá manual y después sincronizá la hora desde el celular.
6. Configurá el router desde el AP. Desde la red doméstica, verificá la IP y el acceso por `riego.local`, el pedido de contraseña y que se recuerde la sesión al volver a abrir el navegador. Dejá una sesión abierta y recuperá el acceso con el pulsador durante un ciclo. Una pulsación corta debe conservar la red. Al mantenerlo cinco segundos, verificá que cambie a las credenciales de fábrica, olvide el router, mantenga la programación y deje el ciclo activo. Volvé a personalizar la clave.
7. Probá la señal con el gabinete cerrado. Hacé una prueba con las válvulas solo después de verificar las salidas con la carga de prueba.
