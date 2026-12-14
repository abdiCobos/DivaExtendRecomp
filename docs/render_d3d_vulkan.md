# Direct3D 11 y Vulkan: renderizadores además de OpenGL (2026-12-12)

Hoy el juego se dibuja con OpenGL 3.3 (`render_gl.c` del fork, 3543 líneas) o por software (`render.c`). Este documento explica:

- qué parte de `render_gl.c` depende de OpenGL y qué parte es lógica de DIVA extend;
- cómo compartir esa lógica entre backends;
- cómo Direct3D 11 usa toda esa lógica (parche `0030`);
- qué haría falta para Vulkan, también en Android.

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

**Para qué serviría:** un solo backend moderno para Windows, Linux y Android. En Android sería la alternativa a OpenGL ES 3, con menos coste por llamada en móviles: DIVA dibuja ~3500 veces por fotograma.

**Qué haría falta:**

- **La capa común (sección 2)** ya existe: Vulkan solo tendría que hacer las ~65 llamadas de `gpu_api.h`.
- **Un backend de unas 1500 líneas:**
  - instancia, dispositivo y swapchain (Win32, Xlib/Wayland o Android según la plataforma);
  - pases de render por destino y *pipelines* por combinación de mezcla, profundidad y culling, guardadas en caché, como los estados de D3D11;
  - un anillo de búferes de vértices y constantes por fotograma;
  - *descriptor sets* para textura y muestreador;
  - barreras entre «destino donde se dibuja» y «textura que se lee», que es lo delicado con las copias de pantalla;
  - sincronización con *fences* por fotograma.
- **Shaders en SPIR-V.** Hay dos opciones:
  - compilarlos al construir con `glslangValidator`, y meter el SPIR-V en el código como un arreglo de bytes. Es lo más simple, y en la máquina del jugador no hace falta nada;
  - compilarlos al arrancar con `shaderc` o `glslang` como biblioteca. Es más pesado y no hace falta.
- **Cargar `vulkan-1.dll` / `libvulkan.so` en tiempo de ejecución** con [volk](https://github.com/zeux/volk) (un `.c` y un `.h`, MIT). Así no hace falta la biblioteca del SDK para enlazar, y un PC sin Vulkan cae a GL.
- **Android:** el NDK ya trae las cabeceras de Vulkan y `libvulkan.so`. La ventana sería un `ANativeWindow`, con `VK_KHR_android_surface`. Los shaders en SPIR-V son los mismos. Hoy no hay NDK en el PC (ver `docs/android.md`). Para Android, Vulkan no sustituye a GLES 3 al principio: muchos teléfonos baratos tienen controladores Vulkan con errores. Lo razonable es GLES 3 primero y Vulkan como opción.

**Descargas que habría que aprobar** (no se ha descargado nada; los tamaños son aproximados):

| Qué | Origen | Tamaño aprox. | Para qué |
|---|---|---|---|
| Vulkan-Headers (etiqueta de versión, zip) | github.com/KhronosGroup/Vulkan-Headers | ~4 MB | `vulkan/vulkan.h` para compilar |
| volk (zip de la etiqueta) | github.com/zeux/volk | ~0,2 MB | cargar Vulkan sin enlazar con el SDK |
| glslang, binarios de Windows (`glslang-main-windows-x64-Release.zip`) | github.com/KhronosGroup/glslang/releases | ~20–40 MB | `glslangValidator.exe`, GLSL a SPIR-V al construir |
| Alternativa a las tres: Vulkan SDK de LunarG | vulkan.lunarg.com | ~250 MB instalador | todo lo anterior y las capas de validación, útiles para depurar |

Lo mínimo son las tres primeras, menos de 50 MB, sin instalador. Las capas de validación del SDK ahorran mucho tiempo al depurar barreras y sincronización. Si se va a escribir el backend en serio, conviene el SDK.

## 5. Siguientes pasos

1. Publicarlo como beta y recoger resultados de otros PC (sobre todo gráficas AMD e Intel).
2. Si hiciera falta menos CPU en el hilo del GE: convertir las primitivas al agruparlas en `render_gl.c` (ya pasan tiras y abanicos a listas) en lugar de en `gpu_d3d11.c`.
3. Vulkan **después de Android** (decidido el 2026-12-14): un `gpu_vk.c` con las mismas llamadas, con las descargas de la tabla si el usuario las aprueba.
