# crash64warped

Recompilación estática del juego de PSX de Oskar para ejecutarlo en PC y en N64 (emulador ares y consola real con Expansion Pak y flashcart). Proyecto personal: se trabaja sobre sus propias imágenes de disco y nada que salga de ellas entra en el repo.

Normas comunes y conocimiento: `~/cerebro/AGENTS.md` (no repetir aquí lo que ya está allí).

## Estado
- **Familia:** personal
- **Publicado:** no se publica
- **En curso:** análisis de los discos, desde 19-12-2026
- **Siguiente:** desensamblar el ejecutable USA y montar el recompilador a C con una capa de hardware para PC

## Cómo se ejecuta
```sh
# Las imágenes de disco van en la raíz del repo (ignoradas por git)
python -I tools/unecm.py "<imagen>.bin.ecm" "<imagen>.bin"   # solo si viene en .ecm
python -I tools/isols.py "<imagen>.bin" extracted/usa         # lista y extrae los ficheros
python -I tools/nsfstat.py extracted/usa                      # tamaño por tipo de página
python -I tools/entrystat.py extracted/usa                    # tamaño por tipo de entrada y código nativo
```

## Arquitectura
- `tools/` — scripts de análisis y extracción de las imágenes de disco.
- `extracted/` — ficheros sacados de los discos (ignorado por git).

## Lo medido en los discos (19-12-2026)
- Ejecutable: 334 KB, carga en `0x80010000`, entrada en `0x800489F8` (USA `SCUS_942.44`, Europa `SCES_014.20`).
- Niveles: ficheros `.NSF` hechos de páginas de 64 KB, con su índice `.NSD`. USA 42 ficheros y 149,6 MB; Europa 46 y 201,7 MB.
- El resto del disco no es del juego: una demo de otro juego (55 MB) y relleno (42 MB).
- USA sin páginas repetidas: 134 MB; con zlib por página: 79 MB. Las entradas sin repetir suman solo 68 MB (las páginas llevan mucho hueco), así que reempaquetando por entradas debería caber en un cartucho de 64 MB. Sin comprobar todavía.
- Europa pesa más por las voces: 40,9 MB frente a 8,7 MB (cinco idiomas).
- 54 de las 118 entradas de código de objetos (GOOL) de USA contienen lo que parece MIPS nativo (`jr ra` alineado). El recompilador tiene que tratar también ese código, no solo el ejecutable.

## Decisiones
En `docs/decisiones.md`, con su porqué.

## Trampas propias
- `tools/unecm.py` deja a cero los bytes de corrección de errores: la imagen que genera sirve para leer datos, no es idéntica bit a bit al disco.
- Ejecutar los scripts con `python -I` y desde fuera de `extracted/`.
