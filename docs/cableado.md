# Cableado y puesta en marcha · R03.3

La entrada es el secundario aislado de **24 VCA** del Rain Bird. Identificá A, B, el común C y los dos conductores de estación antes de moverlos. El manual identifica las borneras en la sección XVI, páginas impresas 14–15. [Manual del Rain Bird E-Class](https://github.com/pablopeu/riego/blob/a54fec7/Riego%20Manual%20Rain-Bird.pdf)

[Descargar el proyecto KiCad R03.3 con STEP, archivos láser, lista de materiales y reportes](Riego_KiCad_R03.3_XL4015.zip).

## Esquema general

![Plano general R03.3, con rectificación de 24 VCA, XL4015 único a 3,3 V y control de dos válvulas.](img/circuito-general.svg)

Los fusibles alimentan ramas distintas. **F1** protege la electrónica antes del puente de cuatro diodos **D1–D4**. **F2** protege la CA de las válvulas. El borne común de campo **C** va a **AC_A**, separado de GND de continua. El puente rectificador comparte el secundario y la delimitación de sectores en la placa es física.

## Alimentación

El único buck es un **XL4015 ajustado a 3,3 V**. Alimenta el pin **3V3** del DevKit a través de **JUSB1**, y al RTC y al módulo externo de relés por sus ramas. En servicio, colocá el puente de JUSB1. Para programar por USB, desconectá los 24 VCA y abrí JUSB1 antes de conectar el cable.

| Ref. | Función |
| --- | --- |
| D1–D4 | Puente con 1N5408. La banda marca el cátodo y corresponde al pad 1. |
| C1 | 680 µF / 63 V, valor inicial de filtro. Positivo a VRECT y negativo a GND_RAW. |
| C2 | 470 µF cerca de JREL1, en la rama del módulo de relés. |
| C3, C4 | 100 µF y 100 nF cerca de la alimentación del DevKit. |
| U2 | XL4015 de 54 × 24 mm sobre separadores aislantes. Los cuatro pads de 7 × 3,2 mm forman un rectángulo de 50 × 20 mm entre centros. Confirmá los puntos de montaje sobre el módulo real. |
| U3 | DS3231 ZS-042 de 38–39 × 23 mm. Soldá una tira recta de cuatro pines en los agujeros del extremo corto y montala con la pila hacia arriba. El conector de seis pines queda libre. |

**Antes de fabricar**, medí el pico de VRECT en vacío, durante el arranque y corte de una válvula, y con las tolerancias del transformador y de red consideradas. El XL4015 admite **36 VCC en operación** y **40 VCC de máximo absoluto**. El límite de un módulo puede ser menor por su capacitor o por otros componentes. Con 24 VCA nominales el pico ideal es 33,9 V antes de las caídas del puente. Con 30 VCA en el secundario llega a 42,4 V. Si el módulo no tiene margen, elegí un buck de 3,3 V con mayor rango de entrada y verificá sus conexiones. [Ficha XL4015](https://www.xlsemi.com/datasheet/XL4015-EN.pdf) · [Alimentación del ESP32-DevKitC](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#power-supply-options)

Dimensioná F1 y F2 por la corriente de arranque de la válvula y los pulsos de carga de C1. Comprobá la tensión y el rizado a 3,3 V durante ráfagas Wi-Fi y conmutación de relés, y la capacidad de los contactos para la carga inductiva a 24 VCA. En TP1 medí VRECT respecto de **GND_RAW** en C1 negativo o IN− de U2. Usá **TP2 (GND)** para TP3 (3,3 V), TP4 (GPIO 23) y TP5 (GPIO 19).

## Bornes y conectores

| Ref. | Pines en el orden del proyecto KiCad |
| --- | --- |
| JAC1 | B, A del secundario aislado de 24 VCA. |
| JFIELD1 | C, zona 1, zona 2. |
| JCONTACT1 | NO1, NO2, COM. Llevá COM a ambos contactos COM del módulo y dejá NC libres. |
| JREL1 | 3,3 V, GND, IN1 (GPIO 23), IN2 (GPIO 19). Seleccioná HIGH en los dos canales. |
| JLED1 | Ánodo (GPIO 18 por 680 Ω), cátodo (GND). |
| JSW1 | GPIO 4 y GND. Usá un pulsador normalmente abierto. |
| U3, JLCD1 | 1 SCL (GPIO 22), 2 SDA (GPIO 21), 3 VCC a 3,3 V, 4 GND. |
| JENC1 | 3,3 V, A (GPIO 25), B (GPIO 26), SW (GPIO 27), GND. |
| JRAIN1 | 1 NC del sensor → GPIO 13 por R4 de 1 kΩ. 2 COM del sensor → GND lógico. |

JLCD1 y JENC1 son opcionales. Mantené los pull-ups de I²C a **3,3 V** y verificá la dirección del display frente al DS3231 en `0x68`. En el ZS-042, si usás una CR2032 y la placa tiene un circuito de carga, abrilo retirando su diodo o resistencia en serie. Confirmá que quedó interrumpido antes de insertar la pila. [Circuito del ZS-042](https://dctrl.fi-b.unam.mx/~salva/Curso_AIDA_TIVA%20enero%202022/Docs_CIBM_SEIC/Info_RTR_DS3231/Diagrama%20y%20foto%20de%20%20Modulo%20ZS-042.pdf)

JRAIN1 admite un **contacto seco normalmente cerrado** de un sensor higroscópico cableado. Usá los dos conductores del interruptor, sin inyectar tensión ni compartir el común de las válvulas. La bornera puede quedar vacía. Su lectura y el bloqueo por lluvia se implementarán en una revisión de firmware posterior. [Conexión NC de referencia](https://www.hunterirrigation.com/support/rain-clik-components)

Para verificar JRAIN1 con la placa sin alimentación y el ESP32 retirado, medí aproximadamente 1 kΩ entre el borne 1 y el pad GPIO 13 de U1, y continuidad entre el borne 2 y TP2.

## PCB y láser

La [guía de generación de archivos para láser](flujo-laser-pcb.md) explica cómo regenerar los SVG y DXF desde KiCad y cómo adaptar el flujo a otra placa.

En el ZIP, abrí `Riego_R03.kicad_pro`. La placa mide **149,86 × 86,36 mm**, tiene cobre funcional en **B.Cu** y lleva tres puentes aislados por arriba. Los pads del ESP32 miden **1,92 × 3,70 mm**. Los conectores de 2,54 mm usan pads oblongos de hasta **1,98 × 2,90 mm**. El plano marca pin 1, polaridades y entradas de cables. [Plano de montaje](img/PCB_R03.3_montaje.svg)

1. Cargá el SVG de quemado como relleno. El negro es lo que se elimina del cobre, incluida la zona de antena. [Quemado del cobre](laser/R03.3_01_QUEMADO_COBRE.svg)
2. Cargá el SVG de taladros como contornos en una operación aparte y aplicá la potencia de perforación. Los círculos representan el diámetro final y están agrupados por medida. [Círculos de taladro](laser/R03.3_02_TALADROS.svg)

Los dos SVG tienen la misma página de **149,86 × 86,36 mm**, a escala 1:1 y con el espejo de la cara del cobre incorporado. Importalos conservando el origen de página y comprobá su superposición antes de correr el trabajo. Se conserva el **82,96 % del cobre** mediante planos conectados e islas de cobre aisladas donde no llega un plano. El ZIP contiene también los DXF. [Vista positiva del cobre retenido](img/PCB_R03.3_cobre.svg)

Presentá sobre una impresión 1:1 el DevKit, el XL4015, el RTC, C1 y los portafusibles antes de preparar el cobre. Marcá los agujeros de montaje del XL4015 sobre el módulo real. Respetá la zona de antena indicada y retirale todo el cobre. Las referencias RV1/RV2 reservan supresión bidireccional para 24 VCA. Elegí el componente con la ficha del solenoide y confirmá su huella antes de poblarlo.

## Pruebas de banco

1. Con los solenoides desconectados, probá cada contacto `COM–NO` con una carga de 24 VCA durante arranque, reset con EN y caída de alimentación. Medí la corriente de carga para detectar pulsos y comprobá que en reposo ambos contactos queden abiertos.
2. Conectate al AP de fábrica y verificá que todavía se bloqueen las operaciones sobre las válvulas. Completá el alta en iPhone y Android, probando tanto la apertura del portal como el acceso manual a `http://192.168.4.1`. Reconectate con la clave personal y verificá que entre directamente.
3. Desde **Configuración**, sincronizá el reloj con el celular. Con la carga de prueba, programá las zonas a un minuto y elegí un turno cercano para el día actual. Medí que se apague la zona 1, que ambas queden apagadas un segundo y que solo después se active la zona 2. Probá **Detener riego** durante una zona activa y durante la pausa.
4. Durante un riego manual, cerrá el navegador, alejá el celular o apagá el router. Medí que el relé se desactive al llegar al límite de un minuto. Con el RTC válido, dejá iniciar el siguiente turno con el router apagado.
5. Cortá la alimentación del ESP32 durante unos 30 segundos en medio de un automático. Con la pila del RTC conectada, verificá que retome la parte pendiente sin repetir una zona terminada. Repetí con un corte superior a 60 segundos y confirmá que espere al próximo turno. Reiniciá en el minuto programado sin un ciclo iniciado y comprobá que las salidas sigan apagadas. Cortá la alimentación del RTC y retirale la pila para verificar el bloqueo del automático. Probá manual y después sincronizá la hora desde el celular.
6. Configurá el router desde el AP. Desde la red doméstica, verificá la IP y el acceso por `riego.local`, el pedido de contraseña y que se recuerde la sesión al volver a abrir el navegador. Dejá una sesión abierta y recuperá el acceso con el pulsador durante un ciclo. Una pulsación corta debe conservar la red. Al mantenerlo cinco segundos, verificá que cambie a las credenciales de fábrica, olvide el router, mantenga la programación y deje el ciclo activo. Volvé a personalizar la clave.
7. Probá la señal con el gabinete cerrado. Hacé una prueba con las válvulas solo después de verificar las salidas con la carga de prueba.
