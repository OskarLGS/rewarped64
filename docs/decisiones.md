# Decisiones

## 19-12-2026
- **Recompilación estática, no decompilación ni reescritura.** Se traduce el ejecutable original a C y se sustituye el hardware de PSX por una capa propia. Porqué: es el camino más corto a algo que arranca y el mismo C sirve para PC y N64.
- **PC antes que N64.** Porqué: es donde se depura cómodo; la N64 es solo otra capa de hardware encima del mismo código.
- **Versión USA como base; la europea se tiene en cuenta por el doblaje al español.** Porqué: USA va a 30 fps y es la más documentada.
- **La versión japonesa no se usa.** Porqué: no aporta nada al objetivo.
- **Nada de los discos en el repo** (imágenes, ficheros extraídos, ROM generada). Porqué: es material del juego; el repo solo lleva herramientas.
- **`unecm.py` propio sin regenerar la corrección de errores.** Porqué: solo se leen los datos y evita instalar una herramienta más.
- **Nombre del proyecto: Rewarped 64.** Porqué: dice que es una recompilación y no lleva la marca del juego. Elegido por el autor.
- **Repo público en GitHub (`OskarLGS/rewarped64`).** Porqué: lo ha creado el autor para este proyecto. Obliga a que el repo lleve solo herramientas y documentación.
- **Analizador de flujo de control propio (`tools/analyze.py`) en vez de Ghidra.** Porqué: el recompilador necesita su propio decodificador de MIPS de todos modos, y así el análisis se repite con un comando y sin instalar nada.
