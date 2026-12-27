# Quest of Ki PC

**Native Windows port | v0.1.0**

A native Windows port of the original Famicom adventure, with optional quality-of-life and visual enhancements. The original game experience remains the default.

![Classic gameplay with the tower map and player statistics](gameplay.png)

## Features

- Faithful original gameplay and NES sound from your own ROM.
- Widescreen 16:9 presentation with the original playfield, tower map, floor history and death counter.
- Three independent save slots with automatic progress at floor entry.
- English (default), Spanish and Japanese throughout the interface.
- Keyboard and controller support, windowed mode and resolution selection.
- Optional PC-98-inspired animated conversations with Ishtar and Quox. **Off by default**; switch to Animated in Options. The original introduction is unchanged.
- Race mode with live ghosts; local networking support.

## Gallery

Captured from the working port. No late-game spoilers.

| In-game pause menu | Save profiles |
| --- | --- |
| ![Pause](pause-menu.png) | ![Profiles](profiles.png) |

### Optional animated conversations

| Original Ishtar | Animated Ishtar |
| --- | --- |
| ![Original](ishtar-classic.png) | ![Animated](ishtar-animated.png) |

| Original Quox | Animated Quox |
| --- | --- |
| ![Original](quox-classic.png) | ![Animated](quox-animated.png) |

## Download and installation

Download `Quest_of_Ki_PC_v0.1.0_Windows.zip` from the [latest release](../../releases). No compilation or separate emulator is required.

1. Extract the entire ZIP into a writable folder.
2. Open **Quest of Ki.exe**.
3. Select your own **The Quest of Ki / Ki no Bouken (Japan)** original Famicom ROM (.nes). Verified file: 196,624 bytes, CRC32 CCC47A57. Equivalent header variants can be tried; other revisions and translations are not guaranteed compatible.
4. The game remembers the ROM location only after validation and successful startup. If the file is moved or invalid, select it again.

Windows 10/11 x64. Optional animated scenes require Windows H.264 video support.

## Building from source

Requires MinGW-w64 (`g++` and `windres`) on PATH, or pass its `bin` folder explicitly:

```powershell
.\build-windows.ps1
# or
.\build-windows.ps1 -Toolchain "C:\msys64\mingw64\bin"
```

This compiles the C++17 sources in `src/` plus the icon resource in `resources/` and produces `Quest of Ki.exe` in the repo root. The optional animated-cutscene videos (`video/ishtar.mp4`, `video/quox.mp4`) are included in the release ZIP; keep a `video/` folder next to the executable for Animated mode.

## Español

Port nativo de Quest of Ki para Windows. Mantiene la jugabilidad y el audio de NES leyendo tu propia ROM, con presentación panorámica, torre de progreso, contador de muertes, tres perfiles independientes, guardado automático al entrar en cada piso y soporte para mando. Disponible en inglés, español y japonés.

Las conversaciones animadas de Ishtar y Quox son opcionales y están **desactivadas por defecto**. Puedes volver a las originales cuando quieras desde Opciones. La introducción se conserva.

Descarga el ZIP desde Releases, descomprímelo, abre el ejecutable y selecciona tu ROM japonesa original de Famicom. El programa conserva la ruta únicamente si arranca correctamente. Otras revisiones no tienen compatibilidad garantizada.

<div align="center">

**[⬇ Descargar v0.1.0 para Windows](../../releases/latest)**

</div>
