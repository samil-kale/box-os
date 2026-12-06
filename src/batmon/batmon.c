#include <SDL/SDL.h>
#include <SDL/SDL_image.h>

#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <linux/fb.h>
#include <sys/mman.h>
#include <linux/input.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <pthread.h>

static volatile int screen_on = 0;
static volatile unsigned long screen_start;
void screenOn(void) {
	screen_start = SDL_GetTicks();
	if (!screen_on) {
		int fd = open("/sys/class/pwm/pwmchip0/pwm0/duty_cycle", O_WRONLY);
		if (fd>=0) {
			dprintf(fd,"%d",9);
			close(fd);
		}
	}
	screen_on = 1;
}
void screenOff(void) {
	int fd = open("/sys/class/pwm/pwmchip0/pwm0/duty_cycle", O_WRONLY);
	if (fd>=0) {
		dprintf(fd,"%d",0);
		close(fd);
	}
	screen_on = 0;
}

//	mmplus axp223 (adapted from MinUI)
#define	AXPDEV	"/dev/i2c-1"
#define	AXPID	(0x34)

//	AXP223 registers
//		00 .. bit2: battery current direction 0: discharging, 1: charging
#define AXP_PWR_STATUS	0x00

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

static volatile int is_charging = 1;
void checkCharging(void) {
	int status = axp_read(AXP_PWR_STATUS);
	if (status>=0) is_charging = (status & 0x04) > 0;
}
static pthread_t charging_pt;
void* chargingThread(void* arg) {
	while (1) {
		sleep(1);
		checkCharging();
	}
}

static int input_fd;
static pthread_t input_pt;
static volatile int launch = 0;
void* inputThread(void* arg) {
	struct input_event	event;
	while (read(input_fd, &event, sizeof(event))==sizeof(event)) {
		if (event.type!=EV_KEY || event.value>1) continue;
		if (event.type==EV_KEY) screenOn();
		if (event.code==KEY_POWER) launch = 1;
	}	
	return NULL;
}

int main(void) {
	int fb0_fd = open("/dev/fb0", O_RDWR);
	struct fb_var_screeninfo vinfo;
	ioctl(fb0_fd, FBIOGET_VSCREENINFO, &vinfo);
	int map_size = vinfo.xres * vinfo.yres * (vinfo.bits_per_pixel / 8); // 640x480x4
	char* fb0_map = (char*)mmap(0, map_size, PROT_READ | PROT_WRITE, MAP_SHARED, fb0_fd, 0);

	memset(fb0_map, 0, map_size); // clear screen

	char charging_path[128];
	snprintf(charging_path, sizeof(charging_path), "%s/charging.png", getenv("RES_PATH"));
	SDL_Surface* img = IMG_Load(charging_path); // 24-bit opaque png

	uint8_t* dst = (uint8_t*)fb0_map; // rgba
	uint8_t* src = (uint8_t*)img->pixels; // bgr
	src += ((img->h * img->w) - 1) * 3;
	for (int y=0; y<img->h; y++) {
		for (int x=0; x<img->w; x++) {
			*(dst+0) = *(src+2); // r
			*(dst+1) = *(src+1); // g
			*(dst+2) = *(src+0); // b
			*(dst+3) = 0xf; // alpha
			dst += 4;
			src -= 3;
		}
	}
	SDL_FreeSurface(img);

	screenOn();

	input_fd = open("/dev/input/event0", O_RDONLY);
	pthread_create(&input_pt, NULL, &inputThread, NULL);

	pthread_create(&charging_pt, NULL, &chargingThread, NULL);

	while (!launch && is_charging) {
		unsigned long t = SDL_GetTicks()-screen_start;
		if (screen_on) {
			if (t>=10000) screenOff(); // Dim screen after 10 sec
		}
		else if (t>=30000) break; // Shutdown after 30 sec (MMP can charge while off)
		usleep(100000); // don't keep the cpu busy while charging
	}

	memset(fb0_map, 0, map_size); // clear screen

	close(input_fd);

	pthread_cancel(input_pt);
	pthread_join(input_pt, NULL);

	pthread_cancel(charging_pt);
	pthread_join(charging_pt, NULL);

	munmap(fb0_map, map_size);
	close(fb0_fd);

	if (!launch) {
		system("shutdown");
		while (1) pause();
	}

    return EXIT_SUCCESS;
}
