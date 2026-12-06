#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>
#include <dirent.h>
#include <signal.h>
#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>

#include <sys/socket.h>
#include <sys/ioctl.h>
#include <linux/i2c.h>
#include <linux/i2c-dev.h>
#include <net/if.h>
#include <arpa/inet.h>

#include "common.h"
#include <msettings.h>

// TODO: move any functions not also used by libmmenu out of here
// TODO: one wrinkle, functions that require static variables defined in here...

// TODO: standardize function casing, eg. Object_methodName vs function_name vs functionName
// NOTE: currently thinking it should be Object_methodName() and functionName() but instance->property_name and variable_name
// NOTE: constants can be CONSTANT_NAME or kConstantName, not sure what distinguishes the two types...
// NOTE: CONSTANT_NAME matches C and feels lower level, kConstantName is recognized by my IDE's C syntax coloring :sweat_smile:

UnionScreen Screen = {
	.width	= 640,
	.height	= 480,

	.font = {
		.tiny_size		= 20,
		.small_size		= 24,
		.medium_size	= 28,
		.large_size 	= 32,
		.small_oy		= 8,
		.medium_oy 		= 10,
		.large_oy 		= 10,
	},

	.group = {
		.padding		= 20,
		.size			= 60,
		.inset			= 22,
		.button_size	= 40,
		.button_margin	= 10,
		.icon_gap		= 20,
		.bar = {
			.ox		= 12,
			.width	= 160,
			.height	= 8,
		},
	},

	.main = {
		.list = {
			.row_count	= 6,
			.x			= 20,
			.y			= 20,
			.ox			= 24,
			.oy			= 8,
			.row_height	= 60,
			.alt_ox		= 64, // from right
			.alt_oy		= 20,
		},
	},

	.menu = {
		.slots = {
			.x	= 400,
			.y	= 357,
			.ox	= 16,
		},
		.disc = {
			.ox = 130,
			.oy = 8,
		},
		.preview = {
			.x		= 296,
			.y		= 105,
			.width	= 332,
			.height	= 270,
			.inset	= 6,
		},

		.title = {
			.ox = 24,
			.oy = 8,
		},
		.window = {
			.x		= 12,
			.y		= 105,
			.width	= 280,
			.height	= 270,
		},
		.list = {
			.x				=  40,
			.y				=  115,
			.oy				=  3,
			.line_height	=  50,
			.row_height		=  54,
			.pill_ox		=  6,
		},
		.arrow = {
			.ox = 28, // from right
			.oy = 14,
		},
	},

	.body = {
		.line_height = 48, // paired with Screen.font.large_size
	},
};

UnionPaths Paths = {
	.rootDir 		= "/mnt/SDCARD",
	.resDir			= "/mnt/SDCARD/.system/res",
	.paksDir		= "/mnt/SDCARD/.system/paks",
	.userdataDir	= "/mnt/SDCARD/.userdata",
	.romsDir		= "/mnt/SDCARD/Roms",
	.recentPath		= "/mnt/SDCARD/.userdata/.miniui/recent.txt",
	.fauxRecentDir 	= "/mnt/SDCARD/Recently Played",
	.fauxFavDir		= "/mnt/SDCARD/Favorites",
	.favPath		= "/mnt/SDCARD/.userdata/.miniui/favorite.txt",
	.collectionsDir = "/mnt/SDCARD/Collections",
};

///////////////////////////////////////

struct ButtonState {
	int is_pressed;
	int just_pressed;
	int just_repeated;
	int just_released;
};
static struct ButtonState buttons[kButtonCount];

int lastWifiState = 0;

