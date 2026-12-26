# Conectar la cuenta de YouTube

Se hace una sola vez y se puede hacer desde el iPhone, en el navegador. Son tres partes: GitHub guarda, Google autoriza y tú copias tres valores del uno al otro.

**Los tres valores son como contraseñas.** Pégalos solo en GitHub. No los mandes por un chat, ni en una captura de pantalla.

## Antes de empezar: la cuenta y el canal

Las partes 2 y 3 deben hacerse con **la misma cuenta de Google**, la dueña del canal. Google rechaza cualquier otra.

1. **Usa una pestaña de incógnito para Google.** Si el navegador tiene varias cuentas, Google Cloud suele abrir con la principal aunque escojas otra, y la llave queda en la cuenta equivocada. En incógnito, entra solo con la cuenta del canal y haz ahí las partes 2 y 3 completas, sin cerrarla entre una y otra. Deja GitHub en una pestaña normal, donde ya tienes la sesión abierta.
2. **Revisa el canal.** Entra a https://myaccount.google.com/brandaccounts con esa cuenta. Si el canal aparece en la lista, está en una *cuenta de marca*, que para Google es otra identidad. Hay que moverlo primero, porque el modo Personal no la acepta.

### Mover el canal a tu cuenta de Google

Solo si apareció en la lista. Debes ser el propietario principal y no tener otras personas con permisos en Studio.

1. En youtube.com, toca tu foto y cambia al canal.
2. Abre **Configuración**, **Configuración avanzada** y, en la sección de mover el canal, escoge moverlo a tu cuenta de Google.
3. Escoge la cuenta y revisa el nombre que va a quedar.
4. **Si te pide reemplazar o borrar un canal, detente.** Significa que tu cuenta de Google ya tiene otro, y se borraría para siempre con sus videos. Mira antes qué hay en él.
5. Si no pide borrar nada, confirma. Se pierde el historial de búsqueda y de reproducciones del canal. La ayuda de YouTube no dice qué pasa con el nombre que empieza por @, así que revísalo al terminar.

## Parte 1. GitHub: dónde se guarda

1. Entra a https://github.com/new, ponle un nombre (por ejemplo, `publicador`), marca **Public** y toca **Create repository**.
2. En el repositorio, abre **Settings**, **Environments** y **New environment**. Escríbelo así: `youtube`.
3. Marca **Required reviewers**, busca tu usuario en el campo que aparece y tócalo. Con marcar la casilla no basta.
4. Deja **Prevent self-review** sin marcar. Las subidas se piden con tu cuenta, y con esa opción no podrías aprobarlas.
5. Desmarca **Allow administrators to bypass configured protection rules**.
6. Toca **Save protection rules** y deja la página abierta.

## Parte 2. Google: crear la llave

1. Entra a https://console.cloud.google.com/auth/overview/personal y toca la foto de arriba a la derecha: el correo debe ser el de la cuenta del canal. En modo **Personal** solo puede dar el permiso la cuenta que crea la llave, y ese permiso no vence a los siete días.
2. Deja que cree un proyecto nuevo.
3. En el tipo de aplicación, escoge **Web application**.
4. En las direcciones autorizadas (**Authorized redirect URIs**), agrega `https://developers.google.com/oauthplayground`, sin barra al final.
5. Lee los términos y, si estás de acuerdo, acéptalos y toca **Continue**.
6. Aparecen el **Client ID** y el **Client secret**. No cierres esa ventana todavía: el secreto se muestra una sola vez.
7. En la página de GitHub, toca **Add environment secret** y guarda cada uno con este nombre exacto:
   - `YT_CLIENT_ID`
   - `YT_CLIENT_SECRET`
8. En https://console.cloud.google.com/apis/library, con el mismo proyecto escogido arriba, busca **YouTube Data API v3** y toca **Enable**.

## Parte 3. Google: dar el permiso

1. En la misma pestaña de incógnito, entra a https://developers.google.com/oauthplayground. Es una página de Google.
2. Toca el engranaje, marca **Use your own OAuth credentials** y pega el Client ID y el Client secret. Sin esto, el permiso se cancela a las 24 horas.
3. En el mismo engranaje, revisa que **Access type** diga **Offline**, y pon **Force prompt** en **Consent Screen**.
4. En el paso 1 de la página, en el campo para escribir tus propios permisos, pega `https://www.googleapis.com/auth/youtube.upload` y toca **Authorize APIs**.
5. Escoge la misma cuenta de la parte 2. Ese permiso solo deja subir videos.
6. De vuelta en la página, toca **Exchange authorization code for tokens**.
7. Copia el **Refresh token** y guárdalo en GitHub como `YT_REFRESH_TOKEN`.

Listo. Ya se puede pedir la primera subida. Los valores no se mandan a nadie.

## Si algo falla

- **`redirect_uri_mismatch`:** la dirección de la parte 2, paso 4 quedó distinta. Google puede tardar entre cinco minutos y unas horas en tomar un cambio.
- **`client_user_mismatch`** («This client is restricted to personal use only»): la identidad que dio el permiso no es la que creó la llave. Hay dos causas:
  - **La llave se creó con otra cuenta.** Abre https://console.cloud.google.com con cada una de tus cuentas: el proyecto, que se llama `personal-mode-app` si no le cambiaste el nombre, aparece en la que lo creó. Si no es la del canal, repite la parte 2 en incógnito con la correcta, reemplaza `YT_CLIENT_ID` y `YT_CLIENT_SECRET` en GitHub y haz la parte 3 con la llave nueva. El proyecto de la otra cuenta ya no sirve para esto.
  - **El canal está en una cuenta de marca.** Muévelo como dice «Antes de empezar» y repite solo la parte 3. La llave sirve.
- **¿Y cambiar el proyecto a External?** Un proyecto Personal no se puede cambiar. Con uno nuevo en External, el permiso vence cada siete días mientras esté en prueba. Publicarlo tampoco es seguro: desde octubre de 2026 hay desarrolladores a los que Google les bloquea los permisos nuevos de YouTube.
- **No aparece el Refresh token:** repite la parte 3 con **Force prompt** en **Consent Screen**.

## Cuándo hay que repetirlo

El permiso no tiene fecha de vencimiento, pero Google lo cancela si pasan seis meses sin usarlo o si tú lo retiras. En ese caso el programa lo dice y se repite solo la parte 3. Google también borra una llave que pase seis meses sin uso, y ahí se repiten la 2 y la 3.

Para retirarlo cuando quieras, entra a tu cuenta de Google, busca las conexiones con apps de terceros y borra la de esta llave.

## Fuentes, leídas el 26 de diciembre de 2026

- Modo Personal: https://support.google.com/cloud/answer/15544987 y https://support.google.com/cloud/answer/15549945
- Mover un canal: https://support.google.com/youtube/answer/3056283
- Ver si hay cuentas de marca: https://support.google.com/youtube/answer/7286468
- Que Personal rechaza las cuentas de marca lo cuentan otros desarrolladores, no Google: https://github.com/aakash-desai/youtube-automation
- Bloqueos en External: https://discuss.google.dev/t/personal-use-oauth-app-new-youtube-grants-hard-blocked-while-drive-and-existing-grants-work/407090
- Llaves de Google: https://support.google.com/cloud/answer/15549257
- Cuándo se cancela un permiso: https://developers.google.com/identity/protocols/oauth2
- Entornos de GitHub: https://docs.github.com/en/actions/how-tos/deploy/configure-and-manage-deployments/manage-environments
