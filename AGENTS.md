# Rewarped 64

Recompilación estática de un juego de PSX, a partir de la copia propia del disco, para ejecutarlo en PC y en N64 (emulador ares y consola real con Expansion Pak y flashcart). Proyecto personal: se trabaja sobre imágenes de disco propias y nada que salga de ellas entra en el repo.

**El repo es público** (GitHub `OskarLGS/rewarped64`, excepción a la norma de Forgejo): antes de cada commit, comprobar que no entra ningún fichero del juego, desensamblado, código recompilado ni dato personal. La carpeta local se sigue llamando `crash64warped`.

Normas comunes y conocimiento: `~/cerebro/AGENTS.md` (no repetir aquí lo que ya está allí).

## Estado
- **Familia:** personal
- **Publicado:** no se publica
- **En curso:** desensamblado del ejecutable USA, desde 19-12-2026
- **Siguiente:** resolver los 45 saltos indirectos del ensamblador a mano y montar el recompilador a C con una capa de hardware para PC

## Cómo se ejecuta
```sh
# Las imágenes de disco van en la raíz del repo (ignoradas por git)
python -I tools/unecm.py "<imagen>.bin.ecm" "<imagen>.bin"   # solo si viene en .ecm
python -I tools/isols.py "<imagen>.bin" extracted/usa         # lista y extrae los ficheros
python -I tools/nsfstat.py extracted/usa                      # tamaño por tipo de página
python -I tools/entrystat.py extracted/usa                    # tamaño por tipo de entrada y código nativo
python -I tools/analyze.py extracted/usa/SCUS_942.44 build/usa/functions.txt   # funciones y uso del hardware
```

## Arquitectura
- `tools/` — scripts de análisis y extracción de las imágenes de disco.
- `extracted/` — ficheros sacados de los discos (ignorado por git).
- `build/` — todo lo generado: listas de funciones, y más adelante el C recompilado (ignorado por git).

## Lo medido en los discos (19-12-2026)
- Ejecutable: 334 KB, carga en `0x80010000`, entrada en `0x800489F8` (USA `SCUS_942.44`, Europa `SCES_014.20`).
- Niveles: ficheros `.NSF` hechos de páginas de 64 KB, con su índice `.NSD`. USA 42 ficheros y 149,6 MB; Europa 46 y 201,7 MB.
- El resto del disco no es del juego: una demo de otro juego (55 MB) y relleno (42 MB).
- USA sin páginas repetidas: 134 MB; con zlib por página: 79 MB. Las entradas sin repetir suman solo 68 MB (las páginas llevan mucho hueco), así que reempaquetando por entradas debería caber en un cartucho de 64 MB. Sin comprobar todavía.
- Europa pesa más por las voces: 40,9 MB frente a 8,7 MB (cinco idiomas).
- 54 de las 118 entradas de código de objetos (GOOL) de USA contienen lo que parece MIPS nativo (`jr ra` alineado). El recompilador tiene que tratar también ese código, no solo el ejecutable.

## Lo medido en el ejecutable USA (19-12-2026)
- 1.268 funciones encontradas y 76.631 instrucciones alcanzadas. De ellas, 724 funciones salen de suposiciones (prólogo sin referencia, dirección construida en código, o lo que empieza justo tras el final de otra función): se descartan las que tropiezan con una instrucción inválida, pero no están verificadas una a una.
- Quedan 9,1 KB sin alcanzar antes de `0x8005DDC4`: la mitad son datos (textos y tablas de punteros al principio y entre las librerías) y hay al menos un bloque de 1,5 KB de código válido en `0x80042648` al que no se llega.
- 30 tablas de saltos resueltas y 45 saltos indirectos sin resolver, casi todos entre `0x80038E28` y `0x80042ED4` (el ensamblador a mano). Hay que mirarlos uno a uno: probablemente usan otros registros como dirección de retorno, no son tablas.
- Apenas toca el hardware directamente: 39 llamadas distintas a la BIOS, 3 accesos a temporizadores y 2 al chip de sonido; gráficos, CD y mando pasan por las librerías enlazadas en el ejecutable. Usa mucho la memoria rápida (scratchpad).
- Coprocesador 3D: 9 órdenes distintas (MVMVA, RTPT, RTPS, DPCS, AVSZ4, NCLIP, AVSZ3, DPCT, GPL).
- La versión europea tiene la misma estructura, con las direcciones desplazadas (comprobado solo con el primer pase del análisis).

## Decisiones
En `docs/decisiones.md`, con su porqué.

## Trampas propias
- `tools/unecm.py` deja a cero los bytes de corrección de errores: la imagen que genera sirve para leer datos, no es idéntica bit a bit al disco.
- Ejecutar los scripts con `python -I` y desde fuera de `extracted/`.