void Input_reset(void) {
	// reset all
	for (int i=0; i<kButtonCount; i++) {
		buttons[i].just_pressed = 0;
		buttons[i].is_pressed = 0;
		buttons[i].just_repeated = 0;
		buttons[i].just_released = 0;
	}
}
void Input_poll(void) {
	// reset transient values
	for (int i=0; i<kButtonCount; i++) {
		buttons[i].just_pressed = 0;
		buttons[i].just_repeated = 0;
		buttons[i].just_released = 0;
	}
	
	SDL_Event event;
	while (SDL_PollEvent(&event)) {
		ButtonIndex i;
		if (event.type==SDL_KEYDOWN || event.type==SDL_KEYUP) {
			SDLKey key = event.key.keysym.sym;
			// NOTE: can't use switch because all missing buttons have the same value
				 if (key==MINUI_A) 		i = kButtonA;
			else if (key==MINUI_B) 		i = kButtonB;
			else if (key==MINUI_X) 		i = kButtonX;
			else if (key==MINUI_Y) 		i = kButtonY;
			else if (key==MINUI_START) 	i = kButtonStart;
			else if (key==MINUI_SELECT)	i = kButtonSelect;
			else if (key==MINUI_UP)		i = kButtonUp;
			else if (key==MINUI_DOWN)	i = kButtonDown;
			else if (key==MINUI_LEFT)	i = kButtonLeft;
			else if (key==MINUI_RIGHT)	i = kButtonRight;
			else if (key==MINUI_L)		i = kButtonL;
			else if (key==MINUI_R)		i = kButtonR;
			else if (key==MINUI_MENU)	i = kButtonMenu;
			else if (key==MINUI_L2)		i = kButtonL2;
			else if (key==MINUI_R2)		i = kButtonR2;
			else if (key==MINUI_L3)		i = kButtonL3;
			else if (key==MINUI_R3)		i = kButtonR3;
			else if (key==MINUI_POWER)	i = kButtonPower;
			else if (key==MINUI_VOLDN)	i = kButtonVolDn;
			else if (key==MINUI_VOLUP)	i = kButtonVolUp;
			else continue;
			
			if (event.type==SDL_KEYDOWN) {
				buttons[i].just_repeated = 1;
				if (!buttons[i].is_pressed) {
					buttons[i].just_pressed = 1;
					buttons[i].is_pressed = 1;
				}
			}
			else {
				buttons[i].is_pressed = 0;
				buttons[i].just_released = 1;
			}
		}
	}
}
int Input_anyPressed(void) {
	for (int i=0; i<kButtonCount; i++) {
		if (buttons[i].is_pressed) return 1;
	}
	return 0;
}
int Input_justPressed(ButtonIndex btn) 	{ return  buttons[btn].just_pressed; }
int Input_justRepeated(ButtonIndex btn) { return  buttons[btn].just_repeated; }
int Input_isPressed(ButtonIndex btn) 	{ return  buttons[btn].is_pressed; }
int Input_justReleased(ButtonIndex btn) { return  buttons[btn].just_released; }

///////////////////////////////////////

int prefixMatch(char* pre, char* str) {
	return (strncasecmp(pre,str,strlen(pre))==0);
}
int suffixMatch(char* suf, char* str) {
	int len = strlen(suf);
	int offset = strlen(str)-len;
	return (offset>=0 && strncasecmp(suf, str+offset, len)==0);
}
int exactMatch(char* str1, char* str2) {
	return !strcmp(str1, str2);
}
int hide(char* file_name) {
	return (file_name[0]=='.' || file_name[0]=='_' || suffixMatch(".sbi", file_name));
}

void getDisplayName(const char* in_name, char* out_name) {
	char* tmp;
	strcpy(out_name, in_name);
	
	// extract just the filename if necessary
	tmp = strrchr(in_name, '/');
	if (tmp) strcpy(out_name, tmp+1);
	
	// remove extension
	tmp = strrchr(out_name, '.');
	if (tmp && strlen(tmp)<=4) tmp[0] = '\0'; // 3 letter extension plus dot
	
	// remove trailing parens (round and square)
	char safe_name[256];
	strcpy(safe_name,out_name);
	while ((tmp=strrchr(out_name, '('))!=NULL || (tmp=strrchr(out_name, '['))!=NULL) {
		if (tmp==out_name) break;
		tmp[0] = '\0';
		tmp = out_name;
	}
	
	// make sure we haven't nuked the entire name
	if (out_name[0]=='\0') strcpy(out_name, safe_name);
	
	// remove trailing whitespace
	tmp = out_name + strlen(out_name) - 1;
	while(tmp>out_name && isspace((unsigned char)*tmp)) tmp--;
	tmp[1] = '\0';
}
void getEmuName(const char* in_name, char* out_name) {
	char* tmp;
	strcpy(out_name, in_name);
	tmp = out_name;
	
	// extract just the Roms folder name if necessary
	if (prefixMatch(Paths.romsDir, tmp)) {
		tmp += strlen(Paths.romsDir) + 1;
		char* tmp2 = strchr(tmp, '/');
		if (tmp2) tmp2[0] = '\0';
	}

	// finally extract pak name from parenths if present
	tmp = strrchr(tmp, '(');
	if (tmp) {
		tmp += 1;
		strcpy(out_name, tmp);
		tmp = strchr(out_name,')');
		tmp[0] = '\0';
	}
}

