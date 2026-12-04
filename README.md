# OBS Dual Program Plugin (Streaming + Circuito Cerrado + Ulanzi D200)

Plugin independiente para **OBS Studio (x64, Qt 6, OBS 30+ / 33+)** que habilita **dos buses de Program simultáneos e independientes** dentro de un dock con el diseño tradicional de OBS:

- **Program 1 (por defecto: Streaming · Control Tradicional de Escenas)**: Sincronizado con el manejo estándar de escenas de OBS y su salida principal, o conmutado libremente.
- **Program 2 (por defecto: Circuito Cerrado · Controlado por Ulanzi D200)**: Bus independiente (`obs_view_t` + `obs_view_add2`) con sus propias transiciones (`Fade`, `Cut`, `Slide`, `Swipe`), sus propias capas de Downstream Keyer y sus propias salidas.
- **Intercambio libre**: Botones `⇄ Intercambiar Control` y `⇄ Intercambiar Rol` para cambiar cuál Program responde a escenas tradicionales / Ulanzi D200 y cuál va a Streaming / Circuito Cerrado.

## Características Principales

### 1. Tres Salidas Disponibles para Circuito Cerrado / Segundo Program
1. **Proyector en Pantalla Completa o Ventana (HDMI / Monitor / Capturadora)**: Selector de monitor físico y ventana dedicada de baja latencia (`obs_display_t`).
2. **Stream y Grabación Independiente (`obs_output_t`)**: Envía el Program 2 a una URL RTMP/Stream Key distinta (con `x264`, `NVENC` o `QuickSync`) y/o graba el Program 2 en archivo local `.mkv`/`.mp4` por separado.
3. **Fuente Compartible / Cámara Virtual / NDI (`obs_dual_program_bus_source`)**: Registra una fuente de video nativa de OBS (`Dual Program Bus (Stream / CCTV)`) utilizable en cualquier escena, Cámara Virtual, NDI (`DistroAV`) o `Source Record`.

### 2. Escenas y Fuentes Compartidas
- Carga cualquier escena existente de OBS en Program 1 o Program 2 de forma independiente.
- Comparte la escena activa `P1 → P2` o `P2 → P1`, o activa el modo **Sincronizar (Mirror)** para seguir cambios de escena manteniendo plecas DSK distintas.
- Marca fuentes como **Compartidas (`P1 ↔ P2`)** para sincronizar su visibilidad entre escenas o controlarlas independientemente.

### 3. Downstream Keyer (Plecas, Efectos y Filtros)
- **DSK Dual Integrado**: Capas de plecas/overlays dirigibles a `Solo Program 1`, `Solo Program 2` o `Ambos Programs (Compartido)` con estado ON/OFF independiente por bus, transición configurable y temporizador de auto-ocultado (`ms`).
- **Efectos y Filtros Rápidos**: Botones para activar/desactivar filtros (`Color`, `Blanco/Negro`, `Blur`, `Chroma`, `Recorte`, `Nitidez`) sobre Program 1, Program 2 o la pleca DSK seleccionada.
- **Puente con Exeldro Downstream Keyer**: Detecta `downstream-keyer.dll` y permite disparar sus hotkeys desde el dock o desde el Ulanzi D200.

### 4. Controlador Ulanzi D200 (USB HID Directo + Puente WebSocket)
- **Modo USB HID Directo (`VID 0x2207`, `PID 0x0019`)**: Si Ulanzi Studio está cerrado, el plugin controla directamente las 14 teclas LCD del Ulanzi D200, dibuja sus íconos dinámicos con tally (Rojo = En Vivo, Verde = Previo, Azul = Pleca DSK, Ámbar = Filtro) y navega 4 páginas (`Escenas`, `Plecas DSK`, `Efectos y Filtros`, `Salidas y Fuentes`).
- **Puente WebSocket / HTTP Local (`127.0.0.1:4456`) + Hotkeys OBS**: Si prefieres mantener abierto Ulanzi Studio o Bitfocus Companion, puedes enviar comandos JSON (`POST /api/command` o WebSocket) o usar los atajos de OBS registrados por el plugin.

## Compilación (Windows x64)
Este proyecto incluye un workflow completo de GitHub Actions en `.github/workflows/build.yml` que descarga el SDK de OBS Studio y Qt 6.7.2, compila `obs-dual-program.dll`, genera el instalador `OBS_DualProgram_Installer_x64.exe` (NSIS) y crea el paquete portátil `OBS_DualProgram_Manual_x64.zip`.

Instalación manual en OBS Studio:
- Copiar `obs-dual-program.dll` a `C:\Program Files\obs-studio\obs-plugins\64bit\`
- Copiar `data\locale\*` a `C:\Program Files\obs-studio\data\obs-plugins\obs-dual-program\locale\`
