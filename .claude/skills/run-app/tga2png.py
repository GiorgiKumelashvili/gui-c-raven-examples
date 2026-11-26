"""Converts the TGA screenshot of APP_SHOT (32-bit, uncompressed, top-left origin) to PNG.

usage: python tga2png.py SHOT.tga
writes [ai_gen_ed]-SHOT.png next to it and prints its path. Standard library only.
"""
import os
import struct
import sys
import zlib


def tga_to_png(source):
    data = open(source, "rb").read()
    id_length, _, image_type = data[0], data[1], data[2]
    width, height, depth, descriptor = struct.unpack("<HHBB", data[12:18])
    if image_type != 2 or depth != 32:
        sys.exit(f"{source}: only uncompressed 32-bit TGA is supported (type {image_type}, {depth} bits)")
    pixels = data[18 + id_length:]
    top_down = bool(descriptor & 0x20)
    rows = []
    for y in range(height):
        row_index = y if top_down else height - 1 - y
        row = pixels[row_index * width * 4:(row_index + 1) * width * 4]
        rgba = bytearray(len(row))
        rgba[0::4], rgba[1::4], rgba[2::4], rgba[3::4] = row[2::4], row[1::4], row[0::4], row[3::4]
        rows.append(b"\x00" + bytes(rgba))

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 6))
    png += chunk(b"IEND", b"")
    folder, name = os.path.split(source)
    target = os.path.join(folder, "[ai_gen_ed]-" + os.path.splitext(name)[0] + ".png")
    open(target, "wb").write(png)
    return target


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    print(tga_to_png(sys.argv[1]))