void normalizeNewline(char* line) {
	int len = strlen(line);
	if (len>1 && line[len-1]=='\n' && line[len-2]=='\r') { // windows!
		line[len-2] = '\n';
		line[len-1] = '\0';
	}
}
void trimTrailingNewlines(char* line) {
	int len = strlen(line);
	while (len>0 && line[len-1]=='\n') {
		line[len-1] = '\0'; // trim newline
		len -= 1;
	}
}

///////////////////////////////////////

int exists(char* path) {
	return access(path, F_OK)==0;
}
void touch(char* path) {
	close(open(path, O_RDWR|O_CREAT, 0777));
}
void putFile(char* path, char* contents) {
	FILE* file = fopen(path, "w");
	if (file) {
		fputs(contents, file);
		fclose(file);
	}
}
void getFile(char* path, char* buffer, size_t buffer_size) {
	FILE *file = fopen(path, "r");
	if (file) {
		fseek(file, 0L, SEEK_END);
		size_t size = ftell(file);
		if (size>buffer_size-1) size = buffer_size - 1;
		rewind(file);
		fread(buffer, sizeof(char), size, file);
		fclose(file);
		buffer[size] = '\0';
	}
}
int getInt(char* path) {
	int i = 0;
	FILE *file = fopen(path, "r");
	if (file!=NULL) {
		fscanf(file, "%i", &i);
		fclose(file);
	}
	return i;
}
void putInt(char* path, int value) {
	char buffer[8];
	snprintf(buffer, sizeof(buffer), "%d", value);
	putFile(path, buffer);
}

///////////////////////////////////////

static TTF_Font* font_t;
static TTF_Font* font_s;
static TTF_Font* font_m;
static TTF_Font* font_l;
static SDL_Surface* screen; // video surface
static SDL_Surface* bg_white;
static SDL_Surface* bg_black;

static SDL_Color white = {WHITE_TRIAD};
static SDL_Color black = {BLACK_TRIAD};
static SDL_Color gray = {GRAY_TRIAD};
static SDL_Color dark_gray = {DARK_GRAY_TRIAD};
static SDL_Color dark_text = {DARK_TEXT_TRIAD};
static SDL_Color disabled = {DISABLED_TRIAD};

