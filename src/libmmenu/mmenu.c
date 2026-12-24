#include <stdio.h>
#include <stdlib.h>
#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>
#include <msettings.h>
#include <dlfcn.h>
#include <ctype.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../common/common.h"

#include "mmenu.h"

static SDL_Surface* overlay;
static SDL_Surface* screen;
static SDL_Surface* slot_overlay;
static SDL_Surface* slot_dots;
static SDL_Surface* slot_dot_selected;
static SDL_Surface* slot_dot_resume;
static SDL_Surface* arrow;
static SDL_Surface* arrow_highlighted;
static SDL_Surface* pill_menu;
static SDL_Surface* pill_dark_gray;
static SDL_Surface* no_preview;
static SDL_Surface* empty_slot;

enum {
	kItemContinue,
	kItemSave,
	kItemLoad,
	kItemAdvanced,
	kItemExitGame,
};
#define kItemCount 5
static char* items[kItemCount];

#define kSlotCount 8
static int slot = 0;

__attribute__((constructor)) static void init(void) {
	dlopen("librt.so.1", RTLD_LAZY | RTLD_GLOBAL); // shm
	dlopen("libmsettings.so", RTLD_LAZY | RTLD_GLOBAL);
	InitSettings();

	items[kItemContinue] 	= "Continue";
	items[kItemSave] 		= "Save";
	items[kItemLoad] 		= "Load";
	items[kItemAdvanced] 	= "Advanced";
	items[kItemExitGame] 	= "Quit";
	
	GFX_init();
	
	overlay = SDL_CreateRGBSurface(SDL_SWSURFACE, Screen.width, Screen.height, 16, 0, 0, 0, 0);
	SDL_SetAlpha(overlay, SDL_SRCALPHA, 0x60);
	SDL_FillRect(overlay, NULL, 0);
	
	slot_overlay = GFX_loadImage("slot-overlay.png");
	slot_dots = GFX_loadImage("slot-dots.png");
	slot_dot_selected = GFX_loadImage("slot-dot-selected.png");
	slot_dot_resume = GFX_loadImage("slot-dot-resume.png");
	arrow = GFX_loadImage("arrow.png");
	arrow_highlighted = GFX_loadImage("arrow-highlighted.png");
	pill_menu = GFX_loadImage("pill-menu.png");
	pill_dark_gray = GFX_loadImage("pill-dark-gray.png");
	no_preview = GFX_getText("No Preview", 0, 0);
	empty_slot = GFX_getText("Empty Slot", 0, 0);
}
__attribute__((destructor)) static void quit(void) {
	SDL_FreeSurface(overlay);
	SDL_FreeSurface(slot_overlay);
	SDL_FreeSurface(slot_dots);
	SDL_FreeSurface(slot_dot_selected);
	SDL_FreeSurface(slot_dot_resume);
	SDL_FreeSurface(arrow);
	SDL_FreeSurface(arrow_highlighted);
	SDL_FreeSurface(pill_menu);
	SDL_FreeSurface(pill_dark_gray);
	SDL_FreeSurface(no_preview);
	SDL_FreeSurface(empty_slot);
}

typedef struct __attribute__((__packed__)) uint24_t {
	uint8_t a,b,c;
} uint24_t;
static SDL_Surface* createThumbnail(SDL_Surface* src_img) {
	SDL_Surface* dst_img = SDL_CreateRGBSurface(0,Screen.width/2, Screen.height/2,src_img->format->BitsPerPixel,src_img->format->Rmask,src_img->format->Gmask,src_img->format->Bmask,src_img->format->Amask);

	uint8_t* src_px = src_img->pixels;
	uint8_t* dst_px = dst_img->pixels;
	int step = dst_img->format->BytesPerPixel;
	int step2 = step * 2;
	int stride = src_img->pitch;
	for (int y=0; y<dst_img->h; y++) {
		for (int x=0; x<dst_img->w; x++) {
			switch(step) {
				case 1:
					*dst_px = *src_px;
					break;
				case 2:
					*(uint16_t*)dst_px = *(uint16_t*)src_px;
					break;
				case 3:
					*(uint24_t*)dst_px = *(uint24_t*)src_px;
					break;
				case 4:
					*(uint32_t*)dst_px = *(uint32_t*)src_px;
					break;
			}
			dst_px += step;
			src_px += step2;
		}
		src_px += stride;
	}

	return dst_img;
}

