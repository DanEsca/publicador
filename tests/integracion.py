"""Prueba `subir` contra un YouTube de mentira. Uso: integracion.py <ruta de subir>

El servidor imita la subida reanudable según
https://developers.google.com/youtube/v3/guides/using_resumable_upload_protocol
"""
import datetime
import http.server
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import traceback
import unittest
import urllib.parse

SUBIR = sys.argv.pop(1)
VIDEO = b"\0\0\0\x20ftypisom" + os.urandom(3_000_000)
TEXTO = "TÍTULO\nDos «pueblos» & más\n\nDESCRIPCIÓN\nUno.\n\n#Shorts\n---\nNOTAS\nno se publica\n"
BOGOTA = datetime.timezone(datetime.timedelta(hours=-5))
SECRETOS = {"YT_CLIENT_ID": "id-abc", "YT_CLIENT_SECRET": "clave+secreta/1", "YT_REFRESH_TOKEN": "1//duradero"}


def en(minutos):
    """La hora de Bogotá dentro de tantos minutos: como se escribe en la opción y como la pide YouTube."""
    momento = datetime.datetime.now(BOGOTA).replace(second=0, microsecond=0) + datetime.timedelta(minutes=minutos)
    return (f"{momento:%Y-%m-%d %H:%M}", f"{momento.astimezone(datetime.timezone.utc):%Y-%m-%dT%H:%M:%SZ}",
            momento.timestamp())


def error(reason, message="mensaje"):
    return {"error": {"message": message, "errors": [{"reason": reason}]}}