// the pills at the screen edges
static SDL_Surface* pill_white;
static SDL_Surface* pill_dark_gray;
static SDL_Surface* pill_button;
static SDL_Surface* bar_white;
static SDL_Surface* bar_black;
static SDL_Surface* hw_battery;
static SDL_Surface* hw_battery_low;
static SDL_Surface* hw_battery_fill;
static SDL_Surface* hw_battery_fill_low;
static SDL_Surface* hw_battery_bolt;
static SDL_Surface* hw_wifi;
static SDL_Surface* hw_wifi_off;
static SDL_Surface* hw_volume;
static SDL_Surface* hw_volume_mute;
static SDL_Surface* hw_brightness;
void GFX_init(void) {
	char font_path[256];
	snprintf(font_path, sizeof(font_path), "%s/%s", Paths.resDir, "BPreplayBold-unhinted.otf");
	
	TTF_Init();
	font_t = TTF_OpenFont(font_path, Screen.font.tiny_size);
	font_s = TTF_OpenFont(font_path, Screen.font.small_size);
	font_m = TTF_OpenFont(font_path, Screen.font.medium_size);
	font_l = TTF_OpenFont(font_path, Screen.font.large_size);
	
	if (!font_t || !font_s || !font_m || !font_l) printf("TTF_OpenFont: %s\n", TTF_GetError());

	bg_white = GFX_loadImage("bg-white.png");
	bg_black = GFX_loadImage("bg-black.png");

	pill_white = GFX_loadImage("pill-white.png");
	pill_dark_gray = GFX_loadImage("pill-dark-gray.png");
	pill_button = GFX_loadImage("pill-button.png");
	bar_white = GFX_loadImage("bar-white.png");
	bar_black = GFX_loadImage("bar-black.png");

	hw_battery = GFX_loadImage("hw-battery.png");
	hw_battery_low = GFX_loadImage("hw-battery-low.png");
	hw_battery_fill = GFX_loadImage("hw-battery-fill.png");
	hw_battery_fill_low = GFX_loadImage("hw-battery-fill-low.png");
	hw_battery_bolt = GFX_loadImage("hw-battery-bolt.png");
	hw_wifi = GFX_loadImage("hw-wifi.png");
	hw_wifi_off = GFX_loadImage("hw-wifi-off.png");
	hw_volume = GFX_loadImage("hw-volume.png");
	hw_volume_mute = GFX_loadImage("hw-volume-mute.png");
	hw_brightness = GFX_loadImage("hw-brightness.png");

	puts("GFX_init"); fflush(stdout);
}
void GFX_ready(void) {
	screen = SDL_GetVideoSurface(); // :cold_sweat:
}
SDL_Surface* GFX_loadImage(char* path) {
	static char full_path[256];
	snprintf(full_path, sizeof(full_path), "%s/%s", Paths.resDir, path);
	
	SDL_Surface* image = IMG_Load(full_path);
	if (!image) printf("IMG_Load: %s\n", IMG_GetError());
	return image;
}

void GFX_quit(void) {
	puts("GFX_quit"); fflush(stdout);
	
	SDL_FreeSurface(bg_white);
	SDL_FreeSurface(bg_black);
	
	SDL_FreeSurface(pill_white);
	SDL_FreeSurface(pill_dark_gray);
	SDL_FreeSurface(pill_button);
	SDL_FreeSurface(bar_white);
	SDL_FreeSurface(bar_black);

	SDL_FreeSurface(hw_battery);
	SDL_FreeSurface(hw_battery_low);
	SDL_FreeSurface(hw_battery_fill);
	SDL_FreeSurface(hw_battery_fill_low);
	SDL_FreeSurface(hw_battery_bolt);
	SDL_FreeSurface(hw_wifi);
	SDL_FreeSurface(hw_wifi_off);
	SDL_FreeSurface(hw_volume);
	SDL_FreeSurface(hw_volume_mute);
	SDL_FreeSurface(hw_brightness);

	TTF_CloseFont(font_t);
	TTF_CloseFont(font_s);
	TTF_CloseFont(font_m);
	TTF_CloseFont(font_l);
	
	if (screen) SDL_FreeSurface(screen);
	
	TTF_Quit();
}

void GFX_clear(void) {
	SDL_FillRect(screen, NULL, 0);
	SDL_Flip(screen);
}
int GFX_blitHint(SDL_Surface* surface, char* htxt, int x, int y) {
	SDL_Surface* hint_text = TTF_RenderUTF8_Blended(font_m, htxt, white);
	SDL_BlitSurface(hint_text, NULL, surface, &(SDL_Rect){x,y});
	SDL_FreeSurface(hint_text);
	return hint_text->w;
}

