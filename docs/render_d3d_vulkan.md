# Direct3D 11 y Vulkan: renderizadores además de OpenGL (2026-12-12)

Hoy el juego se dibuja con OpenGL 3.3 (`render_gl.c` del fork, 3543 líneas) o por software (`render.c`). Este documento explica:

- qué parte de `render_gl.c` depende de OpenGL y qué parte es lógica de DIVA extend;
- cómo compartir esa lógica entre backends;
- cómo Direct3D 11 usa toda esa lógica (parche `0030`);
- cómo la usa Vulkan (sección 4).

## 1. Qué hay en `render_gl.c`

La interpretación de las listas del GE ya está separada: `ge.c` decodifica vértices y estado, y `render.h` entrega a cada backend primitivas montadas (`psp_vertex`) y un `psp_draw_state`. Los texels los decodifica `psp_tex_fetch()` (`render.c`). Lo que queda en `render_gl.c` se reparte así (líneas aproximadas):

| Parte | Líneas | ¿Depende de GL? |
|---|---|---|
| Copia del estado de GL y agrupado de triángulos (`sh_*`, `batch_*`, `stream_draw`) | 130–416 | Sí, pero la idea (agrupar mientras el estado no cambia) es común |
| Shaders (función de textura, prueba alfa, desenfoque) | 418–508 | Sí; la lógica se traduce línea a línea a HLSL o GLSL |
| Ajustes públicos (`psp_render_gl_set_*`) | 540–680 | No: son variables |
| Pantalla ancha: piezas planas, marco de diálogos, pie de pantalla con sus pistas y lugares aprendidos (`footer_*`, `place_flat_piece`, `widen_*`, `stretch_fade`) | 680–1340, 2373–2770 | **No.** Reescriben vértices en `g_vb`. Solo unas pocas llamadas a `glScissor`/`glDraw` |
| Texturas: caché, huella, decodificación, reemplazos, idioma, vectores, volcado a PNG | 1650–2260 | Casi nada: solo `glTexImage2D`, `glGenerateMipmap` y los parámetros del muestreador |
| Mezcla, profundidad, culling (`setup_blend`, `setup_depth`, `setup_shader`) | 2262–2352 | Sí, pero es una tabla de traducción de códigos del GE |
| Copia de pantalla de las transiciones (`screen_copy_drawn`) | 2842–2929 | La detección no; la copia sí (`glBlitFramebuffer`) |
| Dianas con otro estilo de notas (`note_target_drawn`) | 2931–3046 | No: reescribe vértices |
| `gl_draw`: orden de todo lo anterior | 3047–3148 | Mezclado |
| Contador de FPS y mensajes (texto con GDI a una textura) | 3150–3355 | Sí |
| `gl_flip`: estado por fotograma, lectura de VRAM, ajuste a la ventana, capturas | 3357–3538 | Mitad y mitad |

Unas **2000 de las 3500 líneas son lógica de DIVA extend sin GL**: deciden qué vértices dibujar y dónde. Duplicarlas en cada backend haría que cada arreglo de pantalla ancha o de traducción hubiera que repetirlo dos o tres veces.

## 2. La capa común: una tabla de funciones de GL (parche `0030`)

La propuesta original era sacar la lógica a un `render_hw.c` con una interfaz `gpu_*` propia. Se hizo algo más pequeño que da lo mismo:

```
ge.c  →  render_gl.c (lógica de DIVA extend)  →  p_gl*  →  OpenGL
                                                         →  gpu_d3d11.c  →  Direct3D 11
                                                         →  gpu_vk.c     →  Vulkan
```

- **`gpu_api.h`:** las ~65 funciones de OpenGL que usa `render_gl.c`, en una estructura `gpu_api`. Son las de GL 2+ (`GL_FUNCS`, ya eran punteros) y las de GL 1.x (`GL_CORE_FUNCS`: `glEnable`, `glDrawArrays`, `glTexImage2D`, `glClear`, `glReadPixels`…).
- **`render_gl.c`:** todas sus llamadas pasan por punteros `p_gl*`, también las de GL 1.x. Con OpenGL apuntan a las funciones de siempre (`core_from_gl()`), así que **OpenGL no cambia**. Con Direct3D 11 apuntan a las de `gpu_d3d11.c`.
- **`gpu_d3d11.c` (~1200 líneas):** hace esas mismas llamadas con Direct3D 11 y con el significado de OpenGL. Es un «ANGLE» pequeño: solo lo que este código usa.
- **Backend `d3d11`:** el mismo `psp_render_backend` que `gl` (mismas funciones de dibujo y `flip`), con otro `thread_init` que abre Direct3D en lugar del contexto de GL. Toma los mismos ajustes (`psp_render_gl_set_*`) y capturas.

