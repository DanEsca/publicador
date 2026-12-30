# subida-youtube

Sube un video terminado a YouTube con su título, su descripción y su visibilidad. Está hecho en C++20 con libcurl y nlohmann/json, y usa la API oficial (`videos.insert`, subida reanudable).

- `CONECTAR-CUENTA.md`: los pasos para dar el permiso, una sola vez.
- `COMO-FUNCIONA.md`: la explicación de cada pieza y de las banderas de compilación.

## Uso diario

1. `bash scripts/enviar.sh <dueño/repositorio> video.mp4 texto.txt privado` guarda el video, cifrado, en una rama temporal de GitHub y pide la subida.
2. GitHub compila, prueba el programa y muestra lo que se publicaría.
3. El dueño del canal lo aprueba en la app de GitHub. Hasta ese momento nada llega a YouTube.
4. El enlace del video queda en la página de la ejecución.

Para que YouTube lo publique solo, se agrega la fecha y la hora de Bogotá al final:

```bash
bash scripts/enviar.sh <dueño/repositorio> video.mp4 texto.txt privado "2026-12-30 08:00"
```

**Con hora, aprobar en GitHub es publicar.** La fecha sale en el nombre de la ejecución y en el del trabajo que se aprueba. Hay que aprobar con más de 15 minutos de anticipación, y el trabajo tarda uno o dos en llegar a YouTube: para las 8:00, conviene hacerlo antes de las 7:40. Si se aprueba más tarde, el video queda en privado, no se publica solo y el registro lo dice.

`texto.txt` tiene este formato. Lo que va debajo de `---` son notas y no se publica:

```
TÍTULO
Dos de estos pueblos de Colombia no existen

DESCRIPCIÓN
Todo lo que va aquí se publica, créditos y hashtags incluidos.

---
NOTAS
Esto no.
```

El programa se niega a subir si falta el título o la descripción, si se pasan del límite de YouTube o si hay notas sin la línea `---`.

### Pedir una subida, paso a paso

El flujo está en `DanEsca/publicador` y funciona de punta a punta desde la primera subida real, el 26 de diciembre de 2026.

1. Compila el programa (abajo) y clona el repositorio con permiso de escritura.
2. Consigue el sí del dueño para ese video y esa visibilidad.
3. Ejecuta `bash scripts/enviar.sh DanEsca/publicador video.mp4 texto.txt privado`, con la fecha y la hora al final si va programado. El sí del dueño debe incluir esa hora.
4. Pásale al dueño el enlace de la ejecución y, si va programado, hasta cuándo puede aprobar. Aprueba en **Review deployments**, marcando `youtube`, y luego **Approve and deploy**. Nadie más debe aprobar por él.
5. Al terminar, el paso «Subir» del registro muestra el enlace, la visibilidad con que quedó y una de estas líneas si llevaba hora: `Programado: ...` o `Atención: ...`.

No pidas dos veces el mismo video. Si termina con el código 6, o la rama `borrador-...` ya no está y no hay enlace, primero hay que mirar en YouTube Studio.

El permiso solo sirve para subir. Pasar un video a público, cambiarle la hora, corregirlo o borrarlo se hace en Studio.

## Compilar y probar

Ubuntu 24.04:

```bash
sudo apt install g++ cmake ninja-build libcurl4-openssl-dev nlohmann-json3-dev python3 jq
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

Las pruebas usan un YouTube de mentira en la misma máquina. Nunca se conectan al de verdad.

| Opción de CMake | Efecto |
| --- | --- |
| `-DSUBIDA_WERROR=ON` | Las advertencias detienen la compilación |
| `-DSUBIDA_SANITIZE=ON` | Activa AddressSanitizer (con detección de fugas) y UBSan |
| `-DSUBIDA_BUILD_TESTS=OFF` | No compila las pruebas |

## El programa solo

```bash
./build/subir revisar video.mp4 texto.txt --visibilidad publico   # muestra, sin conectarse
./build/subir publicar video.mp4 texto.txt                        # sube, en privado
./build/subir publicar video.mp4 texto.txt --publicar-a "2026-12-30 08:00"   # y YouTube lo publica solo
```

| Opción | Por defecto | |
| --- | --- | --- |
| `--visibilidad privado\|oculto\|publico` | `privado` | |
| `--publicar-a "AAAA-MM-DD HH:MM"` | sin hora | Hora de Bogotá. Solo con `privado` |
| `--categoria N` | 28 | Ciencia y tecnología |
| `--idioma CODIGO` | `es` | Del audio y del texto |
| `--para-ninos` | no | |
| `--contenido-alterado` | no | Solo para contenido *realista* alterado. YouTube no lo exige para animación |
| `--resultado ARCHIVO` | | Escribe el número, el enlace y la hora confirmada en JSON |

| Código de salida | Qué hacer |
| --- | --- |
| 2 | Corregir el texto, el video o las opciones |
| 3 | Conectar la cuenta otra vez |
| 4 | Esperar: se agotó el cupo del día |
| 5 | Repetir más tarde: falló la red o YouTube |
| 6 | Mirar en YouTube Studio antes de repetir: el video pudo quedar subido |