void GFX_blitPillShape(SDL_Surface* surface, SDL_Surface* circle, int color_rgb, int x, int y, int width) {
	int hw = circle->w / 2;
	if (width<circle->w) width = circle->w;
	SDL_BlitSurface(circle, &(SDL_Rect){0,0,hw,circle->h}, surface, &(SDL_Rect){x,y});
	SDL_FillRect(surface, &(SDL_Rect){x+hw,y,width-circle->w,circle->h}, color_rgb);
	SDL_BlitSurface(circle, &(SDL_Rect){circle->w-hw,0,hw,circle->h}, surface, &(SDL_Rect){x+width-hw,y});
}
static int getGroupButtonWidth(char* btxt, char* htxt) {
	int width;
	int button_width = Screen.group.button_size;
	if (strlen(btxt)>1) {
		TTF_SizeUTF8(font_t, btxt, &width, NULL);
		button_width = Screen.group.button_size/2 + width;
	}
	TTF_SizeUTF8(font_s, htxt, &width, NULL);
	return button_width + Screen.group.button_margin + width + Screen.group.button_margin;
}
static void blitGroupButton(SDL_Surface* surface, char* btxt, char* htxt, int x, int y) {
	SDL_Surface* text;
	int size = Screen.group.button_size;
	if (strlen(btxt)==1) {
		SDL_BlitSurface(pill_button, NULL, surface, &(SDL_Rect){x,y});
		text = TTF_RenderUTF8_Blended(font_m, btxt, gray);
		SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){x+(size-text->w)/2,y+(size-text->h)/2});
		x += size;
	}
	else {
		text = TTF_RenderUTF8_Blended(font_t, btxt, gray);
		GFX_blitPillShape(surface, pill_button, SDL_MapRGB(surface->format, WHITE_TRIAD), x, y, size/2+text->w);
		SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){x+size/4,y+(size-text->h)/2});
		x += size/2 + text->w;
	}
	SDL_FreeSurface(text);

	text = TTF_RenderUTF8_Blended(font_s, htxt, white);
	SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){x+Screen.group.button_margin,y+(size-text->h)/2});
	SDL_FreeSurface(text);
}
int GFX_blitButtonGroup(SDL_Surface* surface, char** pairs, int align_right) {
	int width = Screen.group.button_margin;
	for (int i=0; pairs[i*2]; i++) {
		width += getGroupButtonWidth(pairs[i*2], pairs[i*2+1]) + Screen.group.button_margin;
	}

	int x = align_right ? Screen.width - Screen.group.padding - width : Screen.group.padding;
	int y = Screen.height - Screen.group.padding - Screen.group.size;
	GFX_blitPillShape(surface, pill_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, width);

	x += Screen.group.button_margin;
	y += (Screen.group.size - Screen.group.button_size) / 2;
	for (int i=0; pairs[i*2]; i++) {
		blitGroupButton(surface, pairs[i*2], pairs[i*2+1], x, y);
		x += getGroupButtonWidth(pairs[i*2], pairs[i*2+1]) + Screen.group.button_margin;
	}
	return width;
}
static void blitHardwareBattery(SDL_Surface* surface, int x, int y) {
	if (isCharging()) {
		SDL_BlitSurface(hw_battery, NULL, surface, &(SDL_Rect){x,y});
		SDL_BlitSurface(hw_battery_bolt, NULL, surface, &(SDL_Rect){x+6,y+4});
		return;
	}

	int charge = getInt("/tmp/battery");
	SDL_Surface* fill = charge<=17 ? hw_battery_fill_low : hw_battery_fill;
	SDL_Surface* line = charge<=10 ? hw_battery_low : hw_battery;
	SDL_BlitSurface(line, NULL, surface, &(SDL_Rect){x,y});

	// right-aligned, so it empties from the left
	int w = fill->w * charge / 100;
	if (w<=0) return;
	int ox = fill->w - w;
	SDL_BlitSurface(fill, &(SDL_Rect){ox,0,w,fill->h}, surface, &(SDL_Rect){x+6+ox,y+4});
}
int GFX_blitHardwareGroup(SDL_Surface* surface) {
	int wifi_state = getWifiState();
	SDL_Surface* wifi = wifi_state==2 ? hw_wifi : (wifi_state==1 ? hw_wifi_off : NULL);

	int width = Screen.group.size;
	if (wifi) width = Screen.group.inset + wifi->w + Screen.group.icon_gap + hw_battery->w + Screen.group.inset;
	int x = Screen.width - Screen.group.padding - width;
	int y = Screen.group.padding;
	GFX_blitPillShape(surface, pill_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, width);

	int battery_x = x + (Screen.group.size - hw_battery->w) / 2;
	if (wifi) {
		SDL_BlitSurface(wifi, NULL, surface, &(SDL_Rect){x+Screen.group.inset,y+(Screen.group.size-wifi->h)/2});
		battery_x = x + width - Screen.group.inset - hw_battery->w;
	}
	blitHardwareBattery(surface, battery_x, y+(Screen.group.size-hw_battery->h)/2);
	return width;
}
int GFX_blitSettingsGroup(SDL_Surface* surface, int icon, int value, int min_value, int max_value) {
	SDL_Surface* image = icon==0 ? hw_brightness : (icon==1 ? hw_volume : hw_volume_mute);

	// the widest icon sets the space for every icon, so the bar stays in place
	int slot_width = hw_volume->w>hw_brightness->w ? hw_volume->w : hw_brightness->w;
	int width = Screen.group.inset + slot_width + Screen.group.bar.ox + Screen.group.bar.width + Screen.group.inset;
	int x = Screen.width - Screen.group.padding - width;
	int y = Screen.group.padding;
	GFX_blitPillShape(surface, pill_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, width);

	int icon_x = x + Screen.group.inset + (slot_width - image->w) / 2;
	SDL_BlitSurface(image, NULL, surface, &(SDL_Rect){icon_x,y+(Screen.group.size-image->h)/2});

	int bar_x = x + Screen.group.inset + slot_width + Screen.group.bar.ox;
	int bar_y = y + (Screen.group.size - Screen.group.bar.height) / 2;
	GFX_blitPillShape(surface, bar_black, SDL_MapRGB(surface->format, BLACK_TRIAD), bar_x, bar_y, Screen.group.bar.width);
	int w = Screen.group.bar.width * ((float)(value-min_value) / (max_value-min_value));
	if (w>0) GFX_blitPillShape(surface, bar_white, SDL_MapRGB(surface->format, WHITE_TRIAD), bar_x, bar_y, w);
	return width;
}

