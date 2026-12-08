// miyoomini/keymon.c

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <time.h>
#include <linux/input.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>

#include <msettings.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <pthread.h>

//	Button Defines
#define	BUTTON_MENU		KEY_ESC
#define	BUTTON_POWER	KEY_POWER
#define BUTTON_VOLUP	KEY_VOLUMEUP
#define BUTTON_VOLDOWN	KEY_VOLUMEDOWN

#define VOLMAX		20
#define BRIMAX		10

#define SAVE_DELAY	500 // ms after the last volume or brightness step, the settings are written to the card once

//	for ev.value
#define RELEASED	0
#define PRESSED		1
#define REPEAT		2

//	for DEBUG
//#define	DEBUG
#ifdef	DEBUG
#define ERROR(str)	fprintf(stderr,str"\n"); quit(EXIT_FAILURE)
#else
#define ERROR(str)	quit(EXIT_FAILURE)
#endif

//	Global Variables
static int is_charging = 0;
static int eased_charge = 0;
static struct input_event	ev;
static int input_fd = 0;
static pthread_t adc_pt;

int exists(const char* path) {
	return access(path, F_OK)==0;
}
void touch(const char* path) {
	close(open(path, O_RDWR|O_CREAT, 0777));
}

void quit(int exitcode) {
	pthread_cancel(adc_pt);
	pthread_join(adc_pt, NULL);
	QuitSettings();

	if (input_fd > 0) close(input_fd);
	exit(exitcode);
}

static void putInt(const char* path, int i) {
	int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0666);
	if (fd<0) return;

	char buffer[16];
	int len = snprintf(buffer, sizeof(buffer), "%d", i);
	if (len>0) write(fd, buffer, len);
	close(fd);
}

//	mmplus axp223 (adapted from MinUI)
#define	AXPDEV	"/dev/i2c-1"
#define	AXPID	(0x34)

//	AXP223 registers
//		00 .. bit2: battery current direction 0: discharging, 1: charging
//		78 .. battery voltage bit11-4, 79 .. bit3-0 (1.1mV per LSB)
//		B9 .. bit7: fuel gauge result valid, bit6-0: battery percentage
#define AXP_PWR_STATUS	0x00
#define AXP_BATT_V_H	0x78
#define AXP_BATT_V_L	0x79
#define AXP_FG_RES		0xB9

static int axp_read(unsigned char address) {
	struct i2c_msg msg[2];
	struct i2c_rdwr_ioctl_data packets;
	unsigned char val;
	int ret;
	int fd = open(AXPDEV, O_RDWR);
	if (fd<0) return -1;
	ioctl(fd, I2C_TIMEOUT, 5);
	ioctl(fd, I2C_RETRIES, 1);

	msg[0].addr = AXPID;
	msg[0].flags = 0;
	msg[0].len = 1;
	msg[0].buf = &address;
	msg[1].addr = AXPID;
	msg[1].flags = I2C_M_RD;
	msg[1].len = 1;
	msg[1].buf = &val;

	packets.nmsgs = 2;
	packets.msgs = &msg[0];
	ret = ioctl(fd, I2C_RDWR, &packets);

	close(fd);
	if (ret<0) return -1;
	return val;
}

//	li-ion discharge curve (from OnionOS batmon)
static const struct {
	int voltage; // mV
	int percentage;
} voltage_curve[] = {
	{4200,100}, {4130,95}, {4060,90}, {4020,85}, {3990,80}, {3950,75}, {3920,70},
	{3880, 65}, {3850,60}, {3810,55}, {3780,50}, {3740,45}, {3710,40}, {3670,35},
	{3640, 30}, {3560,25}, {3490,20}, {3420,15}, {3300,10}, {3140, 5}, {3000, 0},
};

static int voltageToPercentage(int voltage) {
	int count = sizeof(voltage_curve) / sizeof(voltage_curve[0]);
	if (voltage>=voltage_curve[0].voltage) return 100;
	for (int i=1; i<count; i++) {
		if (voltage>voltage_curve[i].voltage) {
			// interpolate between curve points i and i-1
			int dv = voltage_curve[i-1].voltage - voltage_curve[i].voltage;
			int dp = voltage_curve[i-1].percentage - voltage_curve[i].percentage;
			return voltage_curve[i].percentage + (voltage - voltage_curve[i].voltage) * dp / dv;
		}
	}
	return 0;
}

