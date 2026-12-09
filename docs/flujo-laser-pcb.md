# Generación de archivos para grabado láser de PCB

Referencia para reproducir la salida de Riego y adaptar el flujo a otros PCB monocapa. La entrada es el proyecto de KiCad con el ruteado, los taladros y las zonas ya definidos. La salida para el láser son dos archivos independientes, uno para retirar cobre y otro para los círculos de taladro.

## Preparar el proyecto en KiCad

1. Cerrá el perímetro en `Edge.Cuts`. En Riego todo el cobre funcional está en `B.Cu`. Los cruces se resuelven con puentes de alambre aislado por arriba.
2. Dimensioná los pads para la broca y el anillo de cobre que necesitás conservar. Verificá el margen real con un cupón del mismo laminado. Reservá las áreas que deben quedar libres de cobre, como la zona de la antena.
3. Rellená las zonas en KiCad y guardá el PCB. Conservá cobre conectado a GND u otra red cuando el diseño lo admita. Las islas agregadas para reducir el trabajo del láser quedan explícitamente aisladas y se verifican como tales.
4. Ejecutá ERC y DRC con paridad esquemática. Resolvé las infracciones y las conexiones pendientes antes de exportar. Repetí el relleno y las comprobaciones después de cualquier cambio en el PCB.

## Regenerar los archivos de Riego

Necesitás KiCad 9, `unzip` y un Python que pueda importar `pcbnew`, `shapely` (versión 2) y `ezdxf`. En Debian, usá un intérprete compatible con el `pcbnew` instalado por KiCad. El exportador está en `Riego_R03/Herramientas/exportar_laser.py` dentro del ZIP. [Proyecto KiCad Riego R03.2](Riego_KiCad_R03.2_XL4015.zip)

Desde la raíz del repositorio:

```sh
directorio_laser=$(mktemp -d)
unzip -q docs/Riego_KiCad_R03.2_XL4015.zip -d "$directorio_laser"
cd "$directorio_laser/Riego_R03"
python3 -c 'import pcbnew, shapely, ezdxf'
kicad-cli sch erc --format json --exit-code-violations -o ERC_R03.json Riego_R03.kicad_sch
kicad-cli pcb drc --schematic-parity --format json --exit-code-violations -o DRC_R03.json Riego_R03.kicad_pcb
python3 Herramientas/exportar_laser.py .
```

Si estás trabajando en una revisión editada, ejecutá los últimos tres comandos sobre esa copia con las zonas rellenadas y guardadas.

## Cómo se construyen las salidas

- **Quemado.** El exportador toma el cobre real de `B.Cu` de KiCad, incluidas las zonas rellenas y las islas deliberadas. Resta ese cobre del contorno de la placa. El negro del SVG representa lo que se retira. El relleno par/impar conserva los huecos internos de la geometría.
- **Taladros.** Cada perforación circular se exporta por su centro y diámetro, agrupada por medida. El SVG contiene solamente círculos sin relleno. Los agujeros sin posición definida, como los de montaje del XL4015 en Riego, se marcan después de presentar el componente real.
- **Escala y cara.** Los dos SVG comparten página en milímetros y el mismo espejo horizontal para mirar desde el cobre. Si `(x, y)` son coordenadas en KiCad, el centro en SVG queda en `(xmax - x, y - ymin)`. El DXF usa `(xmax - x, ymax - y)` porque su eje vertical crece hacia arriba.

| Archivo | Uso |
| --- | --- |
| `Laser/01_QUEMADO_COBRE.svg` | Pasada de aislamiento por relleno. |
| `Laser/02_TALADROS.svg` | Pasada independiente para los círculos, con su propia potencia. |
| `Laser/01_Aislamiento.dxf`, `02_Taladros.dxf`, `03_Perimetro.dxf` | Equivalentes DXF por operación. |
| `Laser/00_Trabajo_laser.dxf` | Conjunto DXF con capas separadas para aislamiento, taladros y perímetro. |
| `PCB_cobre_inferior.svg`, `PCB_aislado.svg` | Vistas positivas del cobre retenido para inspección. |
| `Taladros_y_pads.csv` | Referencias y coordenadas vistas desde la cara de componentes. |
| `Geometria_verificada.json` | Informe de taladros, cobre retenido, separaciones y comprobaciones de geometría. |

## Qué verificar antes del trabajo

1. Revisá ERC, DRC y `Geometria_verificada.json`. El exportador simula las perforaciones y verifica la continuidad de cada segmento de red en cobre, el aislamiento entre redes, las islas previstas y el área sin cobre. Los puentes de alambre se montan por separado según `Puentes.csv`.
2. Comprobá que SVG y DXF representen las mismas regiones de quemado, y que coincidan los diámetros y centros de todos los círculos. En R03.2, la referencia es una página de **149,86 × 86,36 mm** con **113 círculos**. Los archivos publicados son [quemado](laser/R03.2_01_QUEMADO_COBRE.svg) y [taladros](laser/R03.2_02_TALADROS.svg).
3. Importá los archivos al **100 %**, conservando el origen de página de ambos. Si el programa láser centra cada dibujo al importar, corregí la posición usando la página completa como referencia. Superponé los círculos con la vista del cobre retenido y comprobá varios pads alejados entre sí. Configurá una operación de relleno para el quemado y otra de línea para los círculos.
4. Probá cada operación en un cupón del mismo laminado con la máquina que vas a usar. En la placa terminada, revisá el anillo que queda alrededor de los taladros y medí continuidad y aislamiento con multímetro antes de soldar o alimentar.

## Adaptar a otro PCB

El script de Riego fija el nombre `Riego_R03.kicad_pcb` y las dimensiones de esa placa. Cambiá esas referencias y revisá los criterios de separación, zona de antena e islas según el nuevo diseño. La versión actual está preparada para cobre inferior monocapa, pistas sin vías, pads redondos, rectangulares u oblongos y agujeros circulares. Si la placa usa ranuras, formas de pad adicionales o cobre en ambas caras, adaptá el exportador y las comprobaciones de geometría antes de usarlo. Conservá juntos el proyecto fuente, las dos salidas del láser y los informes de la misma revisión.
