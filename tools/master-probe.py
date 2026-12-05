# Prüft einen re-sacredgold-Master von außen (Protokoll "RSGM", engine/net/protocol.h, Zahlen little-endian).
#   uv run --no-project python -I tools/master-probe.py host:port             Seite 0 der Spielliste abfragen
#   uv run --no-project python -I tools/master-probe.py host:port --register  wie ein Host eine Sitzung "Probe"
#                                                                             anmelden, Liste lesen, abmelden
import random, socket, struct, sys

host, _, port = sys.argv[1].partition(':')
addr = (host, int(port or 26181))
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.settimeout(3)


def ask(typ, body, pad=0):
    nonce = random.getrandbits(32)
    pkt = b'RSGM' + struct.pack('<HBBI', 1, typ, 0, nonce) + body
    pkt += bytes(max(0, pad - len(pkt)))
    s.sendto(pkt, addr)
    while True:
        data, _ = s.recvfrom(2048)  # socket.timeout, wenn nichts kommt
        if data[:4] == b'RSGM' and struct.unpack('<I', data[8:12])[0] == nonce:
            return data[6], data[12:]


def listing():
    typ, body = ask(4, struct.pack('<H', 0), pad=128)  # List, Seite 0, auf 128 Byte aufgefüllt
    if typ != 5:
        sys.exit(f'Liste abgelehnt, Typ {typ}')
    return struct.unpack('<HHH', body[:6])[2]


try:
    print(f'Sitzungen gesamt: {listing()}')
    if '--register' in sys.argv:
        key = random.getrandbits(64)
        name = b'Probe'
        body = struct.pack('<QBBBBBBII', key, 1, 4, 0, 0, 1, 0, 1, 0) + bytes([len(name)]) + name
        typ, rb = ask(1, body)  # Register
        if typ != 2:
            sys.exit(f'Anmeldung abgelehnt, Typ {typ}')
        sid, refresh, ip, sport = struct.unpack('<IHIH', rb[:12])
        print(f'angemeldet: Kennung {sid}, auffrischen alle {refresh} s, gesehen von Port {sport}')
        print(f'Sitzungen gesamt: {listing()}')
        s.sendto(b'RSGM' + struct.pack('<HBBI', 1, 3, 0, 0) + struct.pack('<Q', key), addr)  # Unregister
except socket.timeout:
    sys.exit('keine Antwort')
