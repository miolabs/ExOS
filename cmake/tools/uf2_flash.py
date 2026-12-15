#!/usr/bin/env python3
"""Flash a .uf2 to a board with a UF2 bootloader, and optionally show its console.

    uf2_flash.py firmware.uf2 [--monitor]
    uf2_flash.py --find <dir> --name blink [--monitor]

Steps:
 1. If no UF2 bootloader drive is mounted, ask the running firmware for it: open
    its usb serial port at 1200 baud and close it (the "1200 baud touch" of
    Arduino / Adafruit boards, which the ExOS usb console implements).
 2. Wait for the drive (any volume with an INFO_UF2.TXT) and copy the file.
 3. With --monitor, wait for the board's serial port and relay it to stdout
    (and stdin to the board) until interrupted.

If the firmware on the board has no usb console, or has crashed, step 1 cannot
work: double tap the reset button instead; the tool keeps waiting for the drive.

Only the standard library is used (no pyserial). macOS and Linux.
"""

import argparse
import errno
import fcntl
import glob
import os
import select
import shutil
import sys
import termios
import time

PORT_PATTERNS = ["/dev/cu.usbmodem*", "/dev/ttyACM*"]
DRIVE_PATTERNS = ["/Volumes/*/INFO_UF2.TXT", "/media/*/*/INFO_UF2.TXT", "/run/media/*/*/INFO_UF2.TXT"]


def log(text):
	print("uf2_flash: " + text, flush=True)


def find_ports():
	ports = []
	for pattern in PORT_PATTERNS:
		ports += glob.glob(pattern)
	return sorted(ports)


def find_drives():
	drives = []
	for pattern in DRIVE_PATTERNS:
		drives += [os.path.dirname(info) for info in glob.glob(pattern)]
	return sorted(drives)


_parent = os.getppid()


def check_parent():
	# Started by an IDE (through cmake/tools/spawn_wait): its stop button kills
	# the parent without telling us, so quit when the parent changes
	if os.getppid() != _parent:
		sys.exit(0)


def wait_for(find, timeout):
	deadline = time.monotonic() + timeout
	while True:
		check_parent()
		found = find()
		if found:
			return found
		if time.monotonic() >= deadline:
			return []
		time.sleep(0.2)