static int state_support = 1;
static int disable_poweroff = 0;
void ShowWarning(void) {
	state_support = 0;
	disable_poweroff = 1;
	disablePoweroff();
	
	screen = SDL_GetVideoSurface();
	GFX_ready();
	
	SDL_Surface* okay = GFX_loadImage("okay.png");
	SDL_BlitSurface(okay, NULL, screen, NULL);
	GFX_blitBodyCopy(screen, "This pak does not support\nsave states, auto-power off\nor quicksave and resume.", 0,0,screen->w,426);
	SDL_Flip(screen);

	SDL_Event event;
	int warned = 0;
	while (!warned) {
		while (SDL_PollEvent(&event)) {
			if (event.type==SDL_KEYDOWN) {
				SDLKey key = event.key.keysym.sym;
				if (key==MINUI_A) {
					warned = 1;
					break;
				}
			}
		}
		SDL_Delay(200);
	}
	SDL_FreeSurface(okay);
	GFX_clear();
}

// TODO: look at common data between SaveLoad and ShowMenu and determine which can be determined once and cached

#define kMaxDiscs 9 // Arc the Lad Collection is 7 discs

// reads the m3u named after the folder of the rom, essentially hasM3u() from MiniUI but we use the building blocks as well,
// base_path gets the folder, rom_file the m3u name to share saves across the discs,
// returns the number of discs, none when the m3u doesn't list the rom
static int readM3u(char* rom_path, char* rom_file, char* base_path, char** disc_paths, int* rom_disc) {
	char* tmp;
	*rom_disc = -1;

	// construct m3u path based on parent directory
	char m3u_path[256];
	strcpy(m3u_path, rom_path);
	tmp = strrchr(m3u_path, '/') + 1;
	tmp[0] = '\0';

	// path to parent directory
	strcpy(base_path, m3u_path);

	tmp = strrchr(m3u_path, '/');
	tmp[0] = '\0';

	// get parent directory name
	char dir_name[256];
	tmp = strrchr(m3u_path, '/');
	strcpy(dir_name, tmp);

	// dir_name is also our m3u file name
	tmp = m3u_path + strlen(m3u_path);
	strcpy(tmp, dir_name);

	// add extension
	tmp = m3u_path + strlen(m3u_path);
	strcpy(tmp, ".m3u");

	if (!exists(m3u_path)) return 0;

	// share saves across multi-disc games
	strcpy(rom_file, dir_name);
	tmp = rom_file + strlen(rom_file);
	strcpy(tmp, ".m3u");

	int total_discs = 0;
	FILE* file = fopen(m3u_path, "r");
	if (file) {
		char line[256];
		while (total_discs<kMaxDiscs && fgets(line,256,file)!=NULL) {
			int len = strlen(line);
			if (len>0 && line[len-1]=='\n') {
				line[len-1] = 0; // trim newline
				len -= 1;
				if (len>0 && line[len-1]=='\r') {
					line[len-1] = 0; // trim Windows newline
					len -= 1;
				}
			}
			if (len==0) continue; // skip empty lines

			char disc_path[256];
			snprintf(disc_path, sizeof(disc_path), "%s%s", base_path, line);

			// found a valid disc path
			if (exists(disc_path)) {
				disc_paths[total_discs] = strdup(disc_path);
				// matched our current disc
				if (exactMatch(disc_path, rom_path)) *rom_disc = total_discs;
				total_discs += 1;
			}
		}
		fclose(file);
	}

	if (*rom_disc<0) { // eg. a cue next to an m3u that lists other discs, there's no current disc to save with
		for (int i=0; i<total_discs; i++) {
			free(disc_paths[i]);
		}
		total_discs = 0;
	}
	return total_discs;
}

