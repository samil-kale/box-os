#include <stdio.h>
#include <string.h>
#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>

#include "common.h"

static TTF_Font* font_t;
static TTF_Font* font_s;
static TTF_Font* font_m;
static TTF_Font* font_l;
static SDL_Surface* screen; // video surface
static SDL_Surface* bg_white;
static SDL_Surface* bg_black;
static SDL_Surface* bg_dark_gray;

static SDL_Color white = {WHITE_TRIAD};
static SDL_Color black = {BLACK_TRIAD};
static SDL_Color gray = {GRAY_TRIAD};
static SDL_Color dark_gray = {TEXT_ON_WHITE_TRIAD};
static SDL_Color dark_text = {DARK_TEXT_TRIAD};
static SDL_Color disabled = {DISABLED_TRIAD};

// the pills at the screen edges
static SDL_Surface* pill_menu;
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
	bg_dark_gray = GFX_loadImage("bg-dark-gray.png");

	pill_menu = GFX_loadImage("pill-menu.png");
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
	SDL_FreeSurface(bg_dark_gray);
	
	SDL_FreeSurface(pill_menu);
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
		SDL_BlitSurface(hw_battery_bolt, NULL, surface, &(SDL_Rect){x+4,y+3});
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
	SDL_BlitSurface(fill, &(SDL_Rect){ox,0,w,fill->h}, surface, &(SDL_Rect){x+4+ox,y+3});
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
	int y = Screen.main.list.y + (row * Screen.main.list.line_height);
	int pill_y = y - ((Screen.main.list.row_height - Screen.main.list.line_height) / 2);
	SDL_Surface* text;
	if (row==selected_row) {
		char* display_name = unique ? unique : name;
		trimSortingMeta(&display_name);

		text = TTF_RenderUTF8_Blended(font_l, display_name, black);
		int text_width = text->w<max_width ? text->w : max_width;
		GFX_blitPillShape(surface, pill_menu, SDL_MapRGB(surface->format, WHITE_TRIAD), Screen.main.list.x, pill_y, text_width + (2 * Screen.main.list.ox));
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
	int y = Screen.main.list.y + (row * Screen.main.list.line_height);
	int pill_y = y - ((Screen.main.list.row_height - Screen.main.list.line_height) / 2);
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
	SDL_FillRect(surface, &(SDL_Rect){Screen.main.list.x,pill_y,available_width,Screen.main.list.row_height}, 0);
	GFX_blitPillShape(surface, pill_menu, SDL_MapRGB(surface->format, WHITE_TRIAD), Screen.main.list.x, pill_y, available_width);
	
	SDL_BlitSurface(text, &(SDL_Rect){scroll_ox,0,max_width,text->h}, surface, &(SDL_Rect){Screen.main.list.x+Screen.main.list.ox,y+Screen.main.list.oy});
	SDL_FreeSurface(text);
	return 1;
}
void GFX_blitWindow(SDL_Surface* surface, int x, int y, int width, int height, int color) {
	SDL_Surface* bg = color==2 ? bg_dark_gray : (color ? bg_white : bg_black);
	int color_rgb = color==2 ? SDL_MapRGB(surface->format, DARK_GRAY_TRIAD) : (color ? SDL_MapRGB(surface->format, WHITE_TRIAD) : 0);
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
	// size=0:small,1:medium,2:large width=0:left,>0:center,<0:right, color=-1:disabled,0:white,1:dark gray,2:black,3:gray, no multiline
	SDL_Surface* text;
	
	TTF_Font* font = size==0?font_s:(size==1?font_m:font_l);
	text =TTF_RenderUTF8_Blended(font, str, color==-1?disabled:(color==1?dark_gray:(color==2?black:(color==3?gray:white))));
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
	return TTF_RenderUTF8_Blended(font, text, color==1?dark_text:(color==2?black:(color==3?gray:white)));
}
