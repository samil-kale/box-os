#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <errno.h>
#include <sys/stat.h>
#include <dlfcn.h>
#include <string.h>
#include <math.h>

#include <mi_ao.h>

#include <stdint.h>
#include <sys/ioctl.h>

#include "msettings.h"

///////////////////////////////////////

typedef struct Settings {
	int version; // future proofing
	int brightness;
	int unused1;
	int speaker;
	int power_button; // 0:sleep,1:power off, not unused1: MinUI kept the headphones volume there
	int auto_sleep; // 0:30 s,1:60 s,2:off, 0 in the files saved before it
	int unused[2]; // for future use
} Settings;
static Settings DefaultSettings = {
	.version = 1,
	.brightness = 2,
	.speaker = 20,
};
static Settings* settings;

#define SHM_KEY "/SharedSettings"
#define MI_AO_SETMUTE 0x4008690d
static char SettingsPath[256];
static int shm_fd = -1;
static int is_host = 0;
static int shm_size = sizeof(Settings);
static int save_deferred = 0; // 1: the setters leave the card to SaveSettings()

void InitSettings(void) {
	snprintf(SettingsPath, sizeof(SettingsPath), "%s/msettings.bin", getenv("USERDATA_PATH"));
	
	shm_fd = shm_open(SHM_KEY, O_RDWR | O_CREAT | O_EXCL, 0644); // see if it exists
	if (shm_fd==-1 && errno==EEXIST) { // already exists
		shm_fd = shm_open(SHM_KEY, O_RDWR, 0644);
		settings = mmap(NULL, shm_size, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
	}
	else { // host
		is_host = 1;
		// we created it so set initial size and populate
		ftruncate(shm_fd, shm_size);
		settings = mmap(NULL, shm_size, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
		
		int fd = open(SettingsPath, O_RDONLY);
		if (fd>=0) {
			read(fd, settings, shm_size);
			// TODO: use settings->version for future proofing
			close(fd);
		}
		else {
			// load defaults
			memcpy(settings, &DefaultSettings, shm_size);
		}
	}
	MI_AO_Enable(0);
	MI_AO_EnableChn(0,0);
	SetVolume(GetVolume());
	if (GetVolume()==0) SetMute(1);
	else SetMute(0);
	SetBrightness(GetBrightness());
}
void QuitSettings(void) {
	munmap(settings, shm_size);
	if (is_host) shm_unlink(SHM_KEY);
}
void SetSaveDeferred(int deferred) {
	save_deferred = deferred;
}
void SaveSettings(void) {
	// skip the write when the file already holds these settings, eg. InitSettings() applying them again
	Settings saved;
	int fd = open(SettingsPath, O_RDONLY);
	if (fd>=0) {
		int size = read(fd, &saved, shm_size);
		close(fd);
		if (size==shm_size && !memcmp(&saved, settings, shm_size)) return;
	}

	fd = open(SettingsPath, O_CREAT|O_WRONLY, 0644);
	if (fd>=0) {
		write(fd, settings, shm_size);
		fsync(fd); // only this file, sync() would flush the whole card on every volume step
		close(fd);
	}
}

int GetBrightness(void) { // 0-10
	return settings->brightness;
}
void SetBrightness(int value) {
	if (value > 2) {
		SetRawBrightness(pow(value,2));
	} else {
		SetRawBrightness(3+(value*2));
	}
	settings->brightness = value;
	if (!save_deferred) SaveSettings();
}

int GetVolume(void) { // 0-20
	return settings->speaker;
}
void SetVolume(int value) {
	int raw = -60 + value * 3;
	SetRawVolume(raw);
	settings->speaker = value;
	if (!save_deferred) SaveSettings();
}

int GetPowerButton(void) { // 0:sleep,1:power off
	return settings->power_button;
}
void SetPowerButton(int value) {
	settings->power_button = value;
	if (!save_deferred) SaveSettings();
}

int GetAutoSleep(void) { // 0:30 s,1:60 s,2:off
	int value = settings->auto_sleep;
	return value>=0 && value<=2 ? value : 0;
}
void SetAutoSleep(int value) {
	settings->auto_sleep = value;
	if (!save_deferred) SaveSettings();
}

void SetRawBrightness(int val) {
	int fd = open("/sys/class/pwm/pwmchip0/pwm0/duty_cycle", O_WRONLY);
	if (fd>=0) {
		dprintf(fd,"%d",val);
		close(fd);
	}
}
void SetRawVolume(int val) {
	MI_AO_SetVolume(0,val);
}

void SetMute(int mute) {
    int fd = open("/dev/mi_ao", O_RDWR);
    if (fd >= 0) {
        int buf2[] = {0, mute};
        uint64_t buf1[] = {sizeof(buf2), (uintptr_t)buf2};

        ioctl(fd, MI_AO_SETMUTE, buf1);
        close(fd);
    }
}

int GetJack(void) {
	return 0;
}
void SetJack(int value) {
	// buh
}