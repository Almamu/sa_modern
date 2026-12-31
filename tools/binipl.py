#!/usr/bin/env python3
"""A binary IPL (the streamed `*_stream<n>.ipl` entries of models/gta3.img and gta_int.img) as text, and back.

usage: binipl.py dump FILE          the records as text on stdout (a text IPL is printed as it is)
       binipl.py decode FILE OUT    the same, into OUT
       binipl.py encode TEXT OUT    a decoded text back into the binary entry

sa_data_files keeps the archive entries a fix changes as the archive has them, binary. This is its review tool, not a
build step: `git config diff.binipl.textconv "python3 <sa_modern>/tools/binipl.py dump"` in sa_data_files (whose
.gitattributes names the driver for *.ipl) makes `git diff` and `git log -p` show the records, and `data-files.py
--diff` uses it too. `decode`, an edit and `encode` are one way to make a fix: every binary IPL of PC 1.0 comes back
byte for byte.

The format, as CIplStore::LoadIpl reads it (CFileLoader::LoadObjectInstance, LoadCarGenerator): "bnry", then 18
int32s (the inst count at 0, the cars count at 4, the inst records' offset at 6, the cars records' at 14; the others
are zero in every PC 1.0 file), the inst records (40 bytes: x, y, z, the rotation's quaternion x, y, z, w, the model
id, the interior with its flags, the LOD's index), then the car generators (48 bytes: x, y, z, the heading in
radians, the model id, two colours, the flags, the alarm and door-lock chances, the minimum and maximum delays), and
zeros to the end of the entry's last 2048-byte sector. Floats are written as the shortest decimal that reads back as
the same float32.
"""
import struct
import sys

HEADER = 76
INST = struct.Struct("<7f3i")
CARS = struct.Struct("<4f8i")
SECTOR = 2048


class BinIplError(Exception):
    pass


def f32(value):
    """the shortest text that reads back as this float32"""
    for digits in range(6, 10):
        text = "%.*g" % (digits, value)
        if struct.unpack("<f", struct.pack("<f", float(text)))[0] == value:
            return text
    return repr(value)


def is_binary(data):
    return data[:4] == b"bnry"


def decode(data):
    if not is_binary(data):
        raise BinIplError("not a binary IPL (no \"bnry\")")
    header = struct.unpack_from("<18i", data, 4)
    insts, cars, inst_at, cars_at = header[0], header[4], header[6], header[14]
    if any(v for i, v in enumerate(header) if i not in (0, 4, 6, 14)) or inst_at != HEADER or \
            cars_at != (HEADER + INST.size * insts if cars else 0):
        raise BinIplError(f"a header this tool doesn't know: {header}")
    lines = ["# binary IPL (tools/binipl.py): one record a line, the game's order",
             "# inst: x, y, z, rotation x, y, z, w, model id, interior (with flags), lod index", "inst"]
    for i in range(insts):
        r = INST.unpack_from(data, inst_at + INST.size * i)
        lines.append(", ".join([f32(v) for v in r[:7]] + [str(v) for v in r[7:]]))
    lines += ["end", "# cars: x, y, z, heading (radians), model id, colour 1, colour 2, flags, alarm, door lock, "
              "min delay, max delay", "cars"]
    for i in range(cars):
        r = CARS.unpack_from(data, cars_at + CARS.size * i)
        lines.append(", ".join([f32(v) for v in r[:4]] + [str(v) for v in r[4:]]))
    lines.append("end")
    end = (cars_at + CARS.size * cars) if cars else HEADER + INST.size * insts
    if any(data[end:]):
        raise BinIplError("bytes past the records that aren't zero")
    lines.append(f"size {len(data)}")
    return "\r\n".join(lines) + "\r\n"


def encode(text):
    insts, cars, section, size = [], [], None, None
    for number, line in enumerate(text.splitlines(), 1):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        if line in ("inst", "cars"):
            section = line
        elif line == "end":
            section = None
        elif line.startswith("size "):
            size = int(line[5:])
        elif section:
            fields = [f.strip() for f in line.split(",")]
            record = INST if section == "inst" else CARS
            floats = 7 if section == "inst" else 4
            if len(fields) != (10 if section == "inst" else 12):
                raise BinIplError(f"line {number}: {len(fields)} values, not {10 if section == 'inst' else 12}")
            try:
                packed = record.pack(*map(float, fields[:floats]), *map(int, fields[floats:]))
            except (ValueError, struct.error) as e:
                raise BinIplError(f"line {number}: {e}")
            (insts if section == "inst" else cars).append(packed)
        else:
            raise BinIplError(f"line {number}: outside inst and cars")
    header = [0] * 18
    header[0], header[4], header[6] = len(insts), len(cars), HEADER
    header[14] = HEADER + INST.size * len(insts) if cars else 0
    data = b"bnry" + struct.pack("<18i", *header) + b"".join(insts) + b"".join(cars)
    size = size or -(-len(data) // SECTOR) * SECTOR
    if size < len(data):
        raise BinIplError(f"size {size} is smaller than the records ({len(data)} bytes)")
    return data + b"\0" * (size - len(data))


def dump_text(data):
    """a binary IPL's records, or a text IPL as it is"""
    return decode(data) if is_binary(data) else data.decode("latin-1")


def main(argv):
    if len(argv) == 3 and argv[1] == "dump":
        sys.stdout.write(dump_text(open(argv[2], "rb").read()))
    elif len(argv) == 4 and argv[1] == "decode":
        open(argv[3], "w", newline="").write(decode(open(argv[2], "rb").read()))
    elif len(argv) == 4 and argv[1] == "encode":
        open(argv[3], "wb").write(encode(open(argv[2], newline="").read()))
    else:
        sys.exit(__doc__.split("\n\n")[1])
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except BinIplError as e:
        sys.exit(f"binipl.py: {e}")
