#ifndef COMMON_H
#define COMMON_H

#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>

// platform independent
#define MIN_VOLUME 0
#define MAX_VOLUME 20
#define MIN_BRIGHTNESS 0
#define MAX_BRIGHTNESS 10

#define HINT_SLEEP "POWER"
#define HINT_RESUME "X"

#define SDLK_UNDEFINED -1

// must be unique except for absent buttons
#define MINUI_UP 		SDLK_UP
#define MINUI_DOWN 		SDLK_DOWN
#define MINUI_LEFT 		SDLK_LEFT
#define MINUI_RIGHT 	SDLK_RIGHT
#define MINUI_A 		SDLK_SPACE
#define MINUI_B 		SDLK_LCTRL
#define MINUI_X 		SDLK_LSHIFT
#define MINUI_Y 		SDLK_LALT
#define MINUI_START 	SDLK_RETURN
#define MINUI_SELECT 	SDLK_RCTRL
#define MINUI_L 		SDLK_e
#define MINUI_R 		SDLK_t
#define MINUI_MENU	 	SDLK_ESCAPE
#define MINUI_L2 		SDLK_TAB
#define MINUI_R2 		SDLK_BACKSPACE
#define MINUI_L3 		SDLK_UNDEFINED
#define MINUI_R3 		SDLK_UNDEFINED
#define MINUI_POWER 	SDLK_POWER
#define MINUI_VOLDN		SDLK_LSUPER
#define MINUI_VOLUP		SDLK_RSUPER

#define WHITE_TRIAD 0xff,0xff,0xff
#define BLACK_TRIAD 0x00,0x00,0x00
#define GRAY_TRIAD 0x99,0x99,0x99 // button labels
#define DARK_GRAY_TRIAD 0x33,0x33,0x33 // pills, windows
#define TEXT_ON_WHITE_TRIAD 0x26,0x26,0x26 // text on white
#define DARK_TEXT_TRIAD 0x66,0x66,0x66 // secondary text on black
#define DISABLED_TRIAD 0x66,0x66,0x66 // menu items on dark gray and on the white pill

typedef enum ButtonIndex {
	kButtonUp = 0,
	kButtonDown,
	kButtonLeft,
	kButtonRight,
	kButtonA,
	kButtonB,
	kButtonX,
	kButtonY,
	kButtonStart,
	kButtonSelect,
	kButtonL,
	kButtonR,
	kButtonMenu,
	kButtonL2,
	kButtonR2,
	kButtonL3,
	kButtonR3,
	kButtonPower,
	kButtonVolDn,
	kButtonVolUp,
	kButtonCount,
} ButtonIndex;

// map actions to platform specific buttons here
// TODO: considering moving resume to START on all platforms?
// but then we need to extend the can_start and can_select behavior too...
#define kButtonSleep kButtonPower
#define kButtonResume kButtonX

typedef struct UnionPaths {
	char rootDir[256];
	char userdataDir[256];
	char resDir[256];
	char romsDir[256];
	char paksDir[256];
	char recentPath[256];
	char fauxRecentDir[256];
	char collectionsDir[256];
} UnionPaths;

// TODO: pull paths out of Paths struct, remove unnecessary sprintf calls
#define kLastPath "/tmp/last.txt" // transient
#define kChangeDiscPath "/tmp/change_disc.txt"
#define kResumeSlotPath "/tmp/mmenu_slot.txt"
#define kAutoResumePath "/mnt/SDCARD/.userdata/.miniui/auto_resume.txt"
#define kAutoResumeSlot "9"
#define kCoverDir "imgs" // cover art next to the roms, hidden in the lists

