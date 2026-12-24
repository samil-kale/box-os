#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <signal.h>
#include <SDL/SDL.h>

#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#include "common.h"
#include <msettings.h>

static int can_poweroff = 1;
void disablePoweroff(void) {
	can_poweroff = 0;
}

void waitForWake(void) {
	SDL_Event event;
	int wake = 0;
	unsigned long sleep_ticks = SDL_GetTicks();
	while (!wake) {
		while (SDL_PollEvent(&event)) {
			if (event.type==SDL_KEYUP) {
				SDLKey key = event.key.keysym.sym;
				if (key==MINUI_POWER) {
					wake = 1;
					break;
				}
			}
		}
		SDL_Delay(200);
		if (can_poweroff && SDL_GetTicks()-sleep_ticks>=120000) { // increased to two minutes
			if (isCharging_rt()) sleep_ticks += 60000; // check again in a minute
			else powerOff(exists(kAutoResumePath));
		}
	}
	return;
}

static void signalProcess(char* name, int sig) { // like killall -s
	DIR* proc = opendir("/proc");
	if (!proc) return;
	struct dirent* entry;
	while ((entry=readdir(proc))) {
		int pid = atoi(entry->d_name);
		if (pid<=0) continue;
		
		char comm_path[64];
		snprintf(comm_path, sizeof(comm_path), "/proc/%i/comm", pid);
		char comm[32] = "";
		getFile(comm_path, comm, sizeof(comm));
		trimTrailingNewlines(comm);
		if (exactMatch(comm, name)) kill(pid, sig);
	}
	closedir(proc);
}
void fauxSleep(void) {
	GFX_clear();
	Input_reset();
	
	enterSleep();
	signalProcess("keymon", SIGSTOP);
	waitForWake();
	signalProcess("keymon", SIGCONT);
	exitSleep();
}

int isCharging(void) {
	return exists("/tmp/charging");
}

#define kBatteryEmpty 5 // percent
int isBatteryEmpty(void) { // time to quicksave and power off before the battery runs out, keymon writes its charge
	return !isCharging() && exists("/tmp/battery") && getInt("/tmp/battery")<=kBatteryEmpty;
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

int isCharging_rt(void) {
	int status = axp_read(AXP_PWR_STATUS);
	if (status<0) return 0;

	int is_charging = (status & 0x04) > 0;
	if (exists("/tmp/charging")) {
		if (!is_charging) unlink("/tmp/charging");
	} else if (is_charging) {
		touch("/tmp/charging");
	}
	return is_charging;
}

#define GOVERNOR_PATH "/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor"
static char governor[128];

void enterSleep(void) {
	//SetRawVolume(-60);
	SetMute(1);
	// SetRawBrightness(0);
	putInt("/sys/class/gpio/export", 4);
	putFile("/sys/class/gpio/gpio4/direction", "out");
	putInt("/sys/class/gpio/gpio4/value", 0);
	
	// save current governor (either ondemand or performance)
	getFile(GOVERNOR_PATH, governor, 128);
	trimTrailingNewlines(governor);

	putFile(GOVERNOR_PATH, "powersave");
	sync();
}
void exitSleep(void) {
	putInt("/sys/class/gpio/gpio4/value", 1);
	putInt("/sys/class/gpio/unexport", 4);
	putInt("/sys/class/pwm/pwmchip0/export", 0);
	putInt("/sys/class/pwm/pwmchip0/pwm0/enable",0);
	putInt("/sys/class/pwm/pwmchip0/pwm0/enable",1);
	// SetBrightness(GetBrightness());
	SetMute(0);
	SetVolume(GetVolume());
	
	// restore previous governor
	putFile(GOVERNOR_PATH, governor);
}

static int isFtpClientConnected(void) { // its connection to port 21 stays open during the transfers
	FILE* file = fopen("/proc/net/tcp", "r");
	if (!file) return 0;

	char line[256];
	int connected = 0;
	fgets(line, sizeof(line), file); // header
	while (!connected && fgets(line, sizeof(line), file)) {
		unsigned int port, state;
		if (sscanf(line, "%*d: %*x:%x %*x:%*x %x", &port, &state)==2 && port==21 && state==0x01) connected = 1; // 0x01: established
	}
	fclose(file);
	return connected;
}
int preventAutosleep(void) {
	return isCharging() || isFtpClientConnected();
}
int getAutosleepDelay(void) { // in ms, 0:never
	static int delays[] = {30000, 60000, 0}; // as GetAutoSleep() counts them
	return delays[GetAutoSleep()];
}

void powerOff(int quicksaved) { // quicksaved:the game just wrote its quicksave
	if (can_poweroff) {
		putenv("SDL_FBCON_DONT_CLEAR=1");
		char* msg;
		if (isBatteryEmpty()) msg = quicksaved ? "Battery low,\nquicksave created,\npowering off" : "Battery low,\npowering off";
		else msg = quicksaved ? "Quicksave created,\npowering off" : "Powering off";
		SDL_Surface* screen = SDL_GetVideoSurface();
		SDL_FillRect(screen, NULL, 0);
		GFX_blitBodyCopy(screen, msg, 0,0,Screen.width,Screen.height);
		SDL_Flip(screen);
		SDL_Quit();
		unlink("/tmp/miniui_exec");
		sync();
		sleep(1);
		exit(0);
		//while(1) {
		//	execlp("shutdown", "shutdown", NULL);
		//	pause(); // we will never reach here when execlp is successful
		//}
		//system("shutdown");
		//while (1) pause();
	}
}

int lastWifiState = 0;
int isWifiOn(void) {
	char full_path[256];
	snprintf(full_path, sizeof(full_path), "%s/%s", Paths.userdataDir, ".wifi/wifi_on.txt");
	return exists(full_path);
}

int isWifiConnected(void) { // wlan0 has an address
	char ip[INET_ADDRSTRLEN];
	getWifiIp(ip, sizeof(ip));
	return ip[0]!='\0';
}
void getWifiIp(char* ip, int ip_size) { // the address of wlan0, empty without
	struct ifreq ifr = {0};
	ip[0] = '\0';
	int fd = socket(AF_INET, SOCK_DGRAM, 0);
	if (fd<0) return;
	ifr.ifr_addr.sa_family = AF_INET;
	strncpy(ifr.ifr_name, "wlan0", IFNAMSIZ - 1);
	if (ioctl(fd, SIOCGIFADDR, &ifr)==0) inet_ntop(AF_INET, &((struct sockaddr_in*)&ifr.ifr_addr)->sin_addr, ip, ip_size);
	close(fd);
}

int getWifiState(void) {
	if (!isWifiOn()) lastWifiState=0;
	else if (!isWifiConnected()) lastWifiState=1;
	else lastWifiState=2;
	return lastWifiState;
}