class YouTube(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self):
        super().__init__(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.server_address[1]}"
        self.received = b""       # lo que ya guardó la sesión actual
        self.metadata = None
        self.videos = 0           # videos creados: nunca debe pasar de uno
        self.sessions = 0
        self.tokens = 0           # permisos de una hora entregados
        self.valid_token = None
        self.puts = []            # Content-Range de cada PUT
        self.token_error = None
        self.open_answers = []    # respuestas forzadas al abrir: (código, cuerpo, cabeceras)
        self.put_faults = []      # una por PUT con datos: ver Handler.do_PUT
        self.query_faults = []    # una por consulta de avance: un código, o None para contestar bien
        self.privacy = None
        self.publish_at = None    # la hora que contesta en lugar de la pedida; "" es no contestarla
        self.location = None
        self.problems = []

    def handle_error(self, request, client_address):
        problem = sys.exc_info()[1]
        if not isinstance(problem, OSError):  # los cortes son a propósito; lo demás es un pedido mal hecho
            self.problems.append("".join(traceback.format_exception(problem)))


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def answer(self, status, body=None, headers=None):
        data = b"" if body is None else json.dumps(body).encode()
        self.send_response(status)
        for name, value in (headers or {}).items():
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def cut(self):
        self.close_connection = True
        self.connection.shutdown(socket.SHUT_RDWR)

    def authorized(self):
        if self.headers["Authorization"] == f"Bearer {self.server.valid_token}":
            return True
        self.answer(401, error("authError"))
        return False

    def do_POST(self):
        yt = self.server
        body = self.rfile.read(int(self.headers["Content-Length"]))
        if self.path == "/token":
            fields = dict(urllib.parse.parse_qsl(body.decode()))
            expected = {"grant_type": "refresh_token", "client_id": SECRETOS["YT_CLIENT_ID"],
                        "client_secret": SECRETOS["YT_CLIENT_SECRET"], "refresh_token": SECRETOS["YT_REFRESH_TOKEN"]}
            if yt.token_error or fields != expected:
                return self.answer(400, {"error": yt.token_error or "invalid_request"})
            yt.tokens += 1
            yt.valid_token = f"una-hora-{yt.tokens}"
            return self.answer(200, {"access_token": yt.valid_token, "expires_in": 3599})
        if not self.authorized():
            return None
        assert self.path == "/upload/youtube/v3/videos?uploadType=resumable&part=snippet,status", self.path
        if yt.open_answers:
            return self.answer(*yt.open_answers.pop(0))
        assert int(self.headers["X-Upload-Content-Length"]) == len(VIDEO)
        yt.metadata = json.loads(body)
        yt.received = b""
        yt.sessions += 1
        location = yt.location or f"{yt.url}/sesion/{yt.sessions}"
        return self.answer(200, headers={"Location": location})

    def created(self):
        yt = self.server
        status = {"uploadStatus": "uploaded", "privacyStatus": yt.privacy or yt.metadata["status"]["privacyStatus"]}
        asked = yt.metadata["status"].get("publishAt")
        if asked:  # sin esto, YouTube lo publicaría de inmediato o lo rechazaría
            assert yt.metadata["status"]["privacyStatus"] == "private", yt.metadata
            assert datetime.datetime.fromisoformat(asked.replace("Z", "+00:00")).timestamp() > time.time(), asked
        confirmed = asked if yt.publish_at is None else yt.publish_at
        if confirmed:
            status["publishAt"] = confirmed
        return self.answer(201, {"id": "abc123", "status": status})

    def incomplete(self):
        count = len(self.server.received)
        return self.answer(308, headers={"Range": f"bytes=0-{count - 1}"} if count else {})

    def do_PUT(self):
        yt = self.server
        content_range = self.headers["Content-Range"]
        length = int(self.headers["Content-Length"] or 0)
        yt.puts.append(content_range)
        if self.path != f"/sesion/{yt.sessions}":
            self.rfile.read(length)
            return self.answer(404)

        if content_range == f"bytes */{len(VIDEO)}":
            if not self.authorized():
                return None
            fault = yt.query_faults.pop(0) if yt.query_faults else None
            if fault:
                return self.answer(fault)
            return self.created() if len(yt.received) == len(VIDEO) else self.incomplete()

        first = int(content_range.split()[1].split("-")[0]) if content_range else 0
        assert first == len(yt.received) and first + length == len(VIDEO), (content_range, len(yt.received))
        fault = yt.put_faults.pop(0) if yt.put_faults else None
        if fault == "sin permiso":
            yt.valid_token = None
        if isinstance(fault, int) and fault < 1000 or not self.headers["Authorization"].endswith(str(yt.valid_token)):
            self.rfile.read(length)
            return self.answer(fault, error("backendError")) if isinstance(fault, int) else self.answer(401)
        if isinstance(fault, int):  # guarda esa cantidad de bytes y corta la conexión
            yt.received += self.rfile.read(fault)
            return self.cut()
        yt.received += self.rfile.read(length)
        yt.videos += 1
        return self.cut() if fault == "sin respuesta" else self.created()