// NOTE: this was a huge, dumb refactor
typedef struct UnionScreen {
	int width;
	int height;
	
	struct {
		
		// TODO: break up into {size,oy} structs by size
		int tiny_size; // the button labels in the pills
		int pill_size; // the text in the pills
		int small_size;
		int medium_size;
		int large_size;
		int small_oy;
		int medium_oy;
		int large_oy;
	} font;
	
	struct { // pills at the screen edges
		int padding; // distance to the screen edges
		int size; // height of a pill
		int inset; // left and right inside a pill with more than one icon
		int button_size;
		int button_margin;
		int icon_gap; // between the wifi and the battery icon
		struct {
			int ox; // distance to the icon
			int width;
			int height;
		} bar; // brightness and volume
	} group;

	struct { // main
		struct { // below a title, the lines are spaced like in the in-game menu
			int row_count;
			int x;
			int y; // first line
			int ox; // text inset in the selected pill
			int oy;
			int line_height;
			int row_height; // the selected pill
			int alt_ox;
			int alt_oy;
		} list;
		
		struct { // the boxes of a folder, turning around the selected one in the middle
			int floor_y; // where the boxes stand
			int lift; // the selected box stands this much higher
			int lid; // the camera sits this much above the boxes, so their lids show
			int perspective; // distance from the camera to the selected box
			int stage_width; // the selected box is as large as fits, keeping its shape: as wide as leaves its neighbours on screen
			int stage_height; // and as high as leaves its reflection above the title
			int gap; // between the selected box and its neighbours, smaller where they would leave the screen
			int edge_ox; // the neighbours end this far inside the screen edge, the box after them waits this far past it
			int title_y; // the name of the selected box
			int spine_size; // the names on the spines
			int spine_oy; // where the name starts and ends on a spine
			int name_ox; // the name on a box without a cover, wrapped at this inset
			int name_oy; // baseline of its first line, from the top of its lines
			int name_line_height;
		} carousel;
	} main;
	
	struct { // menu
		struct {
			int ox;
			int oy;
		} disc;
		
		struct {
			int x;
			int y;
			int width;
			int height;
			int inset;
		} preview;
	
		struct {
			int x;
			int y;
			int ox;
		} slots;
		
		struct {
			int ox; // text inset in the pill
		} title;
		
		struct {
			int x;
			int y;
			int width;
			int height;
		} window;
		
		struct {
			int x;
			int y;
			int oy;
			int line_height;
			int row_height;
			int pill_ox; // inset of the selected pill in the window
		} list;
		
		struct {
			int ox; // NOTE: from right edge
			int oy;
		} arrow;
	} menu;
		
	struct { // settings, wifi networks and the wifi password, below a title like in the in-game menu
		struct {
			int value_x; // second column
		} list;
		
		struct {
			int gap; // between the status, the lock and the signal
		} networks;
		
		struct {
			int input_y;
			int input_oy;
			int cursor_width;
			int cursor_height;
			int cursor_ox; // distance to the text
			int cursor_oy;
			int x; // first key
			int y;
			int key_width; // the space key fills the rest of its row
			int key_gap;
			int row_gap; // between the key rows
		} keyboard;
	} settings;
		
	struct {
		int line_height;
	} body;

} UnionScreen;

extern UnionPaths Paths;
extern UnionScreen Screen;

void Input_reset(void);
void Input_poll(void);
int Input_anyPressed(void);
int Input_justPressed(ButtonIndex btn);
int Input_justRepeated(ButtonIndex btn);
int Input_isPressed(ButtonIndex btn);
int Input_justReleased(ButtonIndex btn);

int prefixMatch(char* pre, char* str);
int suffixMatch(char* suf, char* str);
int exactMatch(char* str1, char* str2);
int hide(char* file_name);

void trimTrailingParens(char* name);
void trimSortingMeta(char** str); // eg. `001) `
void getDisplayName(const char* in_name, char* out_name);
void getEmuName(const char* in_name, char* out_name);

void normalizeNewline(char* line);
void trimTrailingNewlines(char* line);

int exists(char* path);
void touch(char* path);
void putFile(char* path, char* contents);
void getFile(char* path, char* buffer, size_t buffer_size);
void putInt(char* path, int value);
int getInt(char* path);
void putFileAtomic(char* path, char* contents);
void putIntAtomic(char* path, int value);

void GFX_init(void);
void GFX_ready(void);
void GFX_quit(void);
void GFX_clear(void);
SDL_Surface* GFX_loadImage(char* path); // only meant for system images, not arbitrary images like save state previews!
TTF_Font* GFX_openFont(int size); // the font of the UI, close it with TTF_CloseFont()
void GFX_blitPillShape(SDL_Surface* surface, SDL_Surface* circle, int color_rgb, int x, int y, int width); // circle: the round ends, color_rgb: its color
int GFX_blitButtonGroup(SDL_Surface* surface, char** pairs, int align_right); // pairs: button,hint,...,NULL, returns the width
int GFX_blitHardwareGroup(SDL_Surface* surface, int wifi_state, int charging, int charge); // wifi and battery, wifi_state: of getWifiState(), charge: in percent, returns the width
int GFX_blitSettingsGroup(SDL_Surface* surface, int icon, int value, int min_value, int max_value); // icon=0:brightness,1:volume,2:mute, returns the width
void GFX_blitWindow(SDL_Surface* surface, int x, int y, int width, int height, int color); // color=0:black,1:white,2:dark gray
void GFX_blitBodyCopy(SDL_Surface* surface, char* text, int x, int y, int width, int height); // white, centered in rect, multiline okay!
int GFX_blitText(SDL_Surface* surface, char* text, int size, int x, int y, int width, int color); // size=0:small,1:medium,2:large width=0:left,>0:center,<0:right, color=-1:disabled,0:white,1:dark gray,2:black,3:gray, no multiline

SDL_Surface* GFX_getText(char* text, int size, int color); // size=0:small,1:medium,2:large,3:pill color=-1:disabled,0:white,1:dark text,2:black,3:gray
SDL_Surface* GFX_getCachedText(char* text, int size, int color); // like GFX_getText() for a text drawn every frame, rendered once and kept: don't free it

void waitForWake(void);
void fauxSleep(void);

int isCharging(void);
int isCharging_rt(void);
int isBatteryEmpty(void);

void powerOff(void);

void enterSleep(void);
void exitSleep(void);

void disablePoweroff(void);
int preventAutosleep(void);

int isWifiOn(void);
int isWifiConnected(void);
void getWifiIp(char* ip, int ip_size);
int getWifiState(void);

#endif