//	returns the battery percentage (0-100) or -1 if the AXP could not be read
static int getCharge(void) {
	int fg_res = axp_read(AXP_FG_RES);
	if (fg_res<0) return -1;

	// use the fuel gauge only when it flags its result as valid (like linux axp20x_battery)
	if (fg_res & 0x80) {
		int percentage = fg_res & 0x7F;
		return percentage>100 ? 100 : percentage;
	}

	// otherwise estimate the percentage from the battery voltage
	int high = axp_read(AXP_BATT_V_H);
	int low = axp_read(AXP_BATT_V_L);
	if (high<0 || low<0) return -1;
	int voltage = ((high << 4) | (low & 0x0F)) * 11 / 10; // mV
	if (voltage==0) return -1; // no voltage reading
	return voltageToPercentage(voltage);
}

void checkAXP() {
	int status = axp_read(AXP_PWR_STATUS);
	if (status<0) return;

	int was_charging = is_charging;
	is_charging = (status & 0x04) > 0;
	if (exists("/tmp/charging")) {
		if (!is_charging) unlink("/tmp/charging");
	} else if (is_charging) {
		touch("/tmp/charging");
	}

	int current_charge = getCharge();
	if (current_charge<0) return;

	// ease towards the current charge to smooth out jumps (like MinUI)
	static int first_run = 1;
	if (first_run || (was_charging && !is_charging)) {
		first_run = 0;
		eased_charge = current_charge;
	}
	else if (eased_charge<current_charge) {
		eased_charge += 1;
	}
	else if (eased_charge>current_charge) {
		eased_charge -= 1;
	}

	static int written_charge = -1;
	if (eased_charge!=written_charge) {
		putInt("/tmp/battery", eased_charge);
		written_charge = eased_charge;
	}
}

static uint64_t getMilliseconds(void) {
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void* runAXP(void *arg) {
	while(1) {
		sleep(1);
		checkAXP();
	}
	return 0;
}

int main (int argc, char *argv[]) {
	checkAXP();
	pthread_create(&adc_pt, NULL, &runAXP, NULL);

	// Set Initial Volume / Brightness
	InitSettings();
	SetSaveDeferred(1); // a held key steps many times, the card is written once it rests

	input_fd = open("/dev/input/event0", O_RDONLY);
	if (input_fd < 0) ERROR("Failed to open /dev/input/event0");

	// Main Loop
	register uint32_t val;
	register uint32_t menu_pressed = 0;
	register uint32_t power_pressed = 0;
	uint32_t repeat_vol = 0;
	uint64_t save_at = 0; // when to write the settings, 0 when they are written
	struct pollfd input = { .fd = input_fd, .events = POLLIN };
	while (1) {
		int timeout = -1;
		if (save_at) {
			uint64_t now = getMilliseconds();
			timeout = save_at>now ? save_at-now : 0;
		}
		int ready = poll(&input, 1, timeout);
		if (ready<0 && errno==EINTR) continue;
		if (ready<0) break;
		if (ready==0) { // the keys rested
			SaveSettings();
			save_at = 0;
			continue;
		}
		if (read(input_fd, &ev, sizeof(ev)) != sizeof(ev)) break;

		val = ev.value;
		if (( ev.type != EV_KEY ) || ( val > REPEAT )) continue;
		int volume = GetVolume();
		int brightness = GetBrightness();
		switch (ev.code) {
		case BUTTON_MENU:
			if ( val != REPEAT ) menu_pressed = val;
			break;
		case BUTTON_POWER:
			if ( val != REPEAT ) power_pressed = val;
			break;
		case BUTTON_VOLUP:
			if ( val == REPEAT ) {
				// Adjust repeat speed to 1/2
				val = repeat_vol;
				repeat_vol ^= PRESSED;
			} else {
				repeat_vol = 0;
			}
			if ( val == PRESSED ) {
				if (menu_pressed > 0) {
					val = GetBrightness();
					if (val<BRIMAX) SetBrightness(++val);
				} else {
					val = GetVolume();
					if (val<VOLMAX) SetVolume(++val);
					if (val>0) SetMute(0);
				}
			}
			break;
		case BUTTON_VOLDOWN:
			if ( val == REPEAT ) {
				// Adjust repeat speed to 1/2
				val = repeat_vol;
				repeat_vol ^= PRESSED;
			} else {
				repeat_vol = 0;
			}
			if ( val == PRESSED ) {
				if (menu_pressed > 0) {
					val = GetBrightness();
					if (val>0) SetBrightness(--val);
				} else {
					val = GetVolume();
					if (val>0) SetVolume(--val);
					if (val==0) SetMute(1);
				}
			}
			break;
		default:
			break;
		}
		if (GetVolume()!=volume || GetBrightness()!=brightness) save_at = getMilliseconds() + SAVE_DELAY;

		if (menu_pressed && power_pressed) {
			menu_pressed = power_pressed = 0;
			if (save_at) SaveSettings();
			while(1) {
				execlp("shutdown", "shutdown", NULL);
				pause(); // we will never reach here when execlp is successful
			}
			//system("shutdown");
			//while (1) pause();
		}
	}
	ERROR("Failed to read input event");
}
