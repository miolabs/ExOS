// console -- exercises the board's console in both directions, forever.
//
// Prints a line with a counter every second (blinking the status led) and
// echoes back what it receives. Unlike blink, its main() never returns, so the
// board does not reset: use it to try a console that takes a while to show up
// on the other side, like the usb serial port of the XIAO nRF52840.
//
// Firmware only (a host process already has its console).

#include <unistd.h>
#include <time.h>
#include <stdio.h>
#include <board.h>

int main(void)
{
	printf("console: starting\n");

	unsigned count = 0;
	unsigned ticks = 0;
	while (1)
	{
		// NOTE: the read returns what there is (after the timeout of the
		// console device, if it has one)
		char text[32];
		size_t length = fread(text, 1, sizeof(text), stdin);
		if (length != 0 && length <= sizeof(text))
		{
			printf("console: got %u byte(s): ", (unsigned)length);
			fwrite(text, 1, length, stdout);
			printf("\n");
		}

		struct timespec ts = { .tv_nsec = 50 * 1000000 };
		nanosleep(&ts, &ts);

		if (++ticks == 10)
			board_led_set(LED_STATUS, false);
		if (ticks >= 20)
		{
			ticks = 0;
			board_led_set(LED_STATUS, true);
			printf("console: tick %u\n", count++);
		}
	}
	return 0;
}
