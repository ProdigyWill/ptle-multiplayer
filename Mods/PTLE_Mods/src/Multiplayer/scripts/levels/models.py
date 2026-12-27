"""Lists the game's models by name : what a level file's "model" lines can use.

    python -I models.py "C:/Program Files (x86)/Aspyr/PITFALL The Lost Expedition/Game/data" platform

Prints the CRC and name of every model whose name has the word in it (all without one).
Only reads the files. How a new one looks and its size : put it in a level and run the test
cat-<name> (README.md), then add it to catalogue.txt.
"""
import os
import struct
import sys

MODELS_TABLE = 0x14E4   # In index.ind : a count, the sorted CRCs, then (offset, size) pairs into models.arc.


def main():
    data = sys.argv[1]
    word = sys.argv[2].lower() if len(sys.argv) > 2 else ""
    index = open(os.path.join(data, "index.ind"), "rb").read()
    count = struct.unpack_from("<I", index, MODELS_TABLE)[0]
    crcs = struct.unpack_from("<%dI" % count, index, MODELS_TABLE + 4)
    places = struct.unpack_from("<%dI" % (2 * count), index, MODELS_TABLE + 4 + 4 * count)
    found = []
    with open(os.path.join(data, "models.arc"), "rb") as models:
        for i, crc in enumerate(crcs):
            models.seek(places[2 * i] + 10)
            name = models.read(64).split(b"\0")[0].decode("latin-1")
            if word in name.lower():
                found.append((name.lower(), "%08X  %s" % (crc, name)))
    print("\n".join(line for _, line in sorted(found)))


if __name__ == "__main__":
    main()