static MenuReturnStatus SaveLoad(char* rom_path, char* save_path_template, SDL_Surface* optional_snapshot, MenuRequestState requested_state, AutoSave_t autosave) {
	int status = kStatusContinue;
	if (!state_support) return status;
	
	char *tmp;
	char rom_file[256]; // with extension
	char slot_path[256];
	char emu_name[256];
	char mmenu_dir[256];
	char txt_path[256];
	
	tmp = strrchr(rom_path,'/');
	if (tmp==NULL) tmp = rom_path;
	else tmp += 1;
	strcpy(rom_file, tmp);
	
	getEmuName(rom_path, emu_name);
	snprintf(mmenu_dir, sizeof(mmenu_dir), "%s/.mmenu/%s", getenv("USERDATA_PATH"), emu_name);
	mkdir(mmenu_dir, 0755);
	
	snprintf(txt_path, sizeof(txt_path), "%s/%s.%d.txt", mmenu_dir, rom_file, slot);
	
	// does this game have an m3u?
	char base_path[256]; // used below too when status==kItemSave
	char* disc_paths[kMaxDiscs];
	int rom_disc;
	int total_discs = readM3u(rom_path, rom_file, base_path, disc_paths, &rom_disc);
	int disc = rom_disc;
	
	// m3u path may change rom_file
	snprintf(slot_path, sizeof(slot_path), "%s/%s.txt", mmenu_dir, rom_file);
	if (exists(slot_path)) slot = getInt(slot_path);
	if (slot==8) slot = 0;
	
	if (requested_state==kRequestSave) {
		if (!optional_snapshot) optional_snapshot = SDL_GetVideoSurface();

		char thumb_path[256];
		snprintf(thumb_path, sizeof(thumb_path), "%s/%s.%d.bmp", mmenu_dir, rom_file, slot);
	
		status = kStatusSaveSlot + slot;
		SDL_Surface* preview = createThumbnail(optional_snapshot);
		SDL_RWops* out = SDL_RWFromFile(thumb_path, "wb");
		if (total_discs) {
			char* disc_path = disc_paths[disc];
			putFileAtomic(txt_path, disc_path + strlen(base_path));
		}
		SDL_SaveBMP_RW(preview, out, 1);
		SDL_FreeSurface(preview);
		putIntAtomic(slot_path, slot);
	}
	else if (requested_state==kRequestLoad) {
		char save_path[256];
		snprintf(save_path, sizeof(save_path), save_path_template, slot);
		
		if (exists(save_path) && total_discs) {
			char slot_disc_name[256];
			getFile(txt_path, slot_disc_name, 256);
			char slot_disc_path[256];
			if (slot_disc_name[0]=='/') strcpy(slot_disc_path, slot_disc_name);
			else snprintf(slot_disc_path, sizeof(slot_disc_path), "%s%s", base_path, slot_disc_name);
			char* disc_path = disc_paths[disc];
			if (!exactMatch(slot_disc_path, disc_path)) {
				putFile(kChangeDiscPath, slot_disc_path);
			}
		}
		status = kStatusLoadSlot + slot;
		putIntAtomic(slot_path, slot);
	}
	
	for (int i=0; i<total_discs; i++) {
		free(disc_paths[i]);
	}
	
	return status;
}

static void SystemRequest(MenuRequestState request, char* rom_path, AutoSave_t autosave) { // sleep or power off, with a quicksave to resume from
	autosave();
	putFileAtomic(kAutoResumePath, rom_path + strlen(Paths.rootDir));
	if (request==kRequestSleep) {
		fauxSleep();
		unlink(kAutoResumePath);
	}
	else powerOff(1);
}

static void hideBattery(int hide) { // the system's SDL draws the battery at the top right when it's low or charging, where the menu's group and the setting are drawn
	static int hidden = 0;
	if (hide==hidden) return;
	hidden = hide;
	putenv(hide ? "SDL_HIDE_BATTERY=1" : "SDL_HIDE_BATTERY=0");
	SDL_GetVideoInfo(); // SDL reads SDL_HIDE_BATTERY again
}