**Por qué así:** la lógica de DIVA extend (pantalla ancha, pie, notas, texturas, copias de pantalla) **no se movió ni se copió**. Cada arreglo futuro sirve para los dos. El diff en `render_gl.c` es de unas 170 líneas. Vulkan puede seguir el mismo camino (otro `gpu_vk.c` con las mismas ~65 llamadas) o, si hace falta, partir de aquí hacia una interfaz más propia.

## 3. Direct3D 11

Se compila siempre en Windows (`PSPRECOMP_D3D11`, encendida por defecto) y se elige en el launcher («Gráficos: Direct3D 11 (beta)»), con `renderizador = d3d11` en `settings.ini` o con `DIVAEX_RENDERER=d3d11`. Si no arranca, el juego dibuja con OpenGL. No enlaza nada: `d3d11.dll` y `d3dcompiler_47.dll` se cargan al elegirlo, así que el exe arranca igual en un PC sin ellas. El shader es el de GL traducido a HLSL, y se compila al arrancar.

**Lo que `gpu_d3d11.c` mantiene de OpenGL:**

- **Filas.** En GL la fila 0 de un framebuffer es la de abajo, y `render_gl.c` cuenta con eso. Aquí una textura de destino guarda las filas de GL tal cual, así que leerla, copiarla o devolverla a la CPU no necesita cambios. Al dibujar en ella, el shader invierte `y` (constante `flip`), y eso también invierte el sentido de las caras. El búfer de la ventana no se invierte: sus filas de GL se cuentan desde abajo.
- **Profundidad.** De -1..1 (GL) a 0..1, y `DepthClipEnable = FALSE` hace de `GL_DEPTH_CLAMP`.
- **Color plano.** GL toma el último vértice y D3D el primero: todo se convierte a listas en la CPU, y cada triángulo empieza por su último vértice sin cambiar su sentido. Tiras y abanicos pasan a listas.
- **`glClear`** respeta la tijera y la máscara de color (con un cuadro que escribe `SV_Depth` cuando hace falta). **`glBlitFramebuffer`** es un cuadro con textura, esquina a esquina, así que también voltea.
- **Texturas:** BGRA se pasa a RGBA, `glGenerateMipmap` rehace la textura con niveles, y los muestreadores se guardan en caché por filtro, repetición y anisotropía.
- **Uniformes:** por nombre, en un búfer de constantes.
- **Depuración:** con `PSPRECOMP_D3D11_DEBUG=1` se activa la capa de depuración de Windows (si están instaladas las Herramientas de gráficos), y sus mensajes salen en el registro.

### Pruebas (2026-12-12, capa común)

Con `c3.ps1` (autoplay, pantalla ancha en una ventana de 21:9, escala 2, RTX 3050 de portátil), la misma secuencia con `gl` y con `d3d11`, una captura de la ventana cada 8 s, del aviso inicial a ねこみみスイッチ:

- **Iguales píxel a píxel:** el aviso de copyright y la pantalla de datos.
- **Iguales salvo el instante:** la pantalla de título (Miku, teclas y notas), el menú principal con Miku en 3D, la selección de canción y la canción, con el lienzo ancho, el pie, las notas, el desenfoque de los lados y los textos. Lo que cambia son fundidos, destellos y la puntuación capturados en otro momento.
- **La capa de depuración** no dio ningún mensaje.
- **Dos errores encontrados y arreglados en la prueba:** dos `glDrawArrays` de `stream_draw` iban directo a OpenGL (estaban antes del macro), y el sentido de las caras estaba al revés en una primera versión.
- **Segunda ronda (2026-12-14),** con la partida nueva en español, el contador de FPS, la ventana cambiada de tamaño dos veces y pantalla ancha: lo mismo que GL salvo el instante. El mensaje «Partida guardada» (texto de GDI subido en BGRA y copiado volteado a la ventana) sale bien.
- **Rendimiento** (`scripts/bench.ps1`, partida nueva → ねこみみスイッチ, de 150 a 162 s; dos ejecuciones de cada uno, alternadas, escala de los ajustes del usuario, RTX 3050 de portátil):

