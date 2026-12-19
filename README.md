# Rewarped 64

Herramientas para recompilar de forma estática un juego de plataformas de PSX a partir de **tu propia copia del disco**, con el objetivo de ejecutarlo en PC y en N64 (emulador y consola real con Expansion Pak).

Proyecto personal, sin ánimo de lucro y sin relación con los titulares de los derechos del juego ni con los fabricantes de las consolas.

## Qué hay aquí y qué no

- **Hay**: scripts de análisis, extracción y (en curso) recompilación.
- **No hay**: imágenes de disco, ficheros del juego, código del juego ni ROM generadas. Nada de eso entra en el repositorio ni se distribuye. Hace falta un volcado propio del disco original.

## Estado

En fase de análisis: lectura del disco, medida de los datos y búsqueda de las funciones del ejecutable. Todavía no hay nada jugable.

## Uso

Requiere Python 3. La imagen del disco va en la raíz del repositorio (git la ignora).

```sh
python -I tools/unecm.py "<imagen>.bin.ecm" "<imagen>.bin"    # solo si viene en .ecm
python -I tools/isols.py "<imagen>.bin" extracted/usa          # lista y extrae los ficheros
python -I tools/nsfstat.py extracted/usa                       # tamaño de los niveles por tipo de página
python -I tools/entrystat.py extracted/usa                     # tamaño por tipo de entrada
python -I tools/analyze.py extracted/usa/<ejecutable>          # funciones y uso del hardware
```

## Plan

1. Análisis del disco y del ejecutable.
2. Recompilación del código a C con una capa de hardware para PC.
3. Capa de hardware para N64 con [libdragon](https://libdragon.dev), probada en [ares](https://ares-emu.net).
4. Consola real.

Las decisiones y su porqué están en [`docs/decisiones.md`](docs/decisiones.md).
