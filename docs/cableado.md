# Cableado y puesta en marcha

El esquema empieza en el secundario aislado. Verificá la etiqueta, medí su tensión en CA en vacío y con carga, y confirmá la tensión y corriente de arranque de los dos solenoides antes de conectarlos. Identificá y etiquetá los tres conductores en sus bornes originales. El [manual adjunto](../Riego%20Manual%20Rain-Bird.pdf), sección XVI, páginas impresas 14–15, identifica el secundario de 24 VCA, el común `C`, las estaciones y `MV`.

## Esquema de baja tensión

```text
Secundario aislado (24 VCA nominales)
  A ───┬──────────────────────────────────────── común de válvulas C
       └─────────────────────────── ~ etapa 5 V CC
  B ───┬─ fusible válvulas ─┬─ COM1 → NO1 ────── conductor zona 1
       │                   └─ COM2 → NO2 ────── conductor zona 2
       └─ protección electrónica ── ~ etapa 5 V CC

  Etapa regulada 5 V ─────────────── 5V/VIN ESP32 y alimentación del módulo relé
  Retorno de 5 V ─────────────────── GND lógico (ESP32, RTC e interfaz)
  ESP32 3V3 ──────────────────────── VCC RTC y pull-ups de SDA/SCL
```

`C` es el retorno de campo de ambos solenoides. `COM1` y `COM2` son los contactos móviles de los relés. `GND` es la referencia de la electrónica. Mantené el secundario y el común de campo sin unir al GND lógico. Los relés 1 y 2 usan sus terminales normalmente abiertos, con NC libre.

| Cable o terminal original | Destino |
| --- | --- |
| Primer borne `24 VAC` | Rama A del secundario. Conectar al común de campo y a una entrada CA de la fuente de 5 V. |
| Segundo borne `24 VAC` | Rama B del secundario. Derivar mediante el fusible de válvulas a ambos COM y mediante la protección de electrónica a la otra entrada CA de la fuente. |
| `C` | Rama A. Confirmá por borne aunque el color coincida con el del manual. |
| Estación `1` | `NO1`. |
| Estación `2` | `NO2`. |
| `MV` y estaciones restantes | Libres. |
| Contactos de canales 3 y 4 del módulo | Libres. Fijá IN3 e IN4 al nivel inactivo especificado para la placa. |

## ESP32, RTC e interfaz de relé

| ESP32 clásico | Conexión |
| --- | --- |
| GPIO 21 | SDA del DS3231. |
| GPIO 22 | SCL del DS3231. |
| GPIO 25 | Zona 1, salida activa en alto hacia su interfaz. |
| GPIO 26 | Zona 2, salida activa en alto hacia su interfaz. |
| GPIO 27 | Ánodo del LED Wi-Fi a través de una resistencia de 330–1 kΩ provisional. Cátodo a GND lógico. |
| 3V3, GND | VCC y GND del DS3231. Medí ambos pull-ups I²C a 3,3 V, incluidos los del módulo. Usá una pila compatible con él. |
| 5V/VIN, GND | Fuente de 5 V regulados según el modelo de DevKit. En banco usá una sola fuente de alimentación para el ESP32 o verificá que tu placa aísle USB de VIN. |

Confirmá la polaridad, la corriente y los niveles de entrada IN antes de conectar GPIO. Para un módulo de 5 V activo en bajo, usá un MOSFET N de lógica de 3,3 V por canal, con drenador a IN y fuente a GND lógico. Verificá que IN tenga un pull-up a su nivel inactivo y que el MOSFET pueda absorber la corriente medida de IN. Para un módulo activo en alto, usá un buffer no inversor que entregue su nivel alto requerido, con salida apagada mediante habilitación o pull-down. Mantené 5 V fuera de los GPIO.

