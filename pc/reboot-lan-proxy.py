#!/usr/bin/env python3
"""Alkuone - relais LAN pour le serveur Reboot local (cote PC).

Fortnite Switch parle HTTPS (port 443) aux domaines Epic et WebSocket(s) au
serveur XMPP. Les patchs Alkuone redirigent ces domaines vers l'IP du PC via le
fichier hosts d'Atmosphere. Ce script termine le TLS sur le port 443 puis :

  - requetes HTTP  -> http://127.0.0.1:3551   (LawinServer / backend Reboot)
  - WebSocket      -> 127.0.0.1:80            (XMPP + matchmaker de LawinServer)

Usage :
    python reboot-lan-proxy.py --cert cert.pem --key key.pem
    python reboot-lan-proxy.py --cert cert.pem --key key.pem --listen-port 8443 --backend-port 3551

Certificat auto-signe (une fois, avec openssl) :
    openssl req -x509 -newkey rsa:2048 -nodes -keyout key.pem -out cert.pem -days 3650 -subj "/CN=alkuone"

Le bypass de verification CA (patch exefs disable_ca_verification installe par
Alkuone) permet a la console d'accepter ce certificat.
"""

import argparse
import http.client
import socket
import socketserver
import ssl
import sys
import threading

BUFFER = 65536


def read_http_head(sock):
    data = b""
    while b"\r\n\r\n" not in data and len(data) < 1024 * 256:
        chunk = sock.recv(BUFFER)
        if not chunk:
            break
        data += chunk
    return data


def split_head(data):
    pos = data.find(b"\r\n\r\n")
    if pos < 0:
        return None, b""
    return data[:pos], data[pos + 4:]


def header_value(headers, name):
    for line in headers.split(b"\r\n")[1:]:
        if b":" in line:
            key, value = line.split(b":", 1)
            if key.strip().lower() == name:
                return value.strip()
    return None


def relay(src, dst):
    try:
        while True:
            buf = src.recv(BUFFER)
            if not buf:
                break
            dst.sendall(buf)
    except OSError:
        pass


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        cfg = self.server.cfg
        try:
            self.request.settimeout(30)
            head = read_http_head(self.request)
            headers, rest = split_head(head)
            if headers is None:
                return
            request_line = headers.split(b"\r\n", 1)[0].decode("latin1")
            parts = request_line.split(" ")
            if len(parts) < 3:
                return
            method, path, version = parts[0], parts[1], parts[2]
            upgrade = header_value(headers, b"upgrade")
            if path.startswith("/__alkuone_health"):
                body = (
                    '{"ok":true,"proxy":"alkuone","backend_port":%d,"ws_port":%d}'
                    % (cfg.backend_port, cfg.ws_port)
                ).encode("utf-8")
                out = [
                    b"HTTP/1.1 200 OK",
                    b"Content-Type: application/json",
                    b"Content-Length: " + str(len(body)).encode(),
                    b"Connection: close",
                    b"",
                    b"",
                ]
                self.request.sendall(b"\r\n".join(out) + body)
            elif upgrade is not None and upgrade.lower() == b"websocket":
                self.handle_websocket(headers, rest, cfg)
            else:
                self.handle_http(method, path, headers, rest, cfg)
        except Exception as exc:  # noqa: BLE001 - log and close
            print("[proxy] erreur:", exc, flush=True)

    def handle_websocket(self, headers, rest, cfg):
        self.request.settimeout(None)
        upstream = socket.create_connection(("127.0.0.1", cfg.ws_port), timeout=10)
        upstream.settimeout(None)
        try:
            # Keep the original request (Host, Upgrade, Sec-WebSocket-*), route to Lawin/Retilted/CoreV2/Neonite.
            upstream.sendall(headers + b"\r\n\r\n" + rest)
            print("[proxy] WS/XMPP tunnel -> 127.0.0.1:%d" % cfg.ws_port, flush=True)
            t = threading.Thread(target=relay, args=(upstream, self.request), daemon=True)
            t.start()
            relay(self.request, upstream)
        finally:
            try:
                upstream.close()
            except OSError:
                pass

    def handle_http(self, method, path, headers, rest, cfg):
        length = header_value(headers, b"content-length")
        body = rest
        if length is not None:
            try:
                want = int(length)
            except ValueError:
                want = 0
            while len(body) < want:
                chunk = self.request.recv(BUFFER)
                if not chunk:
                    break
                body += chunk
            body = body[:want]

        forward_headers = {}
        for line in headers.split(b"\r\n")[1:]:
            if b":" not in line:
                continue
            key, value = line.split(b":", 1)
            name = key.strip().decode("latin1")
            lower = name.lower()
            if lower in ("connection", "proxy-connection", "keep-alive", "transfer-encoding", "accept-encoding"):
                continue
            forward_headers[name] = value.strip().decode("latin1")

        conn = http.client.HTTPConnection("127.0.0.1", cfg.backend_port, timeout=30)
        try:
            conn.request(method, path, body=body if body else None, headers=forward_headers)
            resp = conn.getresponse()
            payload = resp.read()
            out = [b"HTTP/1.1 " + str(resp.status).encode() + b" " + resp.reason.encode("latin1")]
            for key, value in resp.getheaders():
                lower = key.lower()
                if lower in ("transfer-encoding", "connection", "content-length", "content-encoding"):
                    continue
                out.append((key + ": " + value).encode("latin1"))
            out.append(b"Content-Length: " + str(len(payload)).encode())
            out.append(b"Connection: close")
            out.append(b"")
            out.append(b"")
            self.request.sendall(b"\r\n".join(out) + payload)
            print("[proxy] %s %s -> %d" % (method, path[:60], resp.status), flush=True)
        finally:
            conn.close()


class ProxyServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True
    ssl_context = None

    def finish_request(self, request, client_address):
        try:
            with self.ssl_context.wrap_socket(request, server_side=True) as tls_sock:
                self.RequestHandlerClass(tls_sock, client_address, self)
        except ssl.SSLError as exc:
            print("[proxy] TLS erreur:", exc, flush=True)
        except OSError as exc:
            print("[proxy] connexion erreur:", exc, flush=True)


def main():
    parser = argparse.ArgumentParser(description="Relais TLS local pour le backend Reboot (Alkuone)")
    parser.add_argument("--cert", default="cert.pem", help="certificat TLS (PEM)")
    parser.add_argument("--key", default="key.pem", help="cle privee TLS (PEM)")
    parser.add_argument("--listen-ip", default="0.0.0.0", help="IP d'ecoute (defaut 0.0.0.0)")
    parser.add_argument("--listen-port", type=int, default=443, help="port HTTPS (defaut 443)")
    parser.add_argument("--backend-port", type=int, default=3551, help="port HTTP de LawinServer (defaut 3551)")
    parser.add_argument("--ws-port", type=int, default=80, help="port WebSocket/XMPP de LawinServer (defaut 80)")
    cfg = parser.parse_args()

    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cfg.cert, cfg.key)

    server = ProxyServer((cfg.listen_ip, cfg.listen_port), Handler)
    server.cfg = cfg
    server.ssl_context = ctx
    print("[proxy] ecoute HTTPS %s:%d -> backend 127.0.0.1:%d, ws 127.0.0.1:%d"
          % (cfg.listen_ip, cfg.listen_port, cfg.backend_port, cfg.ws_port), flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\n[proxy] arret")
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
