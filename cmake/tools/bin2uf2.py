#!/usr/bin/env python3
"""Convert a raw binary image to UF2 (https://github.com/microsoft/uf2).

    bin2uf2.py --base 0x27000 --family 0xADA52840 firmware.bin firmware.uf2
"""

import argparse
import struct

UF2_MAGIC_START0 = 0x0A324655	# "UF2\n"
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID = 0x00002000
PAYLOAD = 256


def convert(data, base, family):
	blocks = (len(data) + PAYLOAD - 1) // PAYLOAD
	out = bytearray()
	for index in range(blocks):
		chunk = data[index * PAYLOAD:(index + 1) * PAYLOAD]
		header = struct.pack("<8I",
			UF2_MAGIC_START0, UF2_MAGIC_START1, UF2_FLAG_FAMILY_ID,
			base + index * PAYLOAD, PAYLOAD, index, blocks, family)
		block = header + chunk.ljust(476, b"\x00") + struct.pack("<I", UF2_MAGIC_END)
		assert len(block) == 512
		out += block
	return bytes(out)


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("--base", type=lambda v: int(v, 0), required=True,
		help="flash address of the first byte of the image")
	parser.add_argument("--family", type=lambda v: int(v, 0), required=True,
		help="UF2 family id of the target bootloader")
	parser.add_argument("input")
	parser.add_argument("output")
	args = parser.parse_args()

	with open(args.input, "rb") as f:
		data = f.read()
	if not data:
		parser.error("%s is empty" % args.input)

	with open(args.output, "wb") as f:
		f.write(convert(data, args.base, args.family))


if __name__ == "__main__":
	main()
