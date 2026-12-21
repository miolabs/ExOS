#!/usr/bin/env python3
"""Flash an ExOS firmware image to an Espressif chip, and show its console.

    esp_flash.py <name>.bin --esptool PATH [--chip esp32s3] [--port PORT] [--monitor]

The image goes to the start of the flash, where the chip's ROM looks for what
to load (the place of Espressif's second stage bootloader; ExOS is loaded
directly). Flashing is done by esptool, over the chip's own usb serial port:
esptool restarts the chip into its ROM loader and back with the port's
control lines, so no button is needed (if that fails: hold BOOT, press and
release RESET, release BOOT, and run this again).

With --monitor the console of the firmware is shown afterwards, until
interrupted; what is typed is sent to the board.
"""

import argparse
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uf2_flash	# the serial port monitor


def log(text):
	print("esp_flash: " + text, flush=True)


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("image", help="the image to flash (made by esptool elf2image)")
	parser.add_argument("--esptool", required=True, help="path of esptool")
	parser.add_argument("--chip", default="esp32s3")
	parser.add_argument("--port", help="the board's serial port (default: esptool looks for it)")
	parser.add_argument("--address", default="0x0", help="flash address (default 0x0)")
	parser.add_argument("--monitor", action="store_true", help="show the board's console after flashing")
	args = parser.parse_args()

	if not os.path.isfile(args.image):
		sys.exit("esp_flash: no such file: %s" % args.image)

	command = [args.esptool, "--chip", args.chip]
	if args.port:
		command += ["--port", args.port]
	command += ["--before", "default-reset", "--after", "hard-reset",
		"write-flash", "--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "detect",
		args.address, args.image]
	log("flashing %s" % os.path.basename(args.image))
	result = subprocess.run(command)
	if result.returncode != 0:
		sys.exit("esp_flash: esptool failed (is another program using the port? "
			"if the board does not answer: hold BOOT, press RESET, release BOOT)")

	if args.monitor:
		try:
			uf2_flash.monitor(args)
		except KeyboardInterrupt:
			pass


if __name__ == "__main__":
	main()
