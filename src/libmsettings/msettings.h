#ifndef msettings_h__
#define msettings_h__

void InitSettings(void);
void QuitSettings(void);

void SaveSettings(void); // writes them to the card, unless it holds them already
void SetSaveDeferred(int deferred); // 1: the setters leave the card to SaveSettings()

int GetBrightness(void);
int GetVolume(void);

void SetRawBrightness(int value); // 0-100
void SetRawVolume(int value); // -60-0
void SetMute(int mute); // 0-1

void SetBrightness(int value); // 0-10
void SetVolume(int value); // 0-20

int GetPowerButton(void);
void SetPowerButton(int value); // 0:sleep,1:power off

int GetAutoSleep(void);
void SetAutoSleep(int value); // 0:30 s,1:60 s,2:off

int GetJack(void);
void SetJack(int value); // 0-1

#endif  // msettings_h__