| | FPS | hilo del GE | controlador | RAM máx. | peor tiempo entre imágenes en la canción |
|---|---|---|---|---|---|
| OpenGL | 101,4 / 101,2 | 12,5 % / 12,6 % | 5,6 % / 4,2 % (`nvoglv64.dll`) | 182–183 MB | 21–27 ms |
| Direct3D 11 | 100,1 / 101,2 | 15,0 % / 13,7 % | 2,1 % / 1,4 % (`nvwgf2umx.dll`) | 156–158 MB | 21–35 ms, y uno de 264 ms al empezar la medida |

  El controlador de D3D11 gasta un tercio de CPU, pero el hilo del GE gasta un poco más: convierte en la CPU cada primitiva a una lista con el último vértice primero. Los FPS son los mismos (el ritmo lo pone el juego). **Los tirones no cambian**: en la canción casi no hay en ninguno, y en toda la ejecución los dos tienen unas 40–50 imágenes de más de 25 ms, casi todas en las cargas. Direct3D 11 no es un arreglo de los tirones; para buscarlos está `PSPRECOMP_TEX_STATS=1` (líneas `[frames]`).
- **Sin comprobar:** que caiga a OpenGL en un PC sin Direct3D 11 (el código lo hace; no hay forma fácil de simularlo aquí).
- **OpenGL:** sus capturas salen como siempre. Sus llamadas son las mismas funciones, ahora a través de punteros.

## 4. Vulkan

**Para qué sirve:** un motor moderno en Windows, Linux y Android, y una alternativa en teléfonos con mal OpenGL ES. **No arregla los tirones de Android:** en el momento pesado que se analizó se saturaba el hilo principal del juego, no el gráfico.

**Estado (2026-12-27):** funciona en Windows, Linux y Android (parche `0038`) y se elige en el launcher («Gráficos: Vulkan (beta)»), con `renderizador = vulkan` en `settings.ini` o con `DIVAEX_RENDERER=vulkan`; en `divaex`, con `./divaex graphics vulkan`. Si no arranca, el juego dibuja con OpenGL, que sigue siendo el normal. En Android se elige con la misma línea de `settings.ini`; la pantalla de ajustes de la app aún no lo ofrece.

### Cómo está hecho

- **`gpu_vk.c`:** las llamadas de `gpu_api.h` con el significado de OpenGL, sobre Vulkan 1.0 y `VK_KHR_swapchain`, sin más extensiones. `render_gl.c` solo cambia para elegirlo.
- **`gpu_state.h` (nuevo, compartido con Direct3D 11):** las llamadas que solo recuerdan algo (estado, uniformes, búfer de vértices). Salió de `gpu_d3d11.c`, que queda con 200 líneas menos.
- **Filas:** una textura de destino guarda las filas de GL tal cual y no hace falta invertir nada al dibujar en ella. La que se invierte es la ventana, al revés que en Direct3D 11.
- **Color plano:** solo se reordenan los vértices cuando el color es plano. Con color suave el orden da igual y se copian de una vez (Direct3D 11 los reordena siempre).
- **Uniformes:** son 112 bytes y caben en las *push constants* (Vulkan garantiza 128), así que no hay búferes de constantes.
- **Dos búferes de órdenes por fotograma:** las texturas que se suben van en uno que se ejecuta antes que todo el dibujo. Así una subida no corta el pase de dibujo, que en un móvil obliga a guardar y releer todo el destino. Si el fotograma ya dibujó con esa textura, la imagen nueva va en otra textura y lo ya grabado usa la vieja.
- **Borrados:** si el pase aún no empezó, empieza ya borrado, sin leer lo que había.
- **Pipelines:** una por combinación de estado, creada la primera vez que se usa.
- **Profundidad fuera de rango:** `depthClamp`. Si la GPU no lo tiene, lo hace el shader, como en OpenGL ES (`PSPRECOMP_GL_DEPTH_EMU=1` para probarlo).
- **GPU:** la dedicada si hay dos. `PSPRECOMP_VK_GPU=<parte del nombre>` elige otra, para pruebas.
- **Ventana fuera de Windows:** SDL la crea para OpenGL o para Vulkan, no para los dos. Se abre para OpenGL y, al elegir Vulkan, `psp_window_for_vulkan` pide al hilo de la ventana que la rehaga; si Vulkan falla, otra vez.
- **Android, salir y volver:** al salir se sueltan la superficie y sus imágenes, y al volver se hacen otras en el primer dibujo. Si Android quita la superficie sin avisar (`VK_ERROR_SURFACE_LOST_KHR`), igual.
- **Android, pantalla girada:** la pantalla de un teléfono está montada en vertical. Si se le da la imagen apaisada, Android la gira con la GPU en cada cuadro. El controlador de OpenGL ES ya la entrega girada; con Vulkan le toca a la app (`g_turn` en `gpu_vk.c`): se giran las copias, los borrados y el recorte de la ventana, que es todo lo que `render_gl.c` dibuja en ella.
- **Si no arranca** (sin `vulkan-1.dll`, sin GPU que sirva), suelta la ventana y el juego dibuja con OpenGL.
- **Depuración:** `PSPRECOMP_VK_DEBUG=1` activa la capa de validación si está instalada.

### Sin descargas

Este documento pedía aprobar tres. No hizo falta ninguna:

| Pedía | En su lugar |
|---|---|
| Vulkan-Headers | Las trae el código de SDL3 (`tools/sdl3-src/*/src/video/khronos`), y también el NDK. `PSPRECOMP_VULKAN_INCLUDE` apunta a ellas; sin ellas se compila sin Vulkan |
| volk | `gpu_vk.c` carga la biblioteca y sus funciones al elegir Vulkan, así que el exe arranca igual en un PC sin ella |
| glslang | `glslc.exe` del NDK (`shader-tools/windows-x86_64`). El SPIR-V va en el código (`gpu_vk_spv.h`): compilar el proyecto no lo necesita. Tras cambiar un shader de `src/shaders`, `python build.py <ruta de glslc>` |

Las capas de validación vienen en el SDK de LunarG (~250 MB), que el usuario aprobó después (`tools/vulkan-sdk`, fuera de git).

### Pruebas en Windows (2026-12-27)

Los mismos pasos a la vez con `gl` y `vulkan` (y `d3d11` en la primera ronda), escala 4, del aviso inicial a ねこみみスイッチ con autoplay, capturando las ventanas en los mismos instantes. RTX 3050 de portátil, e Iris Xe donde se dice:

- **Iguales** (2 o 3 de 255 como mucho, en Vulkan y en Direct3D 11): aviso, pantallas de datos y diálogos.
- **Iguales salvo el instante:** título, menú con Miku, selección de canción, transición, canción con notas, letra, HUD y lados desenfocados. Lo que cambia son animaciones, y puntos que se están contando.
- **En español, con contador de FPS y anisotrópico 16:** igual. También tras cambiar la ventana cinco veces de tamaño (de 640x363 a 1600x500, y en vertical), minimizarla y restaurarla.
- **Iris Xe, y profundidad en el shader** (`PSPRECOMP_GL_DEPTH_EMU=1`): igual.
- **Sin VSync, capturas de pantalla y guardado de la partida:** bien.
- **Si Vulkan no arranca** (simulado sin ninguna GPU válida): el registro dice «vulkan: not available, drawing with OpenGL» y el juego sale con OpenGL.
- **Direct3D 11** sigue igual tras mover su estado a `gpu_state.h`.

**Rendimiento** (`scripts/bench.ps1`, como el de Direct3D 11: de 150 a 162 s, escala 4). Cuatro ejecuciones de cada uno, alternadas, en el orden en que se hicieron:

| | FPS | hilo del GE | hilo del controlador | los dos juntos | RAM máx. | imágenes de más de 25 ms en toda la ejecución |
|---|---|---|---|---|---|---|
| OpenGL | 104,3 / 101,7 / 101,6 / 101,2 | 13,2 / 9,7 / 8,9 / 10,8 % | 4,3 / 7,7 / 6,9 / 8,7 % | 17,5 / 17,4 / 15,8 / 19,5 % | 169–181 MB | 44 / 43 / 52 / 48 |
| Vulkan | 101,6 / 101,4 / 101,8 / 101,6 | 12,5 / 12,8 / 13,1 / 11,6 % | 7,7 / 2,3 / 2,3 / 2,1 % | 20,2 / 15,1 / 15,4 / 13,7 % | 261–262 MB | 40 / 42 / 40 / 41 |

La primera de Vulkan empezó con otras dos copias del juego abiertas en el equipo; en las cuatro últimas ejecuciones se comprobó que no había ninguna.

- **Los FPS son los mismos:** el ritmo lo pone el juego.
- **El hilo del GE no gasta menos con Vulkan;** si acaso, algo más. Lo que baja es el hilo del controlador (de unos 7 a unos 2 %). Los dos juntos quedan parecidos o algo por debajo, con una diferencia del tamaño de la variación entre ejecuciones del mismo motor. En Windows no hay un ahorro de CPU que se pueda prometer.
- **Gasta unos 85 MB más de RAM** que OpenGL, casi todos de los controladores (ver «Memoria»).
- **Los tirones no cambian** de forma apreciable.

**Sin comprobar:** gráficas AMD, el juego a pantalla completa y perder la GPU en marcha (el juego dejaría de dibujar; no vuelve a OpenGL).

### Validación (2026-12-27)

SDK 1.4.370.0, con la comprobación de sincronización completa. **Ningún aviso**, con la RTX 3050 y con la Iris Xe:

| Partida | Ajustes |
|---|---|
| Entera, de los avisos a la canción (168 s) | español, pantalla ancha, anisotrópico 16, tres tamaños de ventana, minimizada y restaurada |
| Hasta los menús (40 s) | escala 1, sin VSync, sin suavizado, filtro pixel, capturas del juego |
| Inicio (26 s) | escala 4, VSync, contador de FPS, cuatro tamaños de ventana; también con la profundidad en el shader (solo RTX) |

- **La prueba detecta fallos:** quitando a propósito una barrera de las texturas, el juego da más de 100 avisos; y una sonda aparte con dos escrituras sin barrera da `SYNC-HAZARD-WRITE-AFTER-WRITE`.
- **Para repetirla:** `VK_LAYER_PATH=<SDK>\Bin`, `PSPRECOMP_VK_DEBUG=1` y un `vk_layer_settings.txt` (`VK_LAYER_SETTINGS_PATH`) con `khronos_validation.validate_sync = true`.
- **No pasa por aquí** lo propio de Android: el giro de la ventana, y salir y volver.

### Memoria (2026-12-27, Windows)

Memoria en uso, a escala 4, según avanza el arranque:

| | RTX 3050 | Iris Xe |
|---|---|---|
| Antes de abrir Vulkan | 30 MB | 30 MB |
| Instancia (carga los controladores de todas las gráficas) | 79 | 79 |
| Dispositivo | 98 | 81 |
| Nuestros objetos (8 MB de búfer) | 116 | 91 |
| Imágenes de la ventana | 193 | 115 |
| Primeros cuadros | 230 | 199 |
| 1200 cuadros después | 245 | 216 |

OpenGL, en ese punto, 161 MB. Lo que reservamos nosotros son 16 MB de búferes y ~70 MB de imágenes, que en la Iris Xe están en la RAM. El resto son los controladores: abrir Vulkan sin dibujar nada ya cuesta ~50 MB, y en la RTX, crear la ventana, otros ~75. No crece durante la partida. En Android no hay diferencia (ver abajo).

### Pruebas en Linux (2026-12-27, WSL)

Ubuntu 26.04 en WSL2. Ahí Vulkan dibuja **con la CPU** (llvmpipe de Mesa), así que sirve para ver que funciona, no para medir. Compilado con Zig desde Windows, como el paquete.

- **Secuencia completa** (partida nueva → ねこみみスイッチ, 165 s): sale bien, 9449 imágenes. Aviso, diálogos y pantallas de datos, 2 de 255 de diferencia como mucho con OpenGL; en lo animado cambia el instante.
- **Ventana real** (capturada por X11): bien, también al cambiarla de tamaño, a pantalla completa y con pantalla ancha, contador de FPS y sin VSync.
- **Vuelta a OpenGL**, sin GPU válida y sin `libvulkan`: la ventana se rehace y el juego sigue.
- **La SDL3 del paquete** (la de los sistemas que no la traen) sirve también para Vulkan.
- **Wayland nativo:** va muy lento en WSLg con los dos motores (OpenGL 281 imágenes en 20 s; Vulkan 196, y 733 sin VSync). Por defecto SDL usa X11 ahí.
- **Visto de paso, no es de Vulkan:** el OpenGL de WSL sobre D3D12 con la Iris Xe no dibuja a Miku ni parte del escenario. Pasa igual con el binario de antes de este cambio, y no pasa con OpenGL por CPU (`LIBGL_ALWAYS_SOFTWARE=1`) ni con Vulkan.
- **Sin comprobar:** un Linux real con GPU, Wayland fuera de WSLg y un paquete completo preparado con `divaex`.

