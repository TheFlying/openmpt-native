"""Takes the largest picture (a PNG) out of a Windows icon: icon.py <icon> <png>"""
import struct
import sys

data = open(sys.argv[1], "rb").read()
count = struct.unpack_from("<H", data, 4)[0]
for i in range(count):
    size, offset = struct.unpack_from("<II", data, 6 + 16 * i + 8)
    picture = data[offset:offset + size]
    if picture.startswith(b"\x89PNG"):
        open(sys.argv[2], "wb").write(picture)
        break
else:
    sys.exit("The icon has no PNG")
