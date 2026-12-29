# RG BOYS

VST3 para pintar efectos sobre la voz. Windows 10/11 (x64) y macOS 11+ (Intel y Apple Silicon).

## Subirlo a GitHub y compilar

1. Instala GitHub Desktop e inicia sesión con tu cuenta.
2. File > New repository, nombre `RG-BOYS`, y crea el repositorio.
3. Copia dentro de esa carpeta todo el contenido de este proyecto, incluida la carpeta oculta `.github`.
4. Escribe un mensaje, pulsa **Commit to main** y luego **Publish repository**.
5. En github.com abre tu repositorio > **Actions**. Espera a que termine "Compilar RG BOYS".
6. Entra en la ejecución y descarga **RG-BOYS-Windows** o **RG-BOYS-macOS** (sección Artifacts).

## Instalar

- Windows: copia la carpeta `RG BOYS.vst3` a `C:\Program Files\Common Files\VST3\`.
- macOS: copia `RG BOYS.vst3` a `/Library/Audio/Plug-Ins/VST3/` y, en Terminal:
  `sudo xattr -cr "/Library/Audio/Plug-Ins/VST3/RG BOYS.vst3"`
- FL Studio: Options > Manage plugins > Find installed plugins.

## Uso

1. Pon RG BOYS en un slot del canal de mixer de la voz (mejor al final de la cadena).
2. Pulsa CAPTURAR, dale play en modo SONG y para cuando termine la frase (máximo 60 s).
3. Elige un efecto y arrastra sobre la palabra. Clic derecho borra.
4. Al reproducir esa parte suena con los efectos. ARRASTRAR WAV lleva el audio a la playlist
   (si lo usas, silencia la voz original o quita los trazos para no doblarla).

El audio capturado y los trazos se guardan dentro del proyecto de FL.
Los WAV exportados quedan en Documentos/RG BOYS.

## Licencia de JUCE

Usa JUCE 8, con licencia AGPLv3 o comercial. Revisa sus términos antes de vender o distribuir el plugin.