### Pruebas en Android (2026-12-27, Redmi Note 12)

Android 15, Mali-G57 MC2, controlador de Vulkan 1.3. App de pruebas aparte, escala 3, sin tocar la del usuario.

- **Imagen y botones táctiles:** iguales que con OpenGL ES, del aviso a la canción. ○ se ilumina y avanza.
- **Salir y volver:** seis veces con la imagen ya girada, dos de ellas volviendo al instante. El juego sigue y la imagen vuelve bien.
- **Pantalla girada:** antes de girar la imagen nosotros, Android la componía con la GPU y se perdían cuadros en los menús (55–56 FPS frente a 58,5). Ahora va directa a la pantalla (`composition=DEVICE`).

Ciclos de CPU de `/proc/<pid>/task/<tid>/time_in_state`, en millones por segundo; cuatro partidas con OpenGL ES y tres con Vulkan, sin contador ni capturas del juego:

| | OpenGL ES | Vulkan |
|---|---|---|
| **Menús** (100–115 s): FPS | 58,5 / 58,6 / 58,5 / 58,3 | 58,5 / 58,5 / 58,5 |
| hilo del GE | 296 / 299 / 286 / 280 | 228 / 242 / 244 |
| hilo del controlador (`mali-cmar`) | 57 / 56 / 63 / 57 | 39 / 32 / 37 |
| todo el proceso | 1437 / 1376 / 1413 / 1379 | 1284 / 1308 / 1312 |
| **Canción** (140–160 s): FPS | 58,6 / 58,8 / 58,8 / 58,6 | 58,6 / 59,1 / 59,5 |
| hilo del GE | 582 / 463 / 574 / 479 | 408 / 523 / 419 |
| hilo del controlador | 69 / 54 / 56 / 59 | 34 / 36 / 35 |
| todo el proceso | 1885 / 1569 / 1894 / 1593 | 1475 / 1745 / 1521 |
| Cuadros repetidos en toda la partida | 78 / 110 / 85 / 101 | 184 / 82 / 65 |
| Memoria (PSS) | 271–283 MB | 258–290 MB |

- **En los menús ahorra CPU de forma clara:** ~18 % menos en el hilo del GE y ~7 % en todo el proceso.
- **En la canción, la media baja** ~9 % en todo el proceso, pero las partidas varían tanto que se solapan. Lo seguro es el hilo del controlador, ~40 % menos.
- **La GPU tarda lo mismo:** ~15 ms por cuadro con los dos (una partida de cada uno, con una compilación temporal que lo mide). Queda cerca de los 16,7 ms de 60 FPS: a escala 3, el límite de este teléfono está ahí y Vulkan no lo cambia.
- **Los tirones siguen**, como se esperaba. En la primera partida de Vulkan, los últimos 10 s bajaron a 47 FPS (98 cuadros repetidos); no se repitió en las otras dos y no se sabe la causa.
- **Orden:** las tres primeras de OpenGL ES son de antes de girar la imagen (su código no cambió); la cuarta va entre las de Vulkan.
- **Sin comprobar:** otros teléfonos, girar el teléfono al otro lado apaisado con el juego abierto, y Vulkan junto a la pantalla de ajustes de la app (parche `0039`).

## 5. Siguientes pasos

1. Publicarlo como beta y recoger resultados de otros PC (sobre todo gráficas AMD e Intel).
2. Si hiciera falta menos CPU en el hilo del GE: convertir las primitivas al agruparlas en `render_gl.c` (ya pasan tiras y abanicos a listas) en lugar de en `gpu_d3d11.c`.
3. Vulkan: ofrecerlo en la pantalla de ajustes de Android, y recoger resultados de otros teléfonos y de Linux con GPU.
