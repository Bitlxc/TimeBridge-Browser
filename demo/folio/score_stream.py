"""Small same-port RFC 6455 scoreboard fixture for the sample H5 page."""
import json
import select
import time

from wsproto import ConnectionType, WSConnection
from wsproto.events import AcceptConnection, CloseConnection, Ping, TextMessage
from wsproto.utilities import RemoteProtocolError


def serve_score(handler):
    server = handler.server
    if handler.headers.get('Upgrade', '').lower() != 'websocket':
        return handler.send_error(426)
    if not server.score_sockets.acquire(False):
        return handler.send_error(503)
    ws = WSConnection(ConnectionType.SERVER)
    sock = handler.connection
    handler.close_connection = True
    try:
        headers = [(k.encode('ascii'), v.encode('latin1')) for k, v in handler.headers.items()]
        ws.initiate_upgrade_connection(headers, handler.path)
        list(ws.events())
        sock.settimeout(2)
        sock.sendall(ws.send(AcceptConnection()))
        last = None
        while not server.stopping.is_set():
            tick = time.monotonic() - server.score_start
            away = int(tick // 6) % 2
            if away != last:
                msg = json.dumps({'home': 1, 'away': away})
                sock.sendall(ws.send(TextMessage(data=msg)))
                last = away
            if select.select([sock], [], [], min(1, 6-tick%6))[0]:
                chunk = sock.recv(4096)
                if not chunk:
                    break
                ws.receive_data(chunk)
                for event in ws.events():
                    if isinstance(event, (CloseConnection, Ping)):
                        sock.sendall(ws.send(event.response()))
                        if isinstance(event, CloseConnection):
                            return
                    else:
                        return
    except (RemoteProtocolError, OSError, ValueError):
        return
    finally:
        server.score_sockets.release()