static void trimSortingMeta(char** str) { // eg. `001) `
	char* safe = *str;
	while(isdigit(**str)) *str += 1; // ignore leading numbers

	if (*str[0]==')') { // then match a closing parenthesis
		*str += 1;
	}
	else { //  or bail, restoring the string to its original value
		*str = safe;
		return;
	}
	
	while(isblank(**str)) *str += 1; // ignore leading space
}
void GFX_blitMenu(SDL_Surface* surface, char* name, char* path, char* unique, int row, int selected_row, int available_width) {
	int max_width = available_width - (2 * Screen.main.list.ox);
	int x = Screen.main.list.x + Screen.main.list.ox;
	int y = Screen.main.list.y + (row * Screen.main.list.row_height);
	SDL_Surface* text;
	if (row==selected_row) {
		char* display_name = unique ? unique : name;
		trimSortingMeta(&display_name);

		text = TTF_RenderUTF8_Blended(font_l, display_name, black);
		int text_width = text->w<max_width ? text->w : max_width;
		GFX_blitPillShape(surface, pill_white, SDL_MapRGB(surface->format, WHITE_TRIAD), Screen.main.list.x, y, text_width + (2 * Screen.main.list.ox));
		SDL_BlitSurface(text, &(SDL_Rect){0,0,max_width,text->h}, surface, &(SDL_Rect){x,y+Screen.main.list.oy});
		SDL_FreeSurface(text);
	}
	else {
		if (unique) {
			trimSortingMeta(&unique);
			text = TTF_RenderUTF8_Blended(font_l, unique, dark_text);
			SDL_BlitSurface(text, &(SDL_Rect){0,0,max_width,text->h}, surface, &(SDL_Rect){x,y+Screen.main.list.oy});
			SDL_FreeSurface(text);
		}

		trimSortingMeta(&name);
		text = TTF_RenderUTF8_Blended(font_l, name, white);
		SDL_BlitSurface(text, &(SDL_Rect){0,0,max_width,text->h}, surface, &(SDL_Rect){x,y+Screen.main.list.oy});
		SDL_FreeSurface(text);
	}
}
// copy/paste/mod
static int scroll_selected = -1;
static int scroll_ticks = 0;
static int scroll_delay = 30;
static int scroll_ox = 0;
int GFX_scrollMenu(SDL_Surface* surface, char* name, char* path, char* unique, int row, int selected, int reset, int force, int available_width) {
	// reset is used when changing directories (otherwise returning from the first row to the first row above wouldn't reset the scroll)
	if (reset || selected!=scroll_selected) {
		scroll_ticks = 0;
		scroll_ox = 0;
		scroll_selected = selected;
	}
	
	scroll_ticks += 1;
	if (scroll_ticks<scroll_delay) return 0; // nothing to do yet
	scroll_ox += 1;
	
	int max_width = available_width - (2 * Screen.main.list.ox);
	int y = Screen.main.list.y + (row * Screen.main.list.row_height);
	SDL_Surface* text;
	
	char* display_name = unique ? unique : name;
	trimSortingMeta(&display_name);
		
	text = TTF_RenderUTF8_Blended(font_l, display_name, black);
	if (text->w<=max_width) {
		SDL_FreeSurface(text);
		return 0;
	}
	
	// prevent overscroll
	if (scroll_ox>text->w-max_width) {
		scroll_ox = text->w-max_width;
		if (!force) { // nothing to draw unless something outside of this function dirtied the screen
			SDL_FreeSurface(text);
			return 0;
		}
	}
	
	// pill, its round ends need a clean background
	SDL_FillRect(surface, &(SDL_Rect){Screen.main.list.x,y,available_width,Screen.main.list.row_height}, 0);
	GFX_blitPillShape(surface, pill_white, SDL_MapRGB(surface->format, WHITE_TRIAD), Screen.main.list.x, y, available_width);
	
	SDL_BlitSurface(text, &(SDL_Rect){scroll_ox,0,max_width,text->h}, surface, &(SDL_Rect){Screen.main.list.x+Screen.main.list.ox,y+Screen.main.list.oy});
	SDL_FreeSurface(text);
	return 1;
}
void GFX_blitWindow(SDL_Surface* surface, int x, int y, int width, int height, int color) {
	SDL_Surface* bg = color ? bg_white : bg_black;
	int color_rgb = color ? SDL_MapRGB(bg->format, WHITE_TRIAD) : 0;
	int hw = (bg->w / 2);
	int hh = (bg->h / 2);
	
	// corners
	SDL_BlitSurface(bg, &(SDL_Rect){0,0,hw,hh}, surface, &(SDL_Rect){x,y});
	SDL_BlitSurface(bg, &(SDL_Rect){hw,0,hw,hh}, surface, &(SDL_Rect){x+width-hw,y});
	SDL_BlitSurface(bg, &(SDL_Rect){0,hh,hw,hh}, surface, &(SDL_Rect){x,y+height-hh});
	SDL_BlitSurface(bg, &(SDL_Rect){hw,hh,hw,hh}, surface, &(SDL_Rect){x+width-hw,y+height-hh});
	
	// fill
	SDL_FillRect(surface, &(SDL_Rect){x+hw,y,width-bg->w,hh}, color_rgb);
	SDL_FillRect(surface, &(SDL_Rect){x,y+hh,width,height-bg->h}, color_rgb);
	SDL_FillRect(surface, &(SDL_Rect){x+hw,y+height-hh,width-bg->w,hh}, color_rgb);
}

