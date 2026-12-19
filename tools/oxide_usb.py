"""OXIDE tape transfer. Only a listening OXIDE replies to the initial query."""
from contextlib import contextmanager
import secrets
import struct
import time
import zlib

HEADER = b"\xf0\x7dOX"


def frame(sequence, payload):
    """SysEx carries seven bits per byte, least significant bits first."""
    data = payload + struct.pack("<I", zlib.crc32(payload))
    bits = int.from_bytes(data, "little")
    packed = bytes((bits >> i) & 127 for i in range(0, len(data) * 8, 7))
    return HEADER + bytes([sequence & 127]) + packed + b"\xf7"


def packets(tape, deck=None):
    if deck not in (None, "A", "B"):
        raise ValueError("Choose tape A or B.")
    yield b"B" + struct.pack("<I", len(tape) - 4) + tape[:4] + (deck or "").encode("ascii")
    for pos in range(4, len(tape), 256):
        yield b"D" + struct.pack("<I", pos - 4) + tape[pos:pos + 256]
    yield b"E"


def find_port(dev, name):
    names = (name,) if name else ("OXIDE", "Felucca", "FM-1")
    ports = dev.get_ports()
    matches = [i for i, p in enumerate(ports) if any(s.lower() in p.lower() for s in names)]
    if not matches:
        raise ValueError("No FM-1 MIDI port. Turn it on normally and connect a USB data cable.")
    if len(matches) > 1:
        raise ValueError("Multiple FM-1 ports. Connect just one or specify --port.")
    return matches[0]


def unpack_reply(data):
    """Data replies use the same seven-bit packing and CRC as requests."""
    packed = data[6:-1]
    bits = sum(v << (7 * i) for i, v in enumerate(packed))
    size = len(packed) * 7 // 8
    if not 22 <= size <= 276 or bits >> (size * 8):
        raise ValueError("Invalid OXIDE reply size")
    raw = bits.to_bytes(size, "little")
    if zlib.crc32(raw[:-4]) != struct.unpack("<I", raw[-4:])[0]:
        raise ValueError("Invalid OXIDE reply checksum")
    return raw[:-4]


@contextmanager
def connection(port):
    try:
        import rtmidi
    except ImportError:
        raise ValueError("USB transfer needs python-rtmidi.") from None
    rx, tx = rtmidi.MidiIn(), rtmidi.MidiOut()
    try:
        rx.open_port(find_port(rx, port))
        rx.ignore_types(sysex=False, timing=True, active_sense=True)
        tx.open_port(find_port(tx, port))

        def request(seq, payload):
            message = frame(seq, payload)
            for _ in range(3):
                tx.send_message(list(message))
                deadline = time.monotonic() + 1
                while time.monotonic() < deadline:
                    reply = rx.get_message()
                    if not reply:
                        time.sleep(0.0005)
                        continue
                    data = bytes(reply[0])
                    if len(data) < 7 or data[:5] != message[:5] or data[-1] != 0xf7:
                        continue
                    if data[5] == 7:  # CRC mismatch
                        break
                    if data[5]:
                        if payload[:1] == b"B" and len(payload) == 10 and data[5] == 4:
                            raise ValueError("This firmware needs deck selection on the FM-1. "
                                             "Use GLO + PLAY, then choose the FM-1 selection.")
                        if data[5] == 9:
                            raise ValueError("Select a recorded tape and wait for its first wrap. Cancel any pending SEQ.")
                        if payload[:1] == b"R":
                            raise ValueError("Cannot read this deck. Stop Journey and use firmware with USB export.")
                        raise ValueError(f"Tape transfer refused ({data[5]}). Stop Journey and retry.")
                    if payload[:1] == b"R":
                        try:
                            raw = unpack_reply(data)
                        except ValueError:
                            break
                        if raw[:8] != payload[1:]:
                            continue
                        return raw[8:]
                    if len(data) != 7:
                        continue
                    return
            if payload == b"?":
                raise ValueError("No response from OXIDE. Install the standalone tape build and start it normally.")
            raise ValueError("USB transfer interrupted. Check the connection and retry.")

        request(0, b"?")
        yield request
    finally:
        rx.close_port()
        tx.close_port()


def send(tape, port=None, progress=None, deck=None):
    with connection(port) as request:
        for i, payload in enumerate(packets(tape, deck), 1):
            request(i, payload)
            if progress and (i % 16 == 0 or payload == b"E"):
                progress(100 if payload == b"E" else min(99, (i - 1) * 25600 // (len(tape) - 4)))


def receive(port=None, progress=None):
    token = struct.pack("<I", secrets.randbits(32) or 1)
    pcm = bytearray()
    size, tag, seq = 0, None, 1
    with connection(port) as request:
        try:
            while not size or len(pcm) < size:
                data = request(seq, b"R" + token + struct.pack("<I", len(pcm)))
                count, fmt = struct.unpack_from("<I4s", data)
                if (fmt not in (b"OXT1", b"OXT2") or count % 2 or not 22050 <= count <= 176400
                        or (size and (size, tag) != (count, fmt))
                        or len(data) != 8 + min(256, count - len(pcm))):
                    raise ValueError("Inconsistent OXIDE tape data. Try reading the tape again.")
                size, tag = count, fmt
                pcm.extend(data[8:])
                seq += 1
                if progress and (seq % 16 == 0 or len(pcm) == size):
                    progress(len(pcm) * 100 // size)
        finally:
            if size:
                request(seq, b"X" + token)
    return tag + pcm