MenuReturnStatus ShowMenu(char* rom_path, char* save_path_template, SDL_Surface* optional_snapshot, MenuRequestState requested_state, AutoSave_t autosave) {
	if (requested_state==kRequestSave || requested_state==kRequestLoad) return SaveLoad(rom_path, save_path_template, optional_snapshot, requested_state, autosave);
	
	// the power button powers off when set so in the settings
	if (requested_state==kRequestSleep && GetPowerButton() && !disable_poweroff) requested_state = kRequestPowerOff;
	if (disable_poweroff && requested_state==kRequestPowerOff) return kStatusContinue; // before anything below needs to be freed

	screen = SDL_GetVideoSurface();
	
	GFX_ready();
	
	SDL_EnableKeyRepeat(300,100);
	
	// path and string things
	char* tmp;
	char rom_file[256]; // with extension
	char rom_name[256]; // without extension or cruft
	char slot_path[256];
	char emu_name[256];
	char mmenu_dir[256];
	
	// filename
	tmp = strrchr(rom_path,'/');
	if (tmp==NULL) tmp = rom_path;
	else tmp += 1;
	strcpy(rom_file, tmp);
	
	getEmuName(rom_path, emu_name);
	snprintf(mmenu_dir, sizeof(mmenu_dir), "%s/.mmenu/%s", getenv("USERDATA_PATH"), emu_name);
	mkdir(mmenu_dir, 0755);

	// does this game have an m3u?
	char base_path[256]; // used below too when status==kItemSave
	char* disc_paths[kMaxDiscs];
	int rom_disc;
	int total_discs = readM3u(rom_path, rom_file, base_path, disc_paths, &rom_disc);
	int disc = rom_disc;
	char disc_name[16];
	snprintf(disc_name, sizeof(disc_name), "Disc %i", disc+1);

	// m3u path may change rom_file
	snprintf(slot_path, sizeof(slot_path), "%s/%s.txt", mmenu_dir, rom_file);
	getDisplayName(rom_file, rom_name);
	if (strcasecmp(emu_name, "PORTS")==0) getPortName(rom_file, rom_name); // a RetroArch port, named by its shortcut as on the shelf

	// cache static elements
	
	// NOTE: original screen copying logic
	// SDL_Surface* copy = SDL_CreateRGBSurface(SDL_SWSURFACE, Screen.width, Screen.height, 16, 0, 0, 0, 0);
	// SDL_BlitSurface(screen, NULL, copy, NULL);

	// NOTE: copying the screen to a new surface caused a 15fps drop in PocketSNES
	// on the 280M running stock OpenDingux after opening the menu, 
	// tried ConvertSurface and DisplaySurface too
	// only this direct copy worked without tanking the framerate
	int copy_bytes = screen->h * screen->pitch;
	void* copy_pixels = malloc(copy_bytes);
	memcpy(copy_pixels, screen->pixels, copy_bytes);
	SDL_Surface* copy = SDL_CreateRGBSurfaceFrom(copy_pixels, screen->w,screen->h, screen->format->BitsPerPixel, screen->pitch, screen->format->Rmask, screen->format->Gmask, screen->format->Bmask, screen->format->Amask);
	
	SDL_Surface* cache = SDL_CreateRGBSurface(SDL_SWSURFACE, Screen.width, Screen.height, 16, 0, 0, 0, 0);
	SDL_BlitSurface(copy, NULL, cache, NULL);
	SDL_BlitSurface(overlay, NULL, cache, NULL);

	GFX_blitWindow(cache, Screen.menu.window.x, Screen.menu.window.y, Screen.menu.window.width, Screen.menu.window.height, 2);
	
	// its pill ends at the group at the top right, which changes width, and is uppercase like the launcher's
	for (char* c=rom_name; *c; c++) *c = toupper((unsigned char)*c);
	SDL_Surface* title = GFX_getText(rom_name, 3, 0);
	
	Input_reset();
	
	int dark_gray_rgb = SDL_MapRGB(screen->format, DARK_GRAY_TRIAD);
	int white_rgb = SDL_MapRGB(screen->format, WHITE_TRIAD);
	
	int status = kStatusContinue;
	int selected = 0; // resets every launch
	if (exists(slot_path)) slot = getInt(slot_path);
	if (slot==8) slot = 0;
	
	if (requested_state!=kRequestMenu) { // sleep or poweroff
		SystemRequest(requested_state, rom_path, autosave);
		if (requested_state==kRequestPowerOff) return kStatusPowerOff;
	}
	
	// TODO: snprintf all these
	char save_path[256];
	char thumb_path[256];
	char txt_path[256];
	int save_exists = 0;
	int preview_exists = 0;
	
	int quit = 0;
	int dirty = 1;
	int show_setting = 0; // 1=brightness,2=volume
	int state_delete = 0;
	int setting_value = 0;
	int setting_min = 0;
	int setting_max = 0;
	unsigned long setting_start = 0;
	unsigned long cancel_start = SDL_GetTicks();
	int was_charging = isCharging();
	int was_charge = getInt("/tmp/battery");
	unsigned long charge_start = SDL_GetTicks();
	unsigned long power_start = 0;
	hideBattery(1);
	while (!quit) {
		unsigned long frame_start = SDL_GetTicks();
		int select_was_pressed = Input_isPressed(kButtonSelect); // rs90-only
		
		Input_poll();
		
		if (Input_justPressed(kButtonUp)) {
			selected -= 1;
			if (selected<0) selected += kItemCount;
			dirty = 1;
		}
		else if (Input_justPressed(kButtonDown)) {
			selected += 1;
			if (selected>=kItemCount) selected -= kItemCount;
			dirty = 1;
		}
		else if (Input_justPressed(kButtonLeft)) {
			if (total_discs>1 && selected==kItemContinue) {
				disc -= 1;
				if (disc<0) disc += total_discs;
				dirty = 1;
				snprintf(disc_name, sizeof(disc_name), "Disc %i", disc+1);
			}
			else if (selected==kItemSave || selected==kItemLoad) {
				slot -= 1;
				if (slot<0) slot += kSlotCount;
				dirty = 1;
			}
		}
		else if (Input_justPressed(kButtonRight)) {
			if (total_discs>1 && selected==kItemContinue) {
				disc += 1;
				if (disc==total_discs) disc -= total_discs;
				dirty = 1;
				snprintf(disc_name, sizeof(disc_name), "Disc %i", disc+1);
			}
			else if (selected==kItemSave || selected==kItemLoad) {
				slot += 1;
				if (slot>=kSlotCount) slot -= kSlotCount;
				dirty = 1;
			}
		}
		
		if (dirty && state_support && (selected==kItemSave || selected==kItemLoad)) {
			snprintf(save_path, sizeof(save_path), save_path_template, slot);
			snprintf(thumb_path, sizeof(thumb_path), "%s/%s.%d.bmp", mmenu_dir, rom_file, slot);
			snprintf(txt_path, sizeof(txt_path), "%s/%s.%d.txt", mmenu_dir, rom_file, slot);
		
			save_exists = exists(save_path);
			preview_exists = save_exists && exists(thumb_path);
		}
		
		if ((Input_justPressed(kButtonB) || Input_justReleased(kButtonMenu)) && !dirty && show_setting == 0) {
			status = kStatusContinue;
			quit = 1;
		}
		else if (Input_justPressed(kButtonA)) {
			switch(selected) {
				case kItemContinue:
				if (total_discs && rom_disc!=disc) {
						status = kStatusChangeDisc;
						char* disc_path = disc_paths[disc];
						putFile(kChangeDiscPath, disc_path);
					}
					else {
						status = kStatusContinue;
					}
					quit = 1;
				break;
				
				// TODO: this code is duplicated in SaveLoad()
				case kItemSave:
				if (state_support) {
					status = kStatusSaveSlot + slot;
					SDL_Surface* preview = createThumbnail(optional_snapshot ? optional_snapshot : copy);
					SDL_RWops* out = SDL_RWFromFile(thumb_path, "wb");
					if (total_discs) {
						char* disc_path = disc_paths[disc];
						putFileAtomic(txt_path, disc_path + strlen(base_path));
					}
					SDL_SaveBMP_RW(preview, out, 1);
					SDL_FreeSurface(preview);
					putIntAtomic(slot_path, slot);
					quit = 1;
				}
				break;
				case kItemLoad:
				if (state_support) {
					if (save_exists && total_discs) {
						char slot_disc_name[256];
						getFile(txt_path, slot_disc_name, 256);
						char slot_disc_path[256];
						if (slot_disc_name[0]=='/') strcpy(slot_disc_path, slot_disc_name);
						else snprintf(slot_disc_path, sizeof(slot_disc_path), "%s%s", base_path, slot_disc_name);
						char* disc_path = disc_paths[disc];
						if (!exactMatch(slot_disc_path, disc_path)) {
							putFile(kChangeDiscPath, slot_disc_path);
						}
					}
					status = kStatusLoadSlot + slot;
					putIntAtomic(slot_path, slot);
					quit = 1;
				}
				break;
				case kItemAdvanced:
					status = kStatusOpenMenu;
					quit = 1;
				break;
				case kItemExitGame:
					status = kStatusExitGame;
					quit = 1;
				break;
			}
			if (quit) break;
		}

		unsigned long now = SDL_GetTicks();
		if (Input_anyPressed()) cancel_start = now;

		#define kChargeDelay 1000
		int battery_empty = 0;
		if (dirty || now-charge_start>=kChargeDelay) {
			int is_charging = isCharging();
			int charge = getInt("/tmp/battery");
			if (was_charging!=is_charging || was_charge!=charge) {
				was_charging = is_charging;
				was_charge = charge;
				dirty = 1;
			}
			battery_empty = isBatteryEmpty();
			charge_start = now;
		}

		if (!disable_poweroff && (battery_empty || (power_start && now-power_start>=1000) || (Input_justReleased(kButtonSleep) && GetPowerButton()))) {
			SystemRequest(kRequestPowerOff, rom_path, autosave);
			status = kStatusPowerOff;
			quit = 1;
		}
		if (Input_justPressed(kButtonSleep)) {
			power_start = now;
		}
		
		int sleep_delay = getAutosleepDelay(); // 0:never
		if (sleep_delay && now-cancel_start>=sleep_delay && preventAutosleep()) cancel_start = now;
		
		if ((sleep_delay && now-cancel_start>=sleep_delay) || Input_justReleased(kButtonSleep)) // || Input_justPressed(kButtonMenu)) 
		{
			SystemRequest(kRequestSleep, rom_path, autosave);
			cancel_start = SDL_GetTicks();
			power_start = 0;
			dirty = 1;
		}
		
		int old_setting = show_setting;
		int old_value = setting_value;
		int old_delete = state_delete;
		show_setting = 0;
		if (Input_isPressed(kButtonStart) && Input_isPressed(kButtonSelect)) {
			// buh
		}
		else if (Input_isPressed(kButtonMenu) && (Input_isPressed(kButtonVolDn) || Input_isPressed(kButtonVolUp))) {
			show_setting = 1;
			setting_value = GetBrightness();
			setting_min = MIN_BRIGHTNESS;
			setting_max = MAX_BRIGHTNESS;
		}
		else if (Input_isPressed(kButtonMenu) && old_setting == 1) {
			show_setting = 1;
			setting_value = GetBrightness();
			setting_min = MIN_BRIGHTNESS;
			setting_max = MAX_BRIGHTNESS;
		}
		else if (Input_isPressed(kButtonVolDn) || Input_isPressed(kButtonVolUp)) {
			show_setting = 2;
			setting_value = GetVolume();
			setting_min = MIN_VOLUME;
			setting_max = MAX_VOLUME;
		} else if (select_was_pressed && save_exists && state_support && selected==kItemSave) {
			// TODO: mark the current 'resume slot' as special,
			//       maybe with a different colored dot
			if (!state_delete) {
				state_delete = 1;
			}
			else if (Input_justPressed(kButtonY)) {
				if (state_delete == 2) {
					char bmp_path[256];
					state_delete = 0;
					unlink(save_path);
					save_exists = 0;
					if (preview_exists) {
						unlink(thumb_path);
						preview_exists = 0;
					}
					if (exists(txt_path)) unlink(txt_path);
					if (exists(slot_path) && slot == getInt(slot_path)) unlink(slot_path);
					snprintf(bmp_path, sizeof(bmp_path), "%s.bmp", save_path);
					if (exists(bmp_path)) unlink(bmp_path);
				} else {
					state_delete = 2;
				}
			}
		}
		else {
			state_delete = 0;
		}

		if (old_setting && !show_setting) setting_start = SDL_GetTicks();

		if (old_delete != state_delete) dirty = 1;
		else if (old_value != setting_value) dirty = 1;
		else if (!old_setting && show_setting) dirty = 1;
		else if (setting_start > 0 && SDL_GetTicks() - setting_start > 500) {
			dirty = 1;
			setting_start = 0;
		}

		if (dirty) {
			dirty = 0;
			SDL_BlitSurface(cache, NULL, screen, NULL);
			
			int group_width;
			if (show_setting) {
				group_width = GFX_blitSettingsGroup(screen, show_setting==1?0:(setting_value>0?1:2), setting_value,setting_min,setting_max);
			}
			else {
				group_width = GFX_blitHardwareGroup(screen);
			}

			// title
			int max_width = Screen.width - (2 * Screen.group.padding) - group_width - (2 * Screen.menu.title.ox);
			int title_width = title->w<max_width ? title->w : max_width;
			GFX_blitPillShape(screen, pill_dark_gray, dark_gray_rgb, Screen.group.padding, Screen.group.padding, title_width + (2 * Screen.menu.title.ox));
			SDL_BlitSurface(title, &(SDL_Rect){0,0,max_width,title->h}, screen, &(SDL_Rect){Screen.group.padding+Screen.menu.title.ox,Screen.group.padding+(Screen.group.size-title->h)/2});
			
			// list
			for (int i=0; i<kItemCount; i++) {
				char* item = items[i];
				int disabled = !state_support && (i==kItemSave || i==kItemLoad);
				int color = disabled ? -1 : 0; // disabled or white
				if (i==selected) {
					GFX_blitPillShape(screen, pill_menu, white_rgb, Screen.menu.window.x+Screen.menu.list.pill_ox, Screen.menu.list.y+(i*Screen.menu.list.line_height)-((Screen.menu.list.row_height-Screen.menu.list.line_height)/2), Screen.menu.window.width-(2*Screen.menu.list.pill_ox));
					if (!disabled) color = 1; // dark gray
				}

				GFX_blitText(screen, item, 2, Screen.menu.list.x, Screen.menu.list.y+(i*Screen.menu.list.line_height)+Screen.menu.list.oy, 0, color);

				if ((state_support && (i==kItemSave || i==kItemLoad)) || (total_discs>1 && i==kItemContinue)) {
					SDL_BlitSurface(i==selected?arrow_highlighted:arrow, NULL, screen, &(SDL_Rect){Screen.menu.window.x+Screen.menu.window.width-(arrow->w+Screen.menu.arrow.ox),Screen.menu.list.y+(i*Screen.menu.list.line_height)+Screen.menu.arrow.oy});
				}
			}

			// disc change
			if (total_discs>1 && selected==kItemContinue) {
				GFX_blitWindow(screen, Screen.menu.preview.x, Screen.menu.preview.y, Screen.menu.preview.width, Screen.menu.list.row_height+(Screen.menu.disc.oy*2), 2);
				GFX_blitText(screen, disc_name, 2, Screen.menu.preview.x+Screen.menu.disc.ox, Screen.menu.list.y+Screen.menu.list.oy, 0, 0);
			}
			// slot preview
			else if (state_support && (selected==kItemSave || selected==kItemLoad)) {
				// preview window
				SDL_Rect preview_rect = {Screen.menu.preview.x+Screen.menu.preview.inset,Screen.menu.preview.y+Screen.menu.preview.inset};
				GFX_blitWindow(screen, Screen.menu.preview.x, Screen.menu.preview.y, Screen.menu.preview.width, Screen.menu.preview.height, 2);
				
				if (preview_exists) { // has save, has preview
					SDL_Surface* preview = IMG_Load(thumb_path);
					if (!preview) printf("IMG_Load: %s\n", IMG_GetError());
					SDL_BlitSurface(preview, NULL, screen, &preview_rect);
					SDL_FreeSurface(preview);
				}
				else {
					int hw = Screen.width / 2;
					int hh = Screen.height / 2;
					SDL_FillRect(screen, &(SDL_Rect){Screen.menu.preview.x+Screen.menu.preview.inset,Screen.menu.preview.y+Screen.menu.preview.inset,hw,hh}, 0);
					if (save_exists) { // has save but no preview
						SDL_BlitSurface(no_preview, NULL, screen, &(SDL_Rect){
							Screen.menu.preview.x+Screen.menu.preview.inset+(hw-no_preview->w)/2,
							Screen.menu.preview.y+Screen.menu.preview.inset+(hh-no_preview->h)/2
						});
					}
					else { // no save
						SDL_BlitSurface(empty_slot, NULL, screen, &(SDL_Rect){
							Screen.menu.preview.x+Screen.menu.preview.inset+(hw-empty_slot->w)/2,
							Screen.menu.preview.y+Screen.menu.preview.inset+(hh-empty_slot->h)/2
						});
					}
				}

				SDL_BlitSurface(slot_overlay, NULL, screen, &preview_rect);
				SDL_BlitSurface(slot_dots, NULL, screen, &(SDL_Rect){Screen.menu.slots.x,Screen.menu.slots.y});
				SDL_BlitSurface(exists(slot_path) && slot == getInt(slot_path) ? slot_dot_resume : slot_dot_selected, NULL, screen, &(SDL_Rect){Screen.menu.slots.x+(Screen.menu.slots.ox*slot),Screen.menu.slots.y});
			}

			if (state_delete == 2) {
				GFX_blitButtonGroup(screen, (char*[]){ "Y","DELETE !", NULL }, 0);
			} else if (state_delete == 1) {
				GFX_blitButtonGroup(screen, (char*[]){ "Y","DELETE", NULL }, 0);
			}
			else {
				GFX_blitButtonGroup(screen, (char*[]){ HINT_SLEEP,GetPowerButton() && !disable_poweroff ? "POWER OFF" : "SLEEP", NULL }, 0);
			}
			// TODO: change ACT to OKAY?
			GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","ACT", NULL }, 1);
			// TODO: /can this be cached?

			SDL_Flip(screen);
		}

		// slow down to 60fps
		unsigned long frame_duration = SDL_GetTicks() - frame_start;
		#define kTargetFrameDuration 17
		if (frame_duration<kTargetFrameDuration) SDL_Delay(kTargetFrameDuration-frame_duration);
	}
	hideBattery(0);
	
	// redraw original screen before returning
	if (status!=kStatusPowerOff) {
		SDL_FillRect(screen, NULL, 0);
		SDL_BlitSurface(copy, NULL, screen, NULL);
		SDL_Flip(screen);
	}

	SDL_FreeSurface(cache);
	SDL_FreeSurface(title);
	// NOTE: copy->pixels was manually malloc'd so it must be manually freed too
	SDL_FreeSurface(copy);
	free(copy_pixels); 
	
	SDL_EnableKeyRepeat(0,0);
	
	// if (SDL_MUSTLOCK(screen)) SDL_LockSurface(screen); // fix for regba?
	for (int i=0; i<total_discs; i++) {
		free(disc_paths[i]);
	}
	
	return status;
}

