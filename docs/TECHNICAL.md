# Miami YTRadio · Detalles técnicos

Notas internas para quien quiera entender, compilar o adaptar el payload. El uso normal está en el
[README](../README.md).

## Estructura del repositorio

| Ruta | Qué contiene |
|---|---|
| `src/main.cpp` | Servicio: servidor web (puerto 9201), cola, reproductor, configuración y controles. |
| `src/web_ui.h` | La página de configuración (HTML, CSS y JS en un solo archivo, en español e inglés). |
| `src/homeapp.cpp` | App de la pantalla de inicio (`VYTM00001`) y la página con el QR (`/app`). |
| `src/account.cpp` | Sesión de YouTube y páginas de la cuenta (playlists, «Música que me gusta», mixes). |
| `src/phoneapp.cpp` | Instala la app del teléfono iFruit en FruitBasket, si está en la consola. |
| `phone` | La app del teléfono iFruit (opcional), hecha con el SDK de FruitBasket (`phone/FruitBasket`, submódulo). |
| `src/netcheck.cpp` | Comprueba si el DNS bloquea los dominios de YouTube. |
| `src/source.cpp` | Lectura de playlists, búsqueda y descarga del audio. |
| `src/decode.cpp` | FFmpeg → PCM estéreo de 16 bits a 48 kHz. |
| `src/radio_game.c` | Integración con el juego: incluye `vendor/vipatch/vipatch.c`. |
| `src/lang.c` | Idioma de la consola (español o inglés). |
| `src/namehook.s` | Hook de la búsqueda de textos para el nombre de la emisora (`tools/namehook.sh` genera `namehook.h`). |
| `vendor/vipatch` | Código de [VI-Patch](https://github.com/ZiZc3/VI-Patch) 1.9.2, adaptado (ver `SOURCE.txt`). |
| `vendor/yt` | Cliente de YouTube de [ytps5](https://github.com/haasele/ytps5) / youtube-tv (ver `SOURCE.txt`). |
| `vendor/qrcodegen` | Generador de QR de Project Nayuki, sin cambios. |
| `assets` | Icono de la emisora, icono de la app y fondo de la web. |
| `tools` | Compilación, pruebas en el ordenador y generadores de iconos y fondo. |
| `tests` | Pruebas y sondas en el ordenador. |

## Cómo funciona

- **Servicio** (`src/main.cpp`): una sola instancia. El puerto UDP local 9118 hace de candado y el 9112 recibe
  controles. Si llega una copia nueva, pide a la anterior que salga (`quit`) y ocupa su sitio.
- **Web**: `GET /` es la página de configuración, `/app` la página del QR y `/bg.jpg` el fondo. La API está en
  `/api/status`, `/api/search?q=`, `/api/account/playlists`, y en los POST `/api/load`, `/api/playnow`, `/api/action`
  y `/api/account/login|logout`. Los POST exigen la cabecera `X-VI-YTM: 1`.
- **Cuenta** (`src/account.cpp`): inicio de sesión por código de TV con el cliente TVHTML5. Se leen la biblioteca de
  YouTube Music (`FEmusic_liked_playlists` y `FEplaylist_aggregation`), las playlists `VL<id>` paginadas de 15 en 15
  y los mixes por `/next`.
- **Audio** (`src/source.cpp` y `vendor/yt`): cliente InnerTube. El audio sale del primer cliente que funcione entre
  ANDROID_VR, VISIONOS, TVHTML5 y WEB; normalmente es Opus, itag 251. Se descarga en bloques de 256 KB y se precarga
  el tema siguiente. La búsqueda usa el cliente TVHTML5 y descarta directos y vídeos de más de 20 minutos.
- **Integración con el juego** (`src/radio_game.c` y `vendor/vipatch`), adaptada del grupo «Custom radio» de
  VI-Patch:
  - un bloque de memoria propio en el juego (`0xE800000`, 256 KB), creado desde el hilo del mando cuando el juego ya
    ha terminado de arrancar;
  - desbloqueo de la emisora oculta `0xFD094486` en la rueda;
  - la cueva `ri.c` en el reproductor de ondas del juego, que lee nuestro buffer circular (65536 frames). Desde 1.0.4
    el buffer se pide con 4 KB más (`ri_cave.h`): una zona de guarda que el payload rellena y comprueba cada segundo;
  - escrituras en el juego (`game_wr` en `vipatch.c`): por las tablas de páginas (`phys_rw`, exactamente los bytes
    pedidos) y `kernel_proc_copyin` solo para páginas que el juego aún no ha tocado. `kernel_proc_copyin` escribía más
    allá de la longitud dada al llegar al final del buffer y corrompía el bloque de heap siguiente (los cierres del
    juego al cambiar de canción);
  - nombre: hook en la búsqueda de textos (`0x1F6B340` → `0xE803400`) que captura el objeto de texto real de la
    emisora (clave `0xFD094486`) y le pone nuestro texto en el mismo momento (`LBL_PTR`, `0xE805A30`), así nunca se ve
    el nombre de la emisora oculta;
  - tema y artista (1.0.4): la rueda dibuja la canción de cada emisora con los textos «<id>S» y «<id>A» (claves joaat
    en minúsculas), con `<id>` el id de texto de la pista actual de la emisora (lista `{u32 ms, u32 id}` en pista
    `+0xC0`). El payload escribe las claves de la pista de nuestra emisora (`TT_KEYS`, `0xE805A00`), el hook captura
    esos objetos (`TT_OBJS`) y les pone nuestros textos (`TT_PTRS`, búferes en `0xE805A40`). La rueda solo vuelve a
    pedir un texto si cambia el id, así que en cada cambio de texto el payload alterna el id de la pista entre el real
    y `987654`, cuyas claves el hook responde con los mismos objetos. La línea del artista lleva además el aleatorio
    (`~INPUT_SCRIPT_RLEFT~`, Cuadrado) y `~INPUT_SCRIPT_LT~ Anterior | Siguiente ~INPUT_SCRIPT_RT~`;
  - radios del juego (las del mapa): con su vista abierta el tiempo se frena como con la rueda, pero el objeto de radio
    del jugador está apagado (`+0xF68`, `+0xF90`, `+0x1008` a 0). Se detecta por el contador de la cueva (`RI_ST+0x34`)
    que avanza mientras suena nuestra emisora;
  - mando: con la rueda (o una radio del juego) sobre la emisora, R2 `0x2` / L2 `0x1` cambian de canción y Cuadrado
    `0x80` el aleatorio (palabra de botones en `0xE063660`);
  - icono: textura de 128×128 creada por un hilo dentro del juego (`assets/ytmusic-icon.rgba`, de
    `tools/make_icon.py`);
  - título en vivo (*live label*, apagado por defecto, ya casi innecesario desde 1.0.4: solo actúa si cambia el nombre de la playlist; `live_label=1` en `radio.txt` lo activa): con la rueda abierta, dos eventos de selección en la cola de eventos del juego
    (emisora vecina y vuelta) para que la rueda reconstruya la etiqueta. Durante el salto la vecina reproduce nuestra
    canción y oculta su texto. Frenos:
    - espera a 0,8 s sin cambios de texto;
    - como mucho un salto cada 2 s;
    - solo con la rueda y los mandos quietos;
    - el audio de la canción nueva espera a que termine el salto;
    - el primer fallo lo desactiva para esa partida.
- **App de inicio** (`src/homeapp.cpp`): `/user/app/VYTM00001/sce_sys/param.json` con
  `applicationCategoryType` 65536 y `deeplinkUri` `http://127.0.0.1:9201/app`, más `icon0.png`, registrados con
  `sceAppInstUtilAppInstallTitleDir`.

## Memoria

Miami YTRadio usa su propio bloque de memoria en el juego (`0xE800000`, 256 KB) y deja libres zonas que otros payloads usan
(`0xE7C5500–0xE7C8000` y la cueva de código `0x8F6A000–0x8F6C000`). Respecto a VI-Patch se movieron:

| Qué | VI-Patch | Aquí |
|---|---|---|
| Estado del cargador del bloque propio | `0xE7C5500` | `0xE7C54E8` |
| Estado de la radio, texto, etiquetas e icono | `0xE7C6CC0–0xE7C6F60` | `0xE804CC0–0xE804F60` |
| Resultado de la captura del nombre | `0xE7C7180` | `0xE805180` |
| Hook del icono | `0x8F6AE70` | `0x8F69800` |

Las cuevas se reubicaron con `vendor/vipatch/relocate_cave.py`, que valida cada desplazamiento con capstone. Las
zonas están documentadas en `vendor/vipatch/caves.map`.

## Archivos en la consola

| Ruta | Contenido |
|---|---|
| `/data/vi-ytm/settings.json` | Playlist, nombre, volumen y tema actual. |
| `/data/vi-ytm/auth.json` | Token de renovación de YouTube. |
| `/data/vi-ytm/radio/radio.txt` | Opcional: `live_label=1` activa el título en vivo (experimental). |
| `/data/vi-ytm/payload.log` | Integración con el juego (se reescribe en cada arranque). |
| `/data/vi-ytm/radio.log` | Playlists, búsquedas, YouTube y descargas. |
| `/user/app/VYTM00001` | App de la pantalla de inicio. |

## Diagnóstico

`GET /api/status` devuelve el estado del reproductor y un bloque `game` con estos campos:

| Campo | Significado |
|---|---|
| `attached` | Enganchado al proceso del juego. |
| `own` | Bloque de memoria propio creado. |
| `rc_state` | Estado de la emisora; 2 = lista. |
| `inject` | Inyección de audio activa. |
| `name_hook` | Hook del nombre activo. |
| `w`, `r` | Posiciones del buffer. Si `r` avanza, el juego está leyendo nuestro audio. |
| `under` | Lecturas del juego con el buffer vacío. |

## Herramientas

- `tools/build-ffmpeg.sh`: compila un FFmpeg 7.0.2 solo de audio (Opus, AAC y Vorbis en WebM, MP4 y Ogg), así el ELF
  pesa ~10 MB en vez de ~35 MB.
- `tools/build.sh`: compila `build/miami-ytradio.elf`. Necesita `PS5_PAYLOAD_SDK`, `RADIO_PORTS` y `FFMPEG_MIN`.
- `tools/test-host.sh`: pruebas en el ordenador: decodificación de WAV, AAC y Opus, cancelación, audio no válido y
  validación de enlaces.
- `tools/namehook.sh`: regenera `src/namehook.h` a partir de `src/namehook.s`.
- `tools/make_icon.py` y `vendor/vipatch/mk_icon_h.py`: icono de la emisora.
- `tools/make_app_icon.py`: icono de la app (`src/app_icon.h`).
- `tools/make_bg.py`: incrusta `assets/bg.jpg` en `src/bg_jpg.h`.