Preveé pull-down externos en los GPIO y en la compuerta o entrada de cada etapa (47 kΩ como punto de partida). Bloqueá ambas órdenes con una compuerta lógica por canal y una habilitación común. La habilitación debe exigir EN activo y supervisores de 3,3 V y 5 V en estado válido, con retardo de arranque y caída a nivel bajo antes de que la lógica pierda su rango de operación. Elegí supervisores y etapa lógica según las rampas de las fuentes y el comportamiento de los componentes sin alimentación. Para la variante con MOSFET, la compuerta a cero deja IN alto y los contactos abiertos. Los pull-down mantienen ese estado con los GPIO en alta impedancia. Verificá la secuencia real antes de conectar válvulas. [Guía de hardware ESP32](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32/schematic-checklist.html) · [Hoja de datos DS3231](https://www.analog.com/media/en/technical-documentation/data-sheets/ds3231.pdf)

## Fuente y componentes

- ESP32 clásico de 38 pines, DS3231 con pila, módulo de cuatro relés de 5 V, dos etapas de interfaz, supervisión de alimentación, LED y resistencias.
- Transformador existente si tiene margen, fuente de 5 V apta para entrada de 24 VCA o puente, filtro y buck, fusibles, borneras y supresores bidireccionales. Los valores y referencias son provisionales hasta identificar transformador, bobinas y relés.
- Como referencia, 24 VCA nominales alcanzan unos 34 V de pico antes del puente. Dimensioná puente, capacitor y buck para el pico máximo medido en vacío más tolerancia y transitorios. Comprobá que el filtrado mantenga la entrada del buck en rango bajo carga y que el puente y el fusible toleren la irrupción del capacitor. Medí la corriente RMS de entrada de la fuente de 5 V y sumale la corriente de arranque de una válvula según su ficha. Usá la VA del secundario y confirmá su margen y la caída de tensión durante el arranque real. Elegí fusibles para proteger cable y fuente según la corriente medida y sus curvas.
- Verificá en la ficha de cada relé la capacidad para carga inductiva en CA y la vida eléctrica con la tensión y corrientes de cierre y apertura de la bobina. Colocá un MOV, TVS bidireccional o red RC apta para CA en paralelo con cada bobina, según su ficha. Para MOV o TVS, elegí tensión de trabajo por encima del máximo normal y tensión de limitación y energía acordes al relé, al aislamiento y a la bobina. Para RC, comprobá la corriente de fuga y que el solenoide se libere. Una sola rueda libre de diodo corresponde a bobinas en CC. [Guía de supresión de Omron](https://www.ia.omron.com/support/faq/answer/36/faq02804/index.html)

## Pruebas de banco

1. Con los solenoides desconectados, medí ambos pares COM–NO durante arranque, reset con EN, caída lenta y cortes de 3,3 V y 5 V. Usá un osciloscopio o analizador con una señal de prueba aislada de CA para detectar cierres breves. Ambos contactos deben quedar abiertos hasta una orden válida.
2. Con RTC sincronizado y una carga de prueba, programá las zonas a un minuto y fijá un horario futuro cercano. Medí que abra zona 1, que ambas estén abiertas alrededor de un segundo y que solo después cierre zona 2. Probá `/detener` durante zona activa y durante la pausa.
3. Mientras corre una zona manual, bloqueá el acceso a Telegram o apagá el router. Medí que abra el contacto al cumplirse el minuto. Con el RTC válido, dejá iniciar el siguiente turno offline.
4. Reiniciá durante el minuto programado y cortá la alimentación durante un ciclo. Verificá que no se inicie ni reanude. Cortá la alimentación del RTC y retirale la pila, reiniciá sin red y confirmá que el automático quede bloqueado. Reconectá el RTC y el Wi-Fi para recuperar la hora por NTP.
5. Probá `/estado` desde dos chats privados autorizados, un tercer remitente, un grupo y con la lista vacía. Probá enviar un manual con el equipo offline, volver a conectar y verificar que no se ejecute. Comprobá que una pérdida de Wi-Fi con credenciales guardadas deje el portal cerrado. Para probar el alta de nuevo, usá `borrar-config` por USB. Hacé una prueba final con válvulas solo después de verificar los contactos con la carga de prueba.