void GFX_blitBodyCopy(SDL_Surface* surface, char* str, int ox, int oy, int width, int height) {
	SDL_Surface* text;
#define kTextBoxMaxRows 16
	char* rows[kTextBoxMaxRows];
	int row_count = 0;

	char* tmp;
	rows[row_count++] = str;
	while ((tmp=strchr(rows[row_count-1], '\n'))!=NULL) {
		if (row_count+1>=kTextBoxMaxRows) return; // TODO: bail
		rows[row_count++] = tmp+1;
	}
	
	int rendered_height = Screen.body.line_height * row_count;
	int y = oy;
	y += (height - rendered_height) / 2;
	
	char line[256];
	for (int i=0; i<row_count; i++) {
		int len;
		if (i+1<row_count) {
			len = rows[i+1]-rows[i]-1;
			if (len) strncpy(line, rows[i], len);
			line[len] = '\0';
		}
		else {
			len = strlen(rows[i]);
			strcpy(line, rows[i]);
		}
		
		
		if (len) {
			text = TTF_RenderUTF8_Blended(font_l, line, white);
			int x = ox;
			x += (width - text->w) / 2;
			SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){x,y});
			SDL_FreeSurface(text);
		}
		y += Screen.body.line_height;
	}
}
// this function is completely asinine, wtf was I thinking
// TODO: this needs serious refactoring...I mean, yikes!
int GFX_blitText(SDL_Surface* surface, char* str, int size, int x, int y, int width, int color) {
	// size=0:small,1:medium,2:large width=0:left,>0:center,<0:right, color=-1:disabled,0:white,1:dark gray, no multiline
	SDL_Surface* text;
	
	TTF_Font* font = size==0?font_s:(size==1?font_m:font_l);
	text =TTF_RenderUTF8_Blended(font, str, color==-1?disabled:(color?dark_gray:white));
	int w = text->w;
	
	if (width>0) x += (width - w) / 2;
	else if (width<0) x += width - w;
	
	// SDL_FillRect(surface, &(SDL_Rect){x,y,text->w,text->h}, white_rgb); // TODO: tmp
	
	SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){x,y});
	SDL_FreeSurface(text);
	return w;
}