class Subida(unittest.TestCase):
    def setUp(self):
        self.yt = YouTube()
        threading.Thread(target=self.yt.serve_forever, args=(0.01,), daemon=True).start()
        self.addCleanup(self.yt.server_close)
        self.addCleanup(self.yt.shutdown)
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.video, self.texto, self.resultado = (os.path.join(folder.name, n) for n in ("v.mp4", "t.txt", "r.json"))
        with open(self.video, "wb") as file:
            file.write(VIDEO)
        with open(self.texto, "w", encoding="utf-8") as file:
            file.write(TEXTO)

    def subir(self, *options, order="publicar", env=None):
        command = [SUBIR, order, self.video, self.texto, "--api", self.yt.url, "--token-url", self.yt.url + "/token",
                   "--espera-ms", "1", "--resultado", self.resultado, *options]
        base = {k: v for k, v in os.environ.items() if not k.startswith("YT_") and "proxy" not in k.lower()}
        run = subprocess.run(command, env=base | (SECRETOS if env is None else env), capture_output=True, text=True,
                             timeout=60)
        self.output = run.stdout + run.stderr
        self.assertEqual(self.yt.problems, [])
        for secret in ["una-hora", *SECRETOS.values()]:  # en ningún caso se imprime el permiso
            self.assertNotIn(secret, self.output)
        return run.returncode

    def assertSubido(self):
        self.assertEqual(self.yt.videos, 1)
        self.assertEqual(self.yt.received, VIDEO)  # byte por byte
        with open(self.resultado, encoding="utf-8") as file:
            self.assertEqual(json.load(file)["id"], "abc123")

    def test_normal(self):
        self.assertEqual(self.subir(), 0)
        self.assertSubido()
        self.assertEqual(self.yt.puts, [None])
        self.assertEqual(self.yt.metadata, {
            "snippet": {"title": "Dos «pueblos» & más", "description": "Uno.\n\n#Shorts", "categoryId": "28",
                        "defaultLanguage": "es", "defaultAudioLanguage": "es"},
            "status": {"privacyStatus": "private", "selfDeclaredMadeForKids": False,
                       "containsSyntheticMedia": False}})

    def test_opciones(self):
        self.assertEqual(self.subir("--visibilidad", "publico", "--contenido-alterado", "--categoria", "27"), 0)
        self.assertEqual(self.yt.metadata["status"], {"privacyStatus": "public", "selfDeclaredMadeForKids": False,
                                                      "containsSyntheticMedia": True})
        self.assertEqual(self.yt.metadata["snippet"]["categoryId"], "27")

    def resultado_json(self):
        with open(self.resultado, encoding="utf-8") as file:
            return json.load(file)

    def assertSinProgramar(self):
        """Quedó subido y en privado, sin hora, y se dijo."""
        self.assertSubido()
        self.assertEqual(self.yt.metadata["status"]["privacyStatus"], "private")
        self.assertNotIn("publishAt", self.yt.metadata["status"])
        self.assertIn("NO quedó programado", self.output)
        self.assertNotIn("publicar_a", self.resultado_json())

    def test_programado(self):
        hora, utc, _ = en(120)
        self.assertEqual(self.subir("--publicar-a", hora), 0)
        self.assertSubido()
        self.assertEqual(self.yt.metadata["status"], {"privacyStatus": "private", "selfDeclaredMadeForKids": False,
                                                      "containsSyntheticMedia": False, "publishAt": utc})
        self.assertIn("Programado: YouTube lo publica solo el ", self.output)
        self.assertNotIn("Atención", self.output)
        self.assertEqual(self.resultado_json()["publicar_a"], utc)

    def test_programado_y_con_cortes(self):
        hora, utc, _ = en(120)
        self.yt.put_faults = [1_000_000, "sin respuesta"]
        self.assertEqual(self.subir("--publicar-a", hora), 0)
        self.assertSubido()
        self.assertEqual((self.yt.sessions, self.yt.metadata["status"]["publishAt"]), (1, utc))

    def test_aprobado_tarde_queda_en_privado(self):
        for minutos in (-3 * 24 * 60, -1, 0, 1, 14):
            with self.subTest(minutos=minutos):
                self.yt.videos = 0
                self.assertEqual(self.subir("--publicar-a", en(minutos)[0]), 0)
                self.assertSinProgramar()

    def test_la_hora_se_acerca_durante_la_subida(self):
        """Empezó a tiempo, pero un corte la dejó sin margen: no se termina una subida que saldría sola."""
        hora, _, momento = en(120)
        self.yt.put_faults = [1_000_000]
        margen = int(momento - time.time()) - 3  # alcanza por tres segundos, y el reintento espera cuatro
        self.assertEqual(self.subir("--publicar-a", hora, "--margen-s", str(margen), "--espera-ms", "4000"), 0)
        self.assertEqual(self.yt.sessions, 2)
        self.assertSinProgramar()

    def test_la_hora_se_acerca_antes_de_abrir(self):
        hora, _, momento = en(120)
        self.yt.open_answers = [(503, error("backendError"))]
        margen = int(momento - time.time()) - 3
        self.assertEqual(self.subir("--publicar-a", hora, "--margen-s", str(margen), "--espera-ms", "4000"), 0)
        self.assertEqual(self.yt.sessions, 1)
        self.assertSinProgramar()

    def test_youtube_no_confirma_la_hora(self):
        hora, utc, _ = en(120)
        for contestada in ("", "2030-01-01T00:00:00Z"):
            self.yt.publish_at = contestada
            self.assertEqual(self.subir("--publicar-a", hora), 0)
            self.assertIn("no confirmó esa hora", self.output)
            self.assertNotIn("publicar_a", self.resultado_json())
        self.yt.publish_at = utc.replace("Z", ".000Z")  # la misma, escrita con milésimas
        self.assertEqual(self.subir("--publicar-a", hora), 0)
        self.assertIn("Programado", self.output)

    def test_youtube_rechaza_la_hora(self):
        self.yt.open_answers = [(400, error("invalidPublishAt"))]
        self.assertEqual(self.subir("--publicar-a", en(120)[0]), 2)
        self.assertIn("invalidPublishAt", self.output)
        self.assertEqual(self.yt.videos, 0)

    def test_hora_mal_escrita_no_se_conecta(self):
        for hora in ("8am", "2026-12-30", "2026-02-30 08:00", ""):
            self.assertEqual(self.subir("--publicar-a", hora), 2)
        for visibilidad in ("publico", "oculto"):
            self.assertEqual(self.subir("--publicar-a", en(120)[0], "--visibilidad", visibilidad), 2)
        self.assertEqual(self.yt.tokens, 0)

    def test_revisar_muestra_la_hora(self):
        self.assertEqual(self.subir("--publicar-a", "2099-12-30 08:00", order="revisar", env={}), 0)
        self.assertIn("publica solo: miércoles 30 de diciembre de 2099, 8:00 a. m. (hora de Bogotá)", self.output)
        self.assertIn("hasta el miércoles 30 de diciembre de 2099, 7:45 a. m. (hora de Bogotá)", self.output)
        self.assertTrue(self.output.startswith("## Dos «pueblos» & más\n"))  # de aquí sale el nombre del trabajo
        for minutos in (-1, 14):
            self.assertEqual(self.subir("--publicar-a", en(minutos)[0], order="revisar", env={}), 2)
            self.assertIn("ya no alcanza", self.output)
        self.assertEqual(self.subir(order="revisar", env={}), 0)
        self.assertNotIn("publica solo", self.output)

    def test_corte_y_reanudacion(self):
        self.yt.put_faults = [1_000_000, 500_000]
        self.assertEqual(self.subir(), 0)
        self.assertSubido()
        total = len(VIDEO)
        self.assertEqual(self.yt.puts, [None, f"bytes */{total}", f"bytes 1000000-{total - 1}/{total}",
                                        f"bytes */{total}", f"bytes 1500000-{total - 1}/{total}"])

    def test_corte_antes_del_primer_byte(self):
        self.yt.put_faults = [503]
        self.assertEqual(self.subir(), 0)
        self.assertSubido()

    def test_se_pierde_la_respuesta_final(self):
        self.yt.put_faults = ["sin respuesta"]
        self.yt.query_faults = [503]
        self.assertEqual(self.subir(), 0)
        self.assertSubido()  # se recupera sin subirlo dos veces

    def test_sin_confirmar_no_repite(self):
        self.yt.put_faults = ["sin respuesta"]
        self.yt.query_faults = [404]
        self.assertEqual(self.subir(), 6)
        self.assertEqual((self.yt.videos, self.yt.sessions), (1, 1))
        self.assertIn("Studio", self.output)

    def test_sesion_caducada_empieza_de_nuevo(self):
        self.yt.put_faults = [1_000_000]
        self.yt.query_faults = [404]
        self.assertEqual(self.subir(), 0)
        self.assertSubido()
        self.assertEqual(self.yt.sessions, 2)

    def test_se_rinde(self):
        self.yt.put_faults = [503] * 50
        self.assertEqual(self.subir(), 6)  # salió completo y nadie confirmó: no se da por fallido
        self.yt.open_answers = [(503, error("backendError"))] * 50
        self.assertEqual(self.subir(), 5)
        self.assertEqual(self.yt.videos, 0)

    def test_permiso_de_una_hora_vence_en_el_envio(self):
        self.yt.put_faults = ["sin permiso"]
        self.assertEqual(self.subir(), 0)
        self.assertSubido()
        self.assertEqual(self.yt.tokens, 2)

    def test_permiso_duradero_vencido(self):
        self.yt.token_error = "invalid_grant"
        self.assertEqual(self.subir(), 3)
        self.assertIn("CONECTAR-CUENTA.md", self.output)

    def test_clave_de_cliente_mala(self):
        self.yt.token_error = "invalid_client"
        self.assertEqual(self.subir(), 3)

    def test_falta_el_permiso(self):
        self.assertEqual(self.subir(env={}), 3)
        self.assertEqual(self.subir(env=SECRETOS | {"YT_REFRESH_TOKEN": " \n"}), 3)

    def test_permiso_copiado_con_espacios(self):
        self.assertEqual(self.subir(env={k: f" {v}\n" for k, v in SECRETOS.items()}), 0)

    def test_cupo_agotado(self):
        for reason in ("quotaExceeded", "uploadLimitExceeded"):
            self.yt.open_answers = [(403, error(reason))]
            self.assertEqual(self.subir(), 4)
        self.assertEqual(self.yt.sessions, 0)

    def test_demasiado_rapido_espera(self):
        self.yt.open_answers = [(403, error("rateLimitExceeded")), (503, error("backendError"), {"Retry-After": "1"})]
        self.assertEqual(self.subir(), 0)
        self.assertIn("1000 ms", self.output)

    def test_datos_rechazados(self):
        self.yt.open_answers = [(400, error("invalidTitle", "The title is invalid"))]
        self.assertEqual(self.subir(), 2)
        self.assertIn("invalidTitle", self.output)

    def test_cuenta_sin_canal(self):
        self.yt.open_answers = [(401, error("youtubeSignupRequired"))] * 2
        self.assertEqual(self.subir(), 3)
        self.assertIn("canal", self.output)

    def test_no_envia_el_permiso_a_otro_sitio(self):
        for location in ("https://example.com/robo", "http://www.googleapis.com/x", "https://malgoogleapis.com/x"):
            self.yt.location = location
            self.assertEqual(self.subir(), 5)
        self.assertEqual(self.yt.puts, [])

    def test_visibilidad_distinta_avisa(self):
        self.yt.privacy = "private"
        self.assertEqual(self.subir("--visibilidad", "publico"), 0)
        self.assertIn("Atención", self.output)

    def test_sin_titulo_no_se_conecta(self):
        with open(self.texto, "w", encoding="utf-8") as file:
            file.write("TÍTULO\n\nDESCRIPCIÓN\nHola\n")
        self.assertEqual(self.subir(), 2)
        self.assertEqual(self.yt.tokens, 0)

    def test_no_es_video(self):
        with open(self.video, "wb") as file:
            file.write(b"<html>no soy un video</html>")
        self.assertEqual(self.subir(), 2)

    def test_revisar_no_se_conecta(self):
        self.assertEqual(self.subir("--visibilidad", "publico", order="revisar", env={}), 0)
        self.assertIn("## Dos «pueblos» & más", self.output)
        self.assertIn("PÚBLICO", self.output)
        self.assertNotIn("no se publica", self.output)
        self.assertEqual(self.yt.tokens, 0)


if __name__ == "__main__":
    unittest.main()
