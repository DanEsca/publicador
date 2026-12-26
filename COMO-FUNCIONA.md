# Cómo funciona

Para leer con el código al lado. Primero la idea, después cada pieza y al final las banderas.

## La idea en un minuto

```
video + texto ──> borrador cifrado ───> revisar ──> [ aprobación ] ──> subir ──> YouTube
                                                                              ▲
                                             el permiso, guardado en GitHub ──┘
```

El permiso solo existe a la derecha de la aprobación. GitHub no se lo entrega al paso `subir` hasta que alguien aprueba.

## Pieza por pieza

### 1. `video_text`: rechazar temprano

Lee el título y la descripción y aplica los límites de YouTube antes de conectarse. Los caracteres se cuentan sobre UTF-8: «ñ» ocupa dos bytes y vale por uno.

### 2. `http`: libcurl con RAII

libcurl es una biblioteca de C: entrega punteros que alguien debe liberar. Cada uno vive en un `std::unique_ptr` con su propio destructor (`curl_easy_cleanup`, `curl_slist_free_all`), así que se liberan aunque haya una excepción.

- **El video no se carga en memoria.** `on_read()` entrega pedazos del archivo cuando libcurl los pide.
- **Los callbacks son `noexcept`.** Los llama código de C, y una excepción no puede atravesarlo. Por eso capturan todo y devuelven un error.
- **Solo https y sin redirecciones.** El permiso viaja en una cabecera, y no debe terminar en otro servidor.

### 3. `oauth`: dos permisos, uno corto y uno largo

El *refresh token* es el permiso duradero y se guarda en GitHub. El programa lo cambia por un *access token*, que sirve una hora, y ese es el que acompaña cada pedido. Si el corto se filtrara, vencería solo.

El permiso pedido es `youtube.upload`: alcanza para subir, y no para borrar ni leer los videos del canal.

### 4. `uploader`: la subida reanudable

1. **Abrir.** Un `POST` manda el título y los demás datos. YouTube contesta con una dirección propia de esa subida.
2. **Enviar.** Un `PUT` manda el archivo a esa dirección.
3. **Si se corta, preguntar.** Un `PUT` vacío con `Content-Range: bytes */TOTAL` significa «¿cuánto llegó?». YouTube contesta `308` y `Range: bytes=0-999999`.
4. **Seguir** desde el byte siguiente.

Entre intentos espera 1, 2, 4... segundos, o lo que YouTube pida. Nunca supone cuánto llegó: pregunta.

El caso delicado es perder la respuesta *después* de mandar el último byte, porque el video puede existir ya. Ahí pregunta, y si no logra confirmarlo termina con el código 6 en lugar de repetir. Repetir a ciegas lo dejaría duplicado.

### 5. `publicar.yml` y `scripts/`: el flujo en GitHub

- **El borrador** es una rama temporal con un solo archivo cifrado (AES-256). El repositorio es público, así que cualquiera puede bajar ese archivo, pero no abrirlo. La clave es nueva en cada subida y viaja solo en el pedido a GitHub.
- **Las huellas SHA-256** del video y del texto pasan del primer paso al segundo. Si algo cambió después de revisar, no se sube.
- **La aprobación se comprueba.** Si el entorno `youtube` no exige un revisor, o deja saltárselo, el flujo se detiene antes de empezar.
- **El borrador se borra antes de empezar a subir.** Si la máquina se apaga a mitad de camino, nadie repite la subida a ciegas: hay que mirar en Studio. Si se sabe que no se subió, por ejemplo por cupo agotado, el borrador vuelve.

## Por qué corre en GitHub

| Opción | A favor | En contra |
| --- | --- | --- |
| **GitHub Actions, repositorio público** | Gratis sin tope de minutos; pide aprobación antes de entregar el permiso; se aprueba desde el teléfono | El código del subidor queda a la vista |
| GitHub Actions, repositorio privado | Nada a la vista | En la cuenta gratuita no hay aprobación obligatoria y los minutos tienen tope |
| Cloudflare Workers | Gratis | No corre este programa de C++, y la nube donde se prepara el video no puede conectarse a él |
| La nube donde se prepara el video | Nada que instalar | El asistente de IA vería el permiso |
| Un computador propio | El permiso no sale de casa | Hay que tenerlo encendido |

Lo que conviene saber:

- **Lo que GitHub no impide.** Quien use la cuenta del dueño, también un asistente de IA autorizado, cuenta como el dueño: GitHub no distingue quién toca «Aprobar». Nadie puede leer el permiso guardado, pero no aprobar por el dueño es una regla y no un candado.
- **Lo que se ve en público.** El título y la descripción aparecen en la página de la ejecución desde que se pide la subida. El video, no.
- **Los términos de GitHub** piden que Actions se use para algo relacionado con el proyecto del repositorio. Subir el video que produce el canal parece encajar, pero es una interpretación.

## Banderas de compilación y enlazado

CMake las pone solas. A mano sería:

```bash
g++ -std=c++20 -O3 -Wall -Wextra -Wconversion -Iinclude src/*.cpp apps/subir.cpp -lcurl -o subir
```

| Bandera | Para qué |
| --- | --- |
| `-std=c++20` | `std::span`, `starts_with` y compañía |
| `-O3` | Optimiza (lo pone `CMAKE_BUILD_TYPE=Release`) |
| `-Wall -Wextra -Wconversion` | Avisa de errores probables, como perder dígitos al convertir números |
| `-Iinclude` | Dónde buscar `subida/*.hpp` |
| `-lcurl` | Enlaza libcurl. Va después de los archivos que la usan, porque el enlazador lee de izquierda a derecha |

nlohmann/json no lleva `-l`: es solo cabeceras y se compila junto con el programa. En CMake, `CURL::libcurl` trae la ruta y la biblioteca juntas.

## Qué está probado y qué no

Probado contra el servidor de mentira, también con AddressSanitizer y UBSan: subida normal, cortes y reanudación, respuesta final perdida, sesión caducada, permiso vencido (el corto y el largo), cupo agotado, datos rechazados, cuenta sin canal y visibilidad distinta de la pedida.

Contra Google de verdad solo se probó que rechaza un permiso falso.

Falta, porque necesita la cuenta conectada:

- La primera subida real, y que YouTube acepte la categoría y el idioma.
- El flujo completo en GitHub, con la aprobación desde el iPhone. Los scripts se probaron con un GitHub simulado.
- El permiso de Google en modo Personal.

## Fuentes, leídas el 26 de diciembre de 2026

- Subida reanudable: https://developers.google.com/youtube/v3/guides/using_resumable_upload_protocol
- Datos del video y sus límites: https://developers.google.com/youtube/v3/docs/videos
- Cupo de 100 subidas al día: https://developers.google.com/youtube/v3/docs/videos/insert
- Duración de los permisos: https://developers.google.com/identity/protocols/oauth2
- Aprobaciones en GitHub: https://docs.github.com/en/actions/reference/workflows-and-actions/deployments-and-environments
- Términos de GitHub Actions: https://docs.github.com/en/site-policy/github-terms/github-terms-for-additional-products-and-features