SDL_Surface* GFX_getText(char* text, int size, int color) {
	TTF_Font* font = size==0?font_s:(size==1?font_m:font_l);
	return TTF_RenderUTF8_Blended(font, text, color?dark_text:white);
}

///////////////////////////////////////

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
			else powerOff();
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
		
		// getFile() can't read it, files in /proc report a size of 0
		char comm_path[64];
		snprintf(comm_path, sizeof(comm_path), "/proc/%i/comm", pid);
		FILE* file = fopen(comm_path, "r");
		if (!file) continue;
		char comm[32];
		if (fgets(comm, sizeof(comm), file)) {
			trimTrailingNewlines(comm);
			if (exactMatch(comm, name)) kill(pid, sig);
		}
		fclose(file);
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

int preventAutosleep(void) {
	return isCharging();
}

void powerOff(void) {
	if (can_poweroff) {
		putenv("SDL_FBCON_DONT_CLEAR=1");
		char* msg = exists(kAutoResumePath) ? "Quicksave created,\npowering off" : "Powering off";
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

int isWifiOn(void) {
	static char full_path[256];
	snprintf(full_path, sizeof(full_path), "%s/%s", Paths.userdataDir, ".wifi/wifi_on.txt");
	return exists(full_path);
}

int isWifiConnected(void) {
	const char ifname[IFNAMSIZ - 1] = "wlan0";
	int fd, n;
	struct ifreq ifr;
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	ifr.ifr_addr.sa_family = AF_INET;
	memcpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
	n = ioctl(fd, SIOCGIFADDR, &ifr);
	close(fd);
	return (n == 0);
}

int getWifiState(void) {
	if (!isWifiOn()) lastWifiState=0;
	else if (!isWifiConnected()) lastWifiState=1;
	else lastWifiState=2;
	return lastWifiState;
}

char local_ip[16];
char* getLocalIp(void) {
	const char ifname[IFNAMSIZ - 1] = "wlan0";
	int fd, n;
	struct ifreq ifr;
	fd = socket(AF_INET, SOCK_DGRAM, 0);
	ifr.ifr_addr.sa_family = AF_INET;
	memcpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
	n = ioctl(fd, SIOCGIFADDR, &ifr);
	close(fd);
	if (n) {
		local_ip[0] = 0;
		return 0;
	}
	strcpy(local_ip, inet_ntoa(((struct sockaddr_in*)&ifr.ifr_addr)->sin_addr));
	return local_ip;
}
