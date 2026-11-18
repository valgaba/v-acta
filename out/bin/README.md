# out/bin

Salida de compilación y recursos de ejecución de V-ACTA.

Al compilar se generan aquí:

- `v-acta.exe`
- `v-acta.qss` (copiada por `prepare-runtime.ps1`)
- `tools/ffmpeg.exe` y `tools/LICENSE.txt` (copiados desde la carpeta `tools/` del proyecto)
- `config.json` e `interface.ini` (se crean al ejecutar la aplicación)

Estos archivos no se versionan. Para distribuir la aplicación hay que añadir las
DLL y plugins de Qt con `windeployqt` (fase de empaquetado).
