"""Extend the pinned WCH EVT Broadcaster while retaining its boot and BLE init."""

import hashlib
import struct
import sys
from pathlib import Path

WCH_HEX_SHA256 = "8d1d59ffd6340cb3f0eeea2b417e1535da0325f5da3cf86614ab722697a6ab77"
APP_ADDRESS = 0x1DAAC
ADVERT_ADDRESS_CODE = 0x2D88
ADVERT_SIZE_CODE = 0x2D90
MAIN_LOOP_CALL = 0x2DFE
ADVERT = bytes.fromhex("0201041A16D2FC440000") + bytes((0x3A, 0)) * 10
DEBUG_UART_SETUP = 0x2DE4
DEBUG_PRINTF = 0x1BF82


def decode_hex(raw):
    image = bytearray()
    offset = 0
    ended = False
    for line in raw.splitlines():
        record = bytes.fromhex(line[1:].decode("ascii"))
        count, hi, lo, kind = record[:4]
        data = record[4:-1]
        assert line.startswith(b":") and not ended and count == len(data) and sum(record) % 256 == 0
        if kind == 2:
            offset = int.from_bytes(data, "big") << 4
        elif kind == 0:
            address = offset + (hi << 8) + lo
            assert address >= len(image)
            image.extend(b"\xff" * (address - len(image)))
            image.extend(data)
        else:
            assert kind == 1
            ended = True
    assert ended
    return image


def record(kind, address, data=b""):
    value = bytes((len(data), address >> 8, address & 255, kind)) + data
    return b":" + (value + bytes((-sum(value) & 255,))).hex().upper().encode("ascii") + b"\n"


def encode_hex(image):
    result = bytearray()
    for address in range(0, len(image), 16):
        if address and address % 65536 == 0:
            result.extend(record(2, 0, (address >> 4).to_bytes(2, "big")))
        result.extend(record(0, address & 65535, image[address:address + 16]))
    result.extend(record(1, 0))
    return result


def append_payload(image, elf):
    header = struct.unpack_from("<16sHHIIIIIHHHHHH", elf)
    assert header[0][:7] == b"\x7fELF\x01\x01\x01" and header[2] == 243
    assert header[4] == APP_ADDRESS
    for i in range(header[10]):
        kind, offset, vma, lma, size, mem_size, _, _ = struct.unpack_from(
            "<8I", elf, header[5] + i * header[9]
        )
        if kind == 1 and size:
            assert lma == vma >= len(image) and size == mem_size
            image.extend(b"\xff" * (lma - len(image)))
            image.extend(elf[offset:offset + size])


def set_pcrel_pair(image, address, target):
    first, second = struct.unpack_from("<II", image, address)
    assert first & 0x7f == 0x17
    delta = target - address
    high = (delta + 2048) >> 12
    low = delta - (high << 12)
    struct.pack_into(
        "<II", image, address,
        ((high & 0xfffff) << 12) | (first & 0xfff),
        ((low & 0xfff) << 20) | (second & 0xfffff),
    )


def patch(wch_hex, extension):
    assert hashlib.sha256(wch_hex).hexdigest() == WCH_HEX_SHA256, "Unexpected WCH binary"
    original = decode_hex(wch_hex)
    assert len(original) == APP_ADDRESS
    image = original.copy()
    append_payload(image, extension)
    assert image[APP_ADDRESS:].count(ADVERT) == 1
    advert_address = image.index(ADVERT, APP_ADDRESS)
    set_pcrel_pair(image, ADVERT_ADDRESS_CODE, advert_address)
    assert struct.unpack_from("<H", original, ADVERT_SIZE_CODE)[0] == 0x45b5
    size = len(ADVERT)
    assert 0 < size < 32
    struct.pack_into("<H", image, ADVERT_SIZE_CODE, 0x4581 | (size << 2))
    set_pcrel_pair(image, MAIN_LOOP_CALL, APP_ADDRESS)
    # Free PA8/PA9 for buttons and make vendor debug prints return immediately.
    assert original[DEBUG_UART_SETUP:DEBUG_UART_SETUP + 4] == bytes.fromhex("913a1136")
    image[DEBUG_UART_SETUP:DEBUG_UART_SETUP + 4] = bytes.fromhex("01000100")
    image[DEBUG_PRINTF:DEBUG_PRINTF + 4] = bytes.fromhex("01458280")
    allowed = {
        *range(ADVERT_ADDRESS_CODE, ADVERT_SIZE_CODE + 2),
        *range(MAIN_LOOP_CALL, MAIN_LOOP_CALL + 8),
        *range(DEBUG_UART_SETUP, DEBUG_UART_SETUP + 4),
        *range(DEBUG_PRINTF, DEBUG_PRINTF + 4),
    }
    assert all(a in allowed for a in range(APP_ADDRESS) if image[a] != original[a])
    encoded = encode_hex(image)
    assert decode_hex(encoded) == image
    return encoded, len(image)


if __name__ == "__main__":
    stock, extension, destination = map(Path, sys.argv[1:])
    hex_file, size = patch(stock.read_bytes(), extension.read_bytes())
    destination.write_bytes(hex_file)
    print(f"{size} flash bytes; original clock and BLE init retained")
