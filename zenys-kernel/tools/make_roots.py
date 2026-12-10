#!/usr/bin/env python3
"""Коренните сертификати (PEM) -> двоичен файл за ядрото: [дължина 4 байта LE][DER]..."""
import base64, struct, sys
out, srcs = sys.argv[1], sys.argv[2:]
data, n = b"", 0
for src in srcs:
    cur = None
    for line in open(src, encoding="ascii", errors="ignore"):
        line = line.strip()
        if line == "-----BEGIN CERTIFICATE-----": cur = []
        elif line == "-----END CERTIFICATE-----" and cur is not None:
            der = base64.b64decode("".join(cur))
            data += struct.pack("<I", len(der)) + der; n += 1; cur = None
        elif cur is not None: cur.append(line)
open(out, "wb").write(data)
print(f"{n} root certificates, {len(data)} bytes -> {out}")