int ResumeSlot(void) {
	if (!exists(kResumeSlotPath)) return -1;
	
	slot = getInt(kResumeSlotPath);
	unlink(kResumeSlotPath);

	return slot;
}

int ChangeDisc(char* disc_path) {
	if (!exists(kChangeDiscPath)) return 0;
	getFile(kChangeDiscPath, disc_path, 256);
	return 1;
}

int BatteryEmpty(void) { // picoarch then quicksaves and powers off, as when the power button is held
	return isBatteryEmpty();
}

int ShowSetting(SDL_Surface* surface, SDL_Rect* rect) { // in game, the brightness or volume as in the menu: while its keys are held and for a moment after
	static int show_setting = 0; // 1=brightness,2=volume, while held
	static int shown_setting = 0; // and for a moment after
	static unsigned long setting_start = 0;

	// keymon changes them, SDL still knows which keys are held
	Uint8* keys = SDL_GetKeyState(NULL);
	int volume_pressed = keys[MINUI_VOLDN] || keys[MINUI_VOLUP];
	int old_setting = show_setting;
	show_setting = 0;
	if (keys[MINUI_MENU] && volume_pressed) show_setting = 1;
	else if (keys[MINUI_MENU] && old_setting==1) show_setting = 1;
	else if (volume_pressed) show_setting = 2;

	unsigned long now = SDL_GetTicks();
	if (show_setting) shown_setting = show_setting;
	else if (old_setting) setting_start = now;
	else if (shown_setting && now-setting_start>500) shown_setting = 0;

	hideBattery(shown_setting!=0);
	if (!shown_setting) return 0;
	if (!surface) return 1; // only asked

	int width;
	if (shown_setting==1) width = GFX_blitSettingsGroup(surface, 0, GetBrightness(), MIN_BRIGHTNESS, MAX_BRIGHTNESS);
	else {
		int volume = GetVolume();
		width = GFX_blitSettingsGroup(surface, volume>0 ? 1 : 2, volume, MIN_VOLUME, MAX_VOLUME);
	}
	*rect = (SDL_Rect){Screen.width - Screen.group.padding - width, Screen.group.padding, width, Screen.group.size};
	return 1;
}