def open_port(port, baudrate):
	fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
	# NOTE: exclusive, so that a second run finds the port busy instead of
	# sharing it: the firmware only reboots when the port is closed by
	# everyone (DTR off), and two readers would split the console between them
	fcntl.ioctl(fd, termios.TIOCEXCL)
	attr = termios.tcgetattr(fd)
	attr[0] = 0								# iflag: raw
	attr[1] = 0								# oflag: raw
	attr[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
	attr[3] = 0								# lflag: raw
	attr[4] = attr[5] = baudrate
	attr[6][termios.VMIN] = 0
	attr[6][termios.VTIME] = 0
	termios.tcsetattr(fd, termios.TCSANOW, attr)
	return fd


def touch_1200(port):
	log("asking %s for the bootloader (1200 baud touch)" % port)
	try:
		fd = open_port(port, termios.B1200)
		time.sleep(0.1)
		os.close(fd)
	except OSError as error:
		if error.errno == errno.EBUSY:
			sys.exit("uf2_flash: %s is in use: stop the program that has it open "
				"(another -run / monitor, a terminal program) and try again" % port)
		# NOTE: the board may reset before the close completes
		log("  (%s)" % error)


def pick_newest(directory, name):
	found = glob.glob(os.path.join(directory, "**", name + ".uf2"), recursive=True)
	if not found:
		sys.exit("uf2_flash: no %s.uf2 under %s (build the firmware first)" % (name, directory))
	return max(found, key=os.path.getmtime)


def flash(uf2, args):
	drives = [args.volume] if args.volume else find_drives()
	if not drives and not args.no_touch:
		ports = [args.port] if args.port else find_ports()
		if len(ports) == 1:
			touch_1200(ports[0])
		elif len(ports) > 1:
			log("several serial ports (%s): choose the board's with --port" % ", ".join(ports))
		else:
			log("no usb serial port found to ask for the bootloader")

	if not drives:
		log("waiting for the UF2 bootloader drive (double tap the reset button if it does not show up)")
		drives = wait_for(find_drives, args.timeout)
	if not drives:
		sys.exit("uf2_flash: no UF2 bootloader drive found")
	if len(drives) > 1:
		sys.exit("uf2_flash: several UF2 drives (%s): choose one with --volume" % ", ".join(drives))

	drive = drives[0]
	log("copying %s to %s" % (os.path.basename(uf2), drive))
	for attempt in range(3):
		try:
			shutil.copyfile(uf2, os.path.join(drive, os.path.basename(uf2)))
			break
		except OSError as error:
			# The bootloader restarts into the firmware as soon as the last block
			# is written, which can fail the end of the copy on a drive that is gone
			if not os.path.exists(os.path.join(drive, "INFO_UF2.TXT")):
				break
			# NOTE: a drive that has just been mounted sometimes fails the
			# first write with an i/o error
			if attempt == 2:
				sys.exit("uf2_flash: copy failed: %s" % error)
			log("copy failed (%s), trying again" % error)
			time.sleep(1.0)
	log("done, the board restarts into the new firmware")


def monitor(args):
	log("waiting for the board's serial port (stop to quit)")
	stdin_fd = sys.stdin.fileno() if not sys.stdin.closed else None
	while True:
		check_parent()
		ports = [args.port] if args.port and os.path.exists(args.port) else find_ports()
		if not ports:
			time.sleep(0.2)
			continue
		port = ports[0]
		try:
			fd = open_port(port, termios.B115200)
		except OSError:
			time.sleep(0.2)
			continue
		log("--- %s ---" % port)
		try:
			while True:
				watch = [fd] if stdin_fd is None else [fd, stdin_fd]
				readable, _, _ = select.select(watch, [], [], 1.0)
				check_parent()
				if fd in readable:
					data = os.read(fd, 4096)
					if not data:
						break	# port is gone
					sys.stdout.buffer.write(data)
					sys.stdout.buffer.flush()
				if stdin_fd is not None and stdin_fd in readable:
					data = os.read(stdin_fd, 256)
					if data:
						os.write(fd, data)
					else:
						stdin_fd = None	# end of input; keep showing output
				if not os.path.exists(port):
					break
		except OSError:
			pass
		finally:
			try:
				os.close(fd)
			except OSError:
				pass
		# NOTE: a firmware whose main() returns resets the board; wait for it
		log("--- port closed, waiting for it to come back ---")
		time.sleep(0.3)


def main():
	parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
	parser.add_argument("uf2", nargs="?", help="the file to flash")
	parser.add_argument("--find", metavar="DIR", help="flash the newest <name>.uf2 found under DIR")
	parser.add_argument("--name", help="with --find: the firmware's name")
	parser.add_argument("--port", help="the board's serial port (default: the only /dev/cu.usbmodem* or /dev/ttyACM*)")
	parser.add_argument("--volume", help="mount point of the UF2 bootloader drive (default: auto-detected)")
	parser.add_argument("--no-touch", action="store_true", help="do not ask the firmware for the bootloader")
	parser.add_argument("--timeout", type=float, default=30, help="seconds to wait for the drive (default 30)")
	parser.add_argument("--monitor", action="store_true", help="show the board's console after flashing")
	args = parser.parse_args()

	if args.find:
		if not args.name:
			parser.error("--find needs --name")
		uf2 = pick_newest(args.find, args.name)
	elif args.uf2:
		uf2 = args.uf2
	else:
		parser.error("nothing to flash: give a .uf2 file, or --find and --name")
	if not os.path.isfile(uf2):
		sys.exit("uf2_flash: %s not found" % uf2)

	try:
		flash(uf2, args)
		if args.monitor:
			monitor(args)
	except KeyboardInterrupt:
		pass


if __name__ == "__main__":
	main()
