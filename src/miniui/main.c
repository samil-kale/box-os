#include <stdio.h>
#include <stdlib.h>
#include <SDL/SDL.h>
#include <SDL/SDL_image.h>
#include <SDL/SDL_ttf.h>
#include <msettings.h>
#include <sys/types.h>
#include <dirent.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <poll.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>

#include "../common/common.h"

///////////////////////////////////////

#define dump(msg) puts((msg));fflush(stdout);

///////////////////////////////////////

typedef struct Array {
	int count;
	int capacity;
	void** items;
} Array;

static Array* Array_new(void) {
	Array* self = malloc(sizeof(Array));
	self->count = 0;
	self->capacity = 8;
	self->items = malloc(sizeof(void*) * self->capacity);
	return self;
}
static void Array_push(Array* self, void* item) {
	if (self->count>=self->capacity) {
		self->capacity *= 2;
		self->items = realloc(self->items, sizeof(void*) * self->capacity);
	}
	self->items[self->count++] = item;
}
static void Array_unshift(Array* self, void* item) {
	if (self->count==0) return Array_push(self, item);
	Array_push(self, NULL); // ensures we have enough capacity
	for (int i=self->count-2; i>=0; i--) {
		self->items[i+1] = self->items[i];
	}
	self->items[0] = item;
}
static void* Array_pop(Array* self) {
	if (self->count==0) return NULL;
	return self->items[--self->count];
}
static void Array_free(Array* self) {
	free(self->items); 
	free(self);
}

static void StringArray_free(Array* self) {
	for (int i=0; i<self->count; i++) {
		free(self->items[i]);
	}
	Array_free(self);
}

///////////////////////////////////////

enum EntryType {
	kEntryDir,
	kEntryPak,
	kEntryRom,
};
typedef struct Entry {
	char* path;
	char* name;
	char* unique;
	int type;
	int alpha; // index in parent Directory's alphas Array, which points to the index of an Entry in its entries Array :sweat_smile:
} Entry;

static int isMameDir(char* path) {
	char emu_name[256];
	getEmuName(path, emu_name);
	return exactMatch(emu_name, "MAME");
}
static int isFbaDir(char* path) {
	char emu_name[256];
	getEmuName(path, emu_name);
	return exactMatch(emu_name, "FBA");
}

static void* libmamedb = 0;
static char* (*_mamedb_en)(char* name) = (void*)-1;
static char* getMameName(char* display_name) {
	if (_mamedb_en == (void*)-1) {
		if (!libmamedb) libmamedb = dlopen("libmamedb.so", RTLD_LAZY);
		if (libmamedb) _mamedb_en = dlsym(libmamedb, "mamedb_en");
		else _mamedb_en = 0;
	}
	if (_mamedb_en) _mamedb_en(display_name);
	trimTrailingParens(display_name); // the db names end in regions and versions too
	return display_name;
}
static char* (*_fbadb_en)(char* name) = (void*)-1;
static char* getFbaName(char* display_name) {
	if (_fbadb_en == (void*)-1) {
		if (!libmamedb) libmamedb = dlopen("libmamedb.so", RTLD_LAZY);
		if (libmamedb) _fbadb_en = dlsym(libmamedb, "fbadb_en");
		else _fbadb_en = 0;
	}
	if (_fbadb_en) _fbadb_en(display_name);
	trimTrailingParens(display_name); // the db names end in regions and versions too
	return display_name;
}

// TODO: FIX FAVORITE LOGIC !
static int readyFavoritePath2(char* rom_path, int type);
static Entry* Entry_new(char* path, int type) {
	char display_name[256];
	getDisplayName(path, display_name);
	if (isMameDir(path)) getMameName(display_name);
	else if (isFbaDir(path)) getFbaName(display_name);
	Entry* self = malloc(sizeof(Entry));
	self->path = strdup(path);
	self->name = (char*)malloc(strlen(display_name)+5);
	strcpy(self->name, display_name);
	self->unique = NULL;
	self->type = type;
	self->alpha = 0;
	if (readyFavoritePath2(path, type) != -1) {
		strcat(self->name, " \xE2\x98\x85");
	}
	return self;
}
static void Entry_free(Entry* self) {
	free(self->path);
	free(self->name);
	if (self->unique) free(self->unique);
	free(self);
}

static int EntryArray_sortEntry(const void* a, const void* b) {
	Entry* item1 = *(Entry**)a;
	Entry* item2 = *(Entry**)b;
	return strcasecmp(item1->name, item2->name);
}
static void EntryArray_sort(Array* self) {
	qsort(self->items, self->count, sizeof(void*), EntryArray_sortEntry);
}

static void EntryArray_free(Array* self) {
	for (int i=0; i<self->count; i++) {
		Entry_free(self->items[i]);
	}
	Array_free(self);
}

///////////////////////////////////////

#define kIntArrayMax 27
typedef struct IntArray {
	int count;
	int items[kIntArrayMax];
} IntArray;
static IntArray* IntArray_new(void) {
	IntArray* self = malloc(sizeof(IntArray));
	self->count = 0;
	memset(self->items, 0, sizeof(int) * kIntArrayMax);
	return self;
}
static void IntArray_push(IntArray* self, int i) {
	self->items[self->count++] = i;
}
static void IntArray_free(IntArray* self) {
	free(self);
}

///////////////////////////////////////

typedef struct Directory {
	char* path;
	char* name;
	Array* entries;
	IntArray* alphas;
	int has_covers;
	// rendering
	int selected;
	int start;
	int end;
} Directory;

static int getIndexChar(char* str) {
	char i = 0;
	char c = tolower(str[0]);
	if (c>='a' && c<='z') i = (c-'a')+1;
	return i;
}

static void getUniqueName(Entry* entry, char* out_name) {
	char emu_tag[256];
	getEmuName(entry->path, emu_tag);
	
	char *tmp;
	strcpy(out_name, entry->name);
	tmp = out_name + strlen(out_name);
	strcpy(tmp, " (");
	tmp = out_name + strlen(out_name);
	strcpy(tmp, emu_tag);
	tmp = out_name + strlen(out_name);
	strcpy(tmp, ")");
}

static void Directory_index(Directory* self) {
	int skip_index = exactMatch(Paths.fauxFavDir, self->path) || exactMatch(Paths.fauxRecentDir, self->path) || prefixMatch(Paths.collectionsDir, self->path); // not alphabetized
	
	Entry* prior = NULL;
	int alpha = -1;
	int index = 0;
	for (int i=0; i<self->entries->count; i++) {
		Entry* entry = self->entries->items[i];
		if (prior!=NULL && exactMatch(prior->name, entry->name)) {
			if (prior->unique) free(prior->unique);
			if (entry->unique) free(entry->unique);
			
			char* prior_filename = strrchr(prior->path, '/')+1;
			char* entry_filename = strrchr(entry->path, '/')+1;
			if (exactMatch(prior_filename, entry_filename)) {
				char prior_unique[256];
				char entry_unique[256];
				getUniqueName(prior, prior_unique);
				getUniqueName(entry, entry_unique);
				
				prior->unique = strdup(prior_unique);
				entry->unique = strdup(entry_unique);
			}
			else {
				prior->unique = strdup(prior_filename);
				entry->unique = strdup(entry_filename);
			}
		}

		if (!skip_index) {
			int a = getIndexChar(entry->name);
			if (a!=alpha) {
				index = self->alphas->count;
				IntArray_push(self->alphas, i);
				alpha = a;
			}
			entry->alpha = index;
		}
		
		prior = entry;
	}
}

static void getCoverPath(Entry* entry, char* cover_path) { // <rom dir>/imgs/<rom name without extension>.png
	char dir_path[256];
	strcpy(dir_path, entry->path);
	char* name = strrchr(dir_path, '/');
	name[0] = '\0';
	name += 1;
	if (entry->type==kEntryRom) {
		char* tmp = strrchr(name, '.');
		if (tmp) tmp[0] = '\0';
	}
	snprintf(cover_path, 256, "%s/%s/%s.png", dir_path, kCoverDir, name);
}
static int hasCovers(Array* entries) { // a cover folder next to any entry
	char cover_dir[256];
	char prior_dir[256] = "";
	for (int i=0; i<entries->count; i++) {
		Entry* entry = entries->items[i];
		strcpy(cover_dir, entry->path);
		char* tmp = strrchr(cover_dir, '/');
		tmp[0] = '\0';
		if (exactMatch(cover_dir, prior_dir)) continue;
		strcpy(prior_dir, cover_dir);
		snprintf(tmp, sizeof(cover_dir) - (tmp - cover_dir), "/%s", kCoverDir);
		if (exists(cover_dir)) return 1;
	}
	return 0;
}

static Array* getRoot(void);
static Array* getRecents(void);
static Array* getFavorites(void);
static Array* getCollection(char* path);
static Array* getDiscs(char* path);
static Array* getEntries(char* path);

static Directory* Directory_new(char* path, int selected) {
	char display_name[256];
	getDisplayName(path, display_name);
	
	Directory* self = malloc(sizeof(Directory));
	self->path = strdup(path);
	self->name = strdup(display_name);
	if (exactMatch(path, Paths.rootDir)) {
		self->entries = getRoot();
	}
	else if (exactMatch(path, Paths.fauxRecentDir)) {
		self->entries = getRecents();
	}
	else if (exactMatch(path, Paths.fauxFavDir)){
		self->entries = getFavorites();
	}
	else if (!exactMatch(path, Paths.collectionsDir) && prefixMatch(Paths.collectionsDir, path)) {
		self->entries = getCollection(path);
	}
	else if (suffixMatch(".m3u", path)) {
		self->entries = getDiscs(path);
	}
	else {
		self->entries = getEntries(path);
	}
	self->alphas = IntArray_new();
	self->has_covers = hasCovers(self->entries);
	self->selected = selected;
	Directory_index(self);
	return self;
}
static void Directory_free(Directory* self) {
	free(self->path);
	free(self->name);
	EntryArray_free(self->entries);
	IntArray_free(self->alphas);
	free(self);
}

static void DirectoryArray_pop(Array* self) {
	Directory_free(Array_pop(self));
}
static void DirectoryArray_free(Array* self) {
	for (int i=0; i<self->count; i++) {
		Directory_free(self->items[i]);
	}
	Array_free(self);
}

///////////////////////////////////////

typedef struct Recent {
	char* path; // NOTE: this is without the Paths.rootDir prefix!
	int available;
} Recent;
typedef struct Favorite {
	char* path; // NOTE: this is without the Paths.rootDir prefix!
	int available;
} Favorite;
static int hasEmu(char* emu_name);
static Recent* Recent_new(char* path) {
	Recent* self = malloc(sizeof(Recent));

	char sd_path[256]; // only need to get emu name
	snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, path);

	char emu_name[256];
	getEmuName(sd_path, emu_name);
	
	self->path = strdup(path);
	self->available = hasEmu(emu_name);
	return self;
}
static Favorite* Favorite_new(char* path) {
	Favorite* self = malloc(sizeof(Favorite));

	char sd_path[256]; // only need to get emu name
	snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, path);

	char emu_name[256];
	getEmuName(sd_path, emu_name);
	
	self->path = strdup(path);
	self->available = hasEmu(emu_name);
	return self;
}
static void Recent_free(Recent* self) {
	free(self->path);
	free(self);
}
static void Favorite_free(Favorite* self) {
	free(self->path);
	free(self);
}
static int RecentArray_indexOf(Array* self, char* str) {
	for (int i=0; i<self->count; i++) {
		Recent* item = self->items[i];
		if (exactMatch(item->path, str)) return i;
	}
	return -1;
}
static int FavoriteArray_indexOf(Array* self, char* str) {
	for (int i=0; i<self->count; i++) {
		Favorite* item = self->items[i];
		if (exactMatch(item->path, str)) return i;
	}
	return -1;
}
static void RecentArray_free(Array* self) {
	for (int i=0; i<self->count; i++) {
		Recent_free(self->items[i]);
	}
	Array_free(self);
}
static void FavoriteArray_free(Array* self) {
	for (int i=0; i<self->count; i++) {
		Favorite_free(self->items[i]);
	}
	Array_free(self);
}

///////////////////////////////////////

static Directory* top;
static Array* stack; // DirectoryArray
static Array* recents; // RecentArray
static Array* favorites; //FavoriteArray

static int can_fav = 0;
static int can_unfav = 0;
static int is_simple = 0;
static int quit = 0;
static int can_resume = 0;
static int should_resume = 0; // set to 1 on kButtonResume but only if can_resume==1
static char slot_path[256];

static int restore_depth = -1;
static int restore_relative = -1;
static int restore_selected = 0;
static int restore_start = 0;
static int restore_end = 0;

///////////////////////////////////////

#define kMaxRecents 21 // a multiple of all menu rows
static void saveRecents(void) {
	FILE* file = fopen(Paths.recentPath, "w");
	if (file) {
		for (int i=0; i<recents->count; i++) {
			Recent* recent = recents->items[i];
			fputs(recent->path, file);
			putc('\n', file);
		}
		fclose(file);
	}
}
static void addRecent(char* path) {
	path += strlen(Paths.rootDir); // makes paths platform agnostic
	int id = RecentArray_indexOf(recents, path);
	if (id==-1) { // add
		while (recents->count>=kMaxRecents) {
			Recent_free(Array_pop(recents));
		}
		Array_unshift(recents, Recent_new(path));
	}
	else if (id>0) { // bump to top
		for (int i=id; i>0; i--) {
			void* tmp = recents->items[i-1];
			recents->items[i-1] = recents->items[i];
			recents->items[i] = tmp;
		}
	}
	saveRecents();
}

static int favHasM3u(char* rom_path, char* m3u_path) {
	char* tmp;

	strcpy(m3u_path, rom_path);
	char dir_name[256];
	tmp = strrchr(m3u_path, '/');
	strcpy(dir_name, tmp);

	char buffer[256];
	snprintf(buffer, sizeof(buffer), "%s%s%s", m3u_path, dir_name, ".m3u");
	strcpy(m3u_path, buffer);

	return exists(m3u_path);
}

#define kMaxFavorites 63 // a multiple of all menu rows
static void saveFavorites(void) {
	FILE* file = fopen(Paths.favPath, "w");
	if (file) {
		for (int i=0; i<favorites->count; i++) {
			Favorite* favorite = favorites->items[i];
			fputs(favorite->path, file);
			putc('\n', file);
		}
		fclose(file);
	}
}

static int editFavorite(char* path) {
	char sd_path[256];
	strcpy(sd_path, path);
	
	char m3u_path[256];
	int has_m3u = favHasM3u(sd_path, m3u_path);
	
	char str[12];
	snprintf(str, sizeof(str), "%d", has_m3u);
	
	char favorite_path[256];
	strcpy(favorite_path, has_m3u ? m3u_path : sd_path);
	
	if (prefixMatch(Paths.rootDir, favorite_path)){
		memmove(favorite_path, favorite_path+11, strlen(favorite_path) - 10);
	}

	int added = 0;
	int id = FavoriteArray_indexOf(favorites, favorite_path);
	if (id==-1 && favorites->count<kMaxFavorites) { // add
		Array_push(favorites, Favorite_new(favorite_path));
		added = 1;
	}
	else if (id>=0) { // bump to bottom and pop
		for (int i=id; i<favorites->count-1; i++) {
			void* tmp = favorites->items[i+1];
			favorites->items[i+1] = favorites->items[i];
			favorites->items[i] = tmp;
		}
		Favorite_free(Array_pop(favorites));
	}
	saveFavorites();
	return added;
}

static int hasEmu(char* emu_name) {
	// if (exactMatch(emu_name, "PAK")) return 1;
	char pak_path[256];
	snprintf(pak_path, sizeof(pak_path), "%s/Emus/%s.pak/launch.sh", Paths.paksDir, emu_name);
	if (exists(pak_path)) return 1;

	snprintf(pak_path, sizeof(pak_path), "%s/Emus/%s.pak/launch.sh", Paths.rootDir, emu_name);
	return exists(pak_path);
}
static void getEmuPath(char* emu_name, char* pak_path) {
	snprintf(pak_path, 256, "%s/Emus/%s.pak/launch.sh", Paths.rootDir, emu_name);
	if (exists(pak_path)) return;
	snprintf(pak_path, 256, "%s/Emus/%s.pak/launch.sh", Paths.paksDir, emu_name);
}
static int hasCue(char* dir_path, char* cue_path) { // NOTE: dir_path not rom_path
	char* tmp = strrchr(dir_path, '/') + 1; // folder name
	snprintf(cue_path, 256, "%s/%s.cue", dir_path, tmp);
	return exists(cue_path);
}
static int hasM3u(char* rom_path, char* m3u_path) { // NOTE: rom_path not dir_path
	char* tmp;
	
	strcpy(m3u_path, rom_path);
	tmp = strrchr(m3u_path, '/') + 1;
	tmp[0] = '\0';
	
	// path to parent directory
	char base_path[256];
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
	
	return exists(m3u_path);
}

static int hasRecents(void) {
	int has = 0;
	
	Array* parent_paths = Array_new();
	if (exists(kChangeDiscPath)) {
		char sd_path[256];
		getFile(kChangeDiscPath, sd_path, 256);
		if (exists(sd_path)) {
			char* disc_path = sd_path + strlen(Paths.rootDir); // makes path platform agnostic
			Recent* recent = Recent_new(disc_path);
			if (recent->available) has += 1;
			Array_push(recents, recent);
		
			char parent_path[256];
			strcpy(parent_path, disc_path);
			char* tmp = strrchr(parent_path, '/') + 1;
			tmp[0] = '\0';
			Array_push(parent_paths, strdup(parent_path));
		}
		unlink(kChangeDiscPath);
	}
	
	FILE* file = fopen(Paths.recentPath, "r"); // newest at top
	if (file) {
		char line[256];
		while (fgets(line,256,file)!=NULL) {
			normalizeNewline(line);
			trimTrailingNewlines(line);
			if (strlen(line)==0) continue; // skip empty lines
			
			char sd_path[256];
			snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, line);
			if (exists(sd_path)) {
				if (recents->count<kMaxRecents) {
					// this logic replaces an existing disc from a multi-disc game with the last used
					char m3u_path[256];
					if (hasM3u(sd_path, m3u_path)) { // TODO: this might tank launch speed
						char parent_path[256];
						strcpy(parent_path, line);
						char* tmp = strrchr(parent_path, '/') + 1;
						tmp[0] = '\0';
						
						int found = 0;
						for (int i=0; i<parent_paths->count; i++) {
							char* path = parent_paths->items[i];
							if (prefixMatch(path, parent_path)) {
								found = 1;
								break;
							}
						}
						if (found) continue;
						
						Array_push(parent_paths, strdup(parent_path));
					}
					Recent* recent = Recent_new(line);
					if (recent->available) has += 1;
					Array_push(recents, recent);
				}
			}
		}
		fclose(file);
	}
	
	saveRecents();
	
	StringArray_free(parent_paths);
	return has>0;
}

static int hasFavorites(void) {
	int has = 0;
	
	Array* parent_paths = Array_new();
	if (exists(kChangeDiscPath)) {
		char sd_path[256];
		getFile(kChangeDiscPath, sd_path, 256);
		if (exists(sd_path)) {
			char* disc_path = sd_path + strlen(Paths.rootDir); // makes path platform agnostic
			Favorite* favorite = Favorite_new(disc_path);
			if (favorite->available) has += 1;
			Array_push(favorites, favorite);
		
			char parent_path[256];
			strcpy(parent_path, disc_path);
			char* tmp = strrchr(parent_path, '/') + 1;
			tmp[0] = '\0';
			Array_push(parent_paths, strdup(parent_path));
		}
		unlink(kChangeDiscPath);
	}
	
	FILE* file = fopen(Paths.favPath, "r"); // newest at top
	if (file) {
		char line[256];
		while (fgets(line,256,file)!=NULL) {
			normalizeNewline(line);
			trimTrailingNewlines(line);
			if (strlen(line)==0) continue; // skip empty lines
			
			char sd_path[256];
			snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, line);
			if (exists(sd_path)) {
				if (favorites->count<kMaxFavorites) {
					// this logic replaces an existing disc from a multi-disc game with the last used
					char m3u_path[256];
					if (hasM3u(sd_path, m3u_path)) { // TODO: this might tank launch speed
						char parent_path[256];
						strcpy(parent_path, line);
						char* tmp = strrchr(parent_path, '/') + 1;
						tmp[0] = '\0';
						
						int found = 0;
						for (int i=0; i<parent_paths->count; i++) {
							char* path = parent_paths->items[i];
							if (prefixMatch(path, parent_path)) {
								found = 1;
								break;
							}
						}
						if (found) continue;
						
						Array_push(parent_paths, strdup(parent_path));
					}
					Favorite* favorite = Favorite_new(line);
					if (favorite->available) has += 1;
					Array_push(favorites, favorite);
				}
			}
		}
		fclose(file);
	}
	
	saveFavorites();
	
	StringArray_free(parent_paths);
	return has>0;
}

static int hasCollections(void) {
	int has = 0;
	if (!exists(Paths.collectionsDir)) return has;
	
	DIR *dh = opendir(Paths.collectionsDir);
	struct dirent *dp;
	while((dp = readdir(dh)) != NULL) {
		if (hide(dp->d_name)) continue;
		has = 1;
		break;
	}
	closedir(dh);
	return has;
}
static int hasRoms(char* dir_name) {
	int has = 0;
	char emu_name[256];
	char rom_path[256];

	getEmuName(dir_name, emu_name);
	
	// check for emu pak
	if (!hasEmu(emu_name)) return has;
	
	// check for at least one non-hidden file (we're going to assume it's a rom)
	snprintf(rom_path, sizeof(rom_path), "%s/%s/", Paths.romsDir, dir_name);
	DIR *dh = opendir(rom_path);
	if (dh!=NULL) {
		struct dirent *dp;
		while((dp = readdir(dh)) != NULL) {
			if (hide(dp->d_name)) continue;
			has = 1;
			break;
		}
		closedir(dh);
	}
	// if (!has) printf("No roms for %s!\n", dir_name);
	return has;
}
static Array* getRoot(void) {
	Array* root = Array_new();

	if (hasRecents()) Array_push(root, Entry_new(Paths.fauxRecentDir, kEntryDir));

	if (hasFavorites()) Array_push(root, Entry_new(Paths.fauxFavDir, kEntryDir));

	DIR *dh;

	Array* entries = Array_new();
	dh = opendir(Paths.romsDir);
	if (dh!=NULL) {
		struct dirent *dp;
		char* tmp;
		char full_path[256];
		snprintf(full_path, sizeof(full_path), "%s/", Paths.romsDir);
		tmp = full_path + strlen(full_path);
		Array* emus = Array_new();
		while((dp = readdir(dh)) != NULL) {
			if (hide(dp->d_name)) continue;
			if (hasRoms(dp->d_name)) {
				strcpy(tmp, dp->d_name);
				Array_push(emus, Entry_new(full_path, kEntryDir));
			}
		}
		EntryArray_sort(emus);
		Entry* prev_entry = NULL;
		for (int i=0; i<emus->count; i++) {
			Entry* entry = emus->items[i];
			if (prev_entry!=NULL) {
				if (exactMatch(prev_entry->name, entry->name)) {
					Entry_free(entry);
					continue;
				}
			}
			Array_push(entries, entry);
			prev_entry = entry;
		}
		Array_free(emus); // just free the array part, entries now owns emus entries
		closedir(dh);
	}

	if (hasCollections()) {
		if (entries->count) Array_push(root, Entry_new(Paths.collectionsDir, kEntryDir));
		else { // no visible systems, promote collections to root
			dh = opendir(Paths.collectionsDir);
			if (dh!=NULL) {
				struct dirent *dp;
				char* tmp;
				char full_path[256];
				snprintf(full_path, sizeof(full_path), "%s/", Paths.collectionsDir);
				tmp = full_path + strlen(full_path);
				Array* collections = Array_new();
				while((dp = readdir(dh)) != NULL) {
					if (hide(dp->d_name)) continue;
					strcpy(tmp, dp->d_name);
					Array_push(collections, Entry_new(full_path, kEntryDir)); // yes, collections are fake directories
				}
				EntryArray_sort(collections);
				for (int i=0; i<collections->count; i++) {
					Array_push(entries, collections->items[i]);
				}
				Array_free(collections); // just free the array part, entries now owns collections entries
				closedir(dh);
			}
		}
	}

	// add systems to root
	for (int i=0; i<entries->count; i++) {
		Array_push(root, entries->items[i]);
	}
	Array_free(entries); // root now owns entries' entries

	char tools_path[256];
	snprintf(tools_path, sizeof(tools_path), "%s/Tools", Paths.rootDir);
	if (!is_simple && exists(tools_path)) Array_push(root, Entry_new(tools_path, kEntryDir));

	return root;
}
static Array* getRecents(void) {
	Array* entries = Array_new();
	for (int i=0; i<recents->count; i++) {
		Recent* recent = recents->items[i];
		if (!recent->available) continue;
		
		char sd_path[256];
		snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, recent->path);
		int type = suffixMatch(".pak", sd_path) ? kEntryPak : kEntryRom; // ???
		Array_push(entries, Entry_new(sd_path, type));
	}
	return entries;
}
static Array* getFavorites(void) {
	Array* entries = Array_new();
	for (int i=0; i<favorites->count; i++) {
		Favorite* favorite = favorites->items[i];
		if (!favorite->available) continue;
		
		char sd_path[256];
		snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, favorite->path);
		int type = suffixMatch(".pak", sd_path) ? kEntryPak : kEntryRom; // ???
		Array_push(entries, Entry_new(sd_path, type));
	}
	return entries;
}
static Array* getCollection(char* path) {
	Array* entries = Array_new();
	FILE* file = fopen(path, "r");
	if (file) {
		char line[256];
		while (fgets(line,256,file)!=NULL) {
			normalizeNewline(line);
			trimTrailingNewlines(line);
			if (strlen(line)==0) continue; // skip empty lines
			
			char sd_path[256];
			snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, line);
			if (exists(sd_path)) {
				int type = suffixMatch(".pak", sd_path) ? kEntryPak : kEntryRom; // ???
				Array_push(entries, Entry_new(sd_path, type));
				
				// char emu_name[256];
				// getEmuName(sd_path, emu_name);
				// if (hasEmu(emu_name)) {
					// Array_push(entries, Entry_new(sd_path, kEntryRom));
				// }
			}
		}
		fclose(file);
	}
	return entries;
}
static Array* getDiscs(char* path){
	
	// TODO: does path have Paths.rootDir prefix?
	
	Array* entries = Array_new();
	
	char base_path[256];
	strcpy(base_path, path);
	char* tmp = strrchr(base_path, '/') + 1;
	tmp[0] = '\0';
	
	// TODO: limit number of discs supported (to 9?)
	FILE* file = fopen(path, "r");
	if (file) {
		char line[256];
		int disc = 0;
		while (fgets(line,256,file)!=NULL) {
			normalizeNewline(line);
			trimTrailingNewlines(line);
			if (strlen(line)==0) continue; // skip empty lines
			
			char disc_path[256];
			snprintf(disc_path, sizeof(disc_path), "%s%s", base_path, line);
						
			if (exists(disc_path)) {
				disc += 1;
				Entry* entry = Entry_new(disc_path, kEntryRom);
				free(entry->name);
				char name[16];
				snprintf(name, sizeof(name), "Disc %i", disc);
				entry->name = strdup(name);
				Array_push(entries, entry);
			}
		}
		fclose(file);
	}
	return entries;
}
static int getFirstDisc(char* m3u_path, char* disc_path) { // based on getDiscs() natch
	int found = 0;

	char base_path[256];
	strcpy(base_path, m3u_path);
	char* tmp = strrchr(base_path, '/') + 1;
	tmp[0] = '\0';
	
	FILE* file = fopen(m3u_path, "r");
	if (file) {
		char line[256];
		while (fgets(line,256,file)!=NULL) {
			normalizeNewline(line);
			trimTrailingNewlines(line);
			if (strlen(line)==0) continue; // skip empty lines
			
			snprintf(disc_path, 256, "%s%s", base_path, line);
						
			if (exists(disc_path)) found = 1;
			break;
		}
		fclose(file);
	}
	return found;
}

static void addEntries(Array* entries, char* path) {
	DIR *dh = opendir(path);
	if (dh!=NULL) {
		struct dirent *dp;
		char* tmp;
		char full_path[256];
		snprintf(full_path, sizeof(full_path), "%s/", path);
		tmp = full_path + strlen(full_path);
		while((dp = readdir(dh)) != NULL) {
			if (hide(dp->d_name)) continue;
			strcpy(tmp, dp->d_name);
			int is_dir = dp->d_type==DT_DIR;
			int type;
			if (is_dir) {
				// TODO: this should make sure launch.sh exists
				if (suffixMatch(".pak", dp->d_name)) {
					type = kEntryPak;
				}
				else {
					type = kEntryDir;
				}
			}
			else {
				if (prefixMatch(Paths.collectionsDir, full_path)) {
					type = kEntryDir; // :shrug:
				}
				else {
					type = kEntryRom;
				}
			}
			Array_push(entries, Entry_new(full_path, type));
		}
		closedir(dh);
	}
}

static int isConsoleDir(char* path) {
	char* tmp;
	char parent_dir[256];
	strcpy(parent_dir, path);
	tmp = strrchr(parent_dir, '/');
	tmp[0] = '\0';
	
	return exactMatch(parent_dir, Paths.romsDir);
}

static Array* getEntries(char* path){
	Array* entries = Array_new();

	if (isConsoleDir(path)) { // top-level console folder, might collate
		char collated_path[256];
		strcpy(collated_path, path);
		char* tmp = strrchr(collated_path, '(');
		if (tmp) {
			tmp[1] = '\0'; // 1 because we want to keep the opening parenthesis to avoid collating "Game Boy Color" and "Game Boy Advance" into "Game Boy"

			DIR *dh = opendir(Paths.romsDir);
			if (dh!=NULL) {
				struct dirent *dp;
				char full_path[256];
				snprintf(full_path, sizeof(full_path), "%s/", Paths.romsDir);
				tmp = full_path + strlen(full_path);
				// while loop so we can collate paths, see above
				while((dp = readdir(dh)) != NULL) {
					if (hide(dp->d_name)) continue;
					if (dp->d_type!=DT_DIR) continue;
					strcpy(tmp, dp->d_name);
				
					if (!prefixMatch(collated_path, full_path)) continue;
					addEntries(entries, full_path);
				}
				closedir(dh);
			}
		}
	}
	else addEntries(entries, path); // just a subfolder
	
	EntryArray_sort(entries);
	return entries;
}

///////////////////////////////////////

static void queueNext(char* cmd) {
	putFile("/tmp/next", cmd);
	quit = 1;
}
static char* escapeSingleQuotes(char* str) {
	// based on https://stackoverflow.com/a/31775567/145965
	int replaceString(char *line, const char *search, const char *replace) {
	   char *sp; // start of pattern
	   if ((sp = strstr(line, search)) == NULL) {
	      return 0;
	   }
	   int count = 1;
	   int sLen = strlen(search);
	   int rLen = strlen(replace);
	   if (sLen > rLen) {
	      // move from right to left
	      char *src = sp + sLen;
	      char *dst = sp + rLen;
	      while((*dst = *src) != '\0') { dst++; src++; }
	   } else if (sLen < rLen) {
	      // move from left to right
	      int tLen = strlen(sp) - sLen;
	      char *stop = sp + rLen;
	      char *src = sp + sLen + tLen;
	      char *dst = sp + rLen + tLen;
	      while(dst >= stop) { *dst = *src; dst--; src--; }
	   }
	   memcpy(sp, replace, rLen);
	   count += replaceString(sp + rLen, search, replace);
	   return count;
	}
	replaceString(str, "'", "'\\''");
	return str;
}

///////////////////////////////////////

static void readyResumePath(char* rom_path, int type) {
	char* tmp;
	can_resume = 0;
	char path[256];
	strcpy(path, rom_path);
	
	if (!prefixMatch(Paths.romsDir, path)) return;
	
	char auto_path[256];
	if (type==kEntryDir) {
		if (!hasCue(path, auto_path)) { // no cue?
			tmp = strrchr(auto_path, '.') + 1; // extension
			strcpy(tmp, "m3u"); // replace with m3u
			if (!exists(auto_path)) return; // no m3u
		}
		strcpy(path, auto_path); // cue or m3u if one exists
	}
	
	if (!suffixMatch(".m3u", path)) {
		char m3u_path[256];
		if (hasM3u(path, m3u_path)) {
			// change path to m3u path
			strcpy(path, m3u_path);
		}
	}
	
	char emu_name[256];
	getEmuName(path, emu_name);
	
	char rom_file[256];
	tmp = strrchr(path, '/') + 1;
	strcpy(rom_file, tmp);
	
	snprintf(slot_path, sizeof(slot_path), "%s/.mmenu/%s/%s.txt", Paths.userdataDir, emu_name, rom_file); // /.userdata/.mmenu/<EMU>/<romname>.ext.txt
	
	can_resume = exists(slot_path);
}
static void readyResume(Entry* entry) {
	readyResumePath(entry->path, entry->type);
}

static int readyFavoritePath2(char* rom_path, int type) {
	char* tmp;
	can_fav = 0;
	can_unfav = 0;
	char path[256];
	strcpy(path, rom_path);

	if (!prefixMatch(Paths.romsDir, path)) return -1;

	char auto_path[256];
	if (type==kEntryDir) {
		if (!hasCue(path, auto_path)) { // no cue?
			tmp = strrchr(auto_path, '.') + 1; // extension
			strcpy(tmp, "m3u"); // replace with m3u
			if (!exists(auto_path)) return -1; // no m3u
		}
		strcpy(path, auto_path); // cue or m3u if one exists
	}

	if (!suffixMatch(".m3u", path)) {
		char m3u_path[256];
		if (hasM3u(path, m3u_path)) {
			// change path to m3u path
			strcpy(path, m3u_path);
		}
	}
	//get rid of /mnt/SDCARD, is okay because of prefix match up top
	memmove(path, path+11, strlen(path) - 10);

	return FavoriteArray_indexOf(favorites, path);
}

static void readyFavoritePath(char* rom_path, int type) {
	char* tmp;
	can_fav = 0;
	can_unfav = 0;
	char path[256];
	strcpy(path, rom_path);
	
	if (!prefixMatch(Paths.romsDir, path)) return;
	
	char auto_path[256];
	if (type==kEntryDir) {
		if (!hasCue(path, auto_path)) { // no cue?
			tmp = strrchr(auto_path, '.') + 1; // extension
			strcpy(tmp, "m3u"); // replace with m3u
			if (!exists(auto_path)) return; // no m3u
		}
		strcpy(path, auto_path); // cue or m3u if one exists
	}
	
	if (!suffixMatch(".m3u", path)) {
		char m3u_path[256];
		if (hasM3u(path, m3u_path)) {
			// change path to m3u path
			strcpy(path, m3u_path);
		}
	}
	//get rid of /mnt/SDCARD, is okay because of prefix match up top
	memmove(path, path+11, strlen(path) - 10);
	
	int id = FavoriteArray_indexOf(favorites, path);
	if (id==-1) {
		can_fav = 1;
		can_unfav = 0;
	}
	else if (id>=0) {
		can_fav = 0;
		can_unfav = 1;
	}
}
static void readyFavorite(Entry* entry) {
	readyFavoritePath(entry->path, entry->type);
}

static void saveLast(char* path);
static void loadLast(void);

static int autoResume(void) {
	// NOTE: bypasses recents

	if (!exists(kAutoResumePath)) return 0;
	
	char path[256];
	getFile(kAutoResumePath, path, 256);
	unlink(kAutoResumePath);
	sync();
	
	// make sure rom still exists
	char sd_path[256];
	snprintf(sd_path, sizeof(sd_path), "%s%s", Paths.rootDir, path);
	if (!exists(sd_path)) return 0;
	
	// make sure emu still exists
	char emu_name[256];
	getEmuName(sd_path, emu_name);
	
	char emu_path[256];
	getEmuPath(emu_name, emu_path);
	
	if (!exists(emu_path)) return 0;
	
	// putFile(kLastPath, Paths.fauxRecentDir); // saveLast() will crash here because top is NULL

	char cmd[256];
	snprintf(cmd, sizeof(cmd), "'%s' '%s'", escapeSingleQuotes(emu_path), escapeSingleQuotes(sd_path));
	putFile(kResumeSlotPath, kAutoResumeSlot);
	queueNext(cmd);
	return 1;
}

static void openPak(char* path) {
	// NOTE: escapeSingleQuotes() modifies the passed string 
	// so we need to save the path before we call that
	// if (prefixMatch(Paths.romsDir, path)) {
	// 	addRecent(path);
	// }
	saveLast(path);
	
	char cmd[256];
	snprintf(cmd, sizeof(cmd), "'%s/launch.sh'", escapeSingleQuotes(path));
	queueNext(cmd);
}
static void openRom(char* path, char* last) {
	char sd_path[256];
	strcpy(sd_path, path);
	
	char m3u_path[256];
	int has_m3u = hasM3u(sd_path, m3u_path);
	
	char recent_path[256];
	strcpy(recent_path, has_m3u ? m3u_path : sd_path);
	
	if (has_m3u && suffixMatch(".m3u", sd_path)) {
		getFirstDisc(m3u_path, sd_path);
	}

	char emu_name[256];
	getEmuName(sd_path, emu_name);

	if (should_resume) {
		char slot[16];
		getFile(slot_path, slot, 16);
		putFile(kResumeSlotPath, slot);
		should_resume = 0;

		if (has_m3u) {
			char rom_file[256];
			strcpy(rom_file, strrchr(m3u_path, '/') + 1);
			
			// get disc for state
			char disc_path_path[256];
			snprintf(disc_path_path, sizeof(disc_path_path), "%s/.mmenu/%s/%s.%s.txt", Paths.userdataDir, emu_name, rom_file, slot); // /.userdata/.mmenu/<EMU>/<romname>.ext.0.txt

			if (exists(disc_path_path)) {
				// switch to disc path
				char disc_path[256];
				getFile(disc_path_path, disc_path, 256);
				if (disc_path[0]=='/') strcpy(sd_path, disc_path); // absolute
				else { // relative
					strcpy(sd_path, m3u_path);
					char* tmp = strrchr(sd_path, '/') + 1;
					strcpy(tmp, disc_path);
				}
			}
		}
	}
	else putInt(kResumeSlotPath,8); // resume hidden default state
	
	char emu_path[256];
	getEmuPath(emu_name, emu_path);
	
	// NOTE: escapeSingleQuotes() modifies the passed string 
	// so we need to save the path before we call that
	addRecent(recent_path);
	saveLast(last==NULL ? sd_path : last);
	
	char cmd[256];
	snprintf(cmd, sizeof(cmd), "'%s' '%s'", escapeSingleQuotes(emu_path), escapeSingleQuotes(sd_path));
	queueNext(cmd);
}
static void openDirectory(char* path, int auto_launch) {
	char auto_path[256];
	if (hasCue(path, auto_path) && auto_launch) {
		openRom(auto_path, path);
		return;
	}

	char m3u_path[256];
	strcpy(m3u_path, auto_path);
	char* tmp = strrchr(m3u_path, '.') + 1; // extension
	strcpy(tmp, "m3u"); // replace with m3u
	if (exists(m3u_path) && auto_launch) {
		auto_path[0] = '\0';
		if (getFirstDisc(m3u_path, auto_path)) {
			openRom(auto_path, path);
			return;
		}
		// TODO: doesn't handle empty m3u files
	}
	
	int selected = 0;
	int start = selected;
	int end = 0;
	if (top && top->entries->count>0) {
		if (restore_depth==stack->count && top->selected==restore_relative) {
			selected = restore_selected;
			start = restore_start;
			end = restore_end;
		}
	}
	
	top = Directory_new(path, selected);
	top->start = start;
	top->end = end ? end : ((top->entries->count<Screen.main.list.row_count) ? top->entries->count : Screen.main.list.row_count);

	Array_push(stack, top);
}
static void closeDirectory(void) {
	restore_selected = top->selected;
	restore_start = top->start;
	restore_end = top->end;
	DirectoryArray_pop(stack);
	restore_depth = stack->count;
	top = stack->items[stack->count-1];
	restore_relative = top->selected;
}

static void Entry_open(Entry* self) {
	if (self->type==kEntryRom) {
		char *last = NULL;
		char last_path[256]; // outside the if, openRom() uses it
		if (prefixMatch(Paths.collectionsDir, top->path) || exactMatch(Paths.fauxFavDir, top->path)) {
			char* tmp;
			char filename[256];
			
			tmp = strrchr(self->path, '/');
			if (tmp) strcpy(filename, tmp+1);
			
			snprintf(last_path, sizeof(last_path), "%s/%s", top->path, filename);
			last = last_path;
		}
		openRom(self->path, last);
	}
	else if (self->type==kEntryPak) {
		openPak(self->path);
	}
	else if (self->type==kEntryDir) {
		openDirectory(self->path, 1);
	}
}

///////////////////////////////////////

static void saveLast(char* path) {
	// special case for recently played
	// fav temp fix
	if (exactMatch(top->path, Paths.fauxRecentDir) || exactMatch(top->path, Paths.fauxFavDir)) {
		// NOTE: that we don't have to save the file because
		// your most recently played game will always be at
		// the top which is also the default selection
		path = Paths.fauxRecentDir;
	}
	putFile(kLastPath, path);
}
static void loadLast(void) { // call after loading root directory
	if (!exists(kLastPath)) return;

	char last_path[256];
	getFile(kLastPath, last_path, 256);
	
	char full_path[256];
	strcpy(full_path, last_path);
	
	char* tmp;
	char filename[256];
	tmp = strrchr(last_path, '/');
	if (tmp) strcpy(filename, tmp);
	
	Array* last = Array_new();
	while (!exactMatch(last_path, Paths.rootDir)) {
		Array_push(last, strdup(last_path));
		
		char* slash = strrchr(last_path, '/');
		last_path[(slash-last_path)] = '\0';
	}
	
	while (last->count>0) {
		char* path = Array_pop(last);
		if (!exactMatch(path, Paths.romsDir)) { // romsDir is effectively root as far as restoring state after a game
			char collated_path[256];
			collated_path[0] = '\0';
			if (suffixMatch(")", path) && isConsoleDir(path)) {
				strcpy(collated_path, path);
				tmp = strrchr(collated_path, '(');
				if (tmp) tmp[1] = '\0'; // 1 because we want to keep the opening parenthesis to avoid collating "Game Boy Color" and "Game Boy Advance" into "Game Boy"
			}

			//if (prefixMatch(Paths.fauxFavDir, full_path)){
			//	for (int i=0; i<favorites->count; i++) {
			//		Favorite* item = favorites->items[i];
			//		if (suffixMatch(filename, item->path)){
			//			top->selected = i;
			//			break;
			//		}
			//	}
			//}

			for (int i=0; i<top->entries->count; i++) {
				Entry* entry = top->entries->items[i];

				// NOTE: strlen() is required for collated_path, '\0' wasn't reading as NULL for some reason
				if (exactMatch(entry->path, path) || (strlen(collated_path) && prefixMatch(collated_path, entry->path)) || (prefixMatch(Paths.collectionsDir, full_path) && suffixMatch(filename, entry->path))) {
					top->selected = i;		
					if (i>=top->end) {
						top->start = i;
						top->end = top->start + Screen.main.list.row_count;
						if (top->end>top->entries->count) {
							top->end = top->entries->count;
							top->start = top->end - Screen.main.list.row_count;
						}
					}
					if (last->count==0 && !exactMatch(entry->path, Paths.fauxRecentDir) && !exactMatch(entry->path, Paths.fauxFavDir) && !(!exactMatch(entry->path, Paths.collectionsDir) && prefixMatch(Paths.collectionsDir, entry->path))) break; // don't show contents of auto-launch dirs
				
					if (entry->type==kEntryDir) {
						openDirectory(entry->path, 0);
						break;
					}
				}
			}
		}
		free(path); // we took ownership when we popped it
	}

	StringArray_free(last);
}

///////////////////////////////////////

static void Menu_init(void) {
	stack = Array_new(); // array of open Directories
	recents = Array_new();
	favorites = Array_new();

	openDirectory(Paths.rootDir, 0);
	loadLast(); // restore state when available
}
static void Menu_quit(void) {
	FavoriteArray_free(favorites);
	RecentArray_free(recents);
	DirectoryArray_free(stack);
}

///////////////////////////////////////

static SDL_Surface* cover; // of the selected entry, NULL without one
static char cover_path[256];
static SDL_Surface* no_cover_icon;
static SDL_Surface* no_cover_txt;

static void Cover_init(void) {
	no_cover_icon = GFX_loadImage("no-cover.png");
	no_cover_txt = GFX_getText("No cover", 0, 1);
}
static void Cover_quit(void) {
	if (cover) SDL_FreeSurface(cover);
	SDL_FreeSurface(no_cover_txt);
	SDL_FreeSurface(no_cover_icon);
}
static SDL_Surface* scaleImage(SDL_Surface* image, int width, int height) { // averages the pixels when shrinking, repeats them when growing
	SDL_Surface* src = SDL_CreateRGBSurface(SDL_SWSURFACE, image->w, image->h, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000);
	SDL_SetAlpha(image, 0, 0); // copy the alpha instead of blending it
	SDL_BlitSurface(image, NULL, src, NULL);
	
	SDL_Surface* dst = SDL_CreateRGBSurface(SDL_SWSURFACE, width, height, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000);
	uint32_t* src_px = src->pixels;
	uint32_t* dst_px = dst->pixels;
	int src_stride = src->pitch / 4;
	int dst_stride = dst->pitch / 4;
	for (int y=0; y<height; y++) {
		int y0 = y * src->h / height;
		int y1 = (y+1) * src->h / height;
		if (y1<=y0) y1 = y0 + 1;
		for (int x=0; x<width; x++) {
			int x0 = x * src->w / width;
			int x1 = (x+1) * src->w / width;
			if (x1<=x0) x1 = x0 + 1;
			
			uint32_t a = 0, r = 0, g = 0, b = 0;
			for (int sy=y0; sy<y1; sy++) {
				for (int sx=x0; sx<x1; sx++) {
					uint32_t px = src_px[sy * src_stride + sx];
					a += px >> 24;
					r += (px >> 16) & 0xff;
					g += (px >> 8) & 0xff;
					b += px & 0xff;
				}
			}
			uint32_t count = (y1 - y0) * (x1 - x0);
			dst_px[y * dst_stride + x] = (a / count) << 24 | (r / count) << 16 | (g / count) << 8 | (b / count);
		}
	}
	SDL_FreeSurface(src);
	return dst;
}
static SDL_Surface* Cover_load(char* path) { // scales the shorter side to the short side of a cover, the longer one stops at the largest cover
	if (!exists(path)) return NULL;
	
	SDL_Surface* image = IMG_Load(path);
	if (!image) {
		printf("IMG_Load: %s\n", IMG_GetError());
		return NULL;
	}
	
	int max_width = Screen.main.cover.width - (2 * Screen.main.cover.inset);
	int max_height = Screen.main.cover.height - (2 * Screen.main.cover.inset);
	int width = Screen.main.cover.short_side;
	int height = image->h * width / image->w;
	if (image->w>image->h) {
		height = Screen.main.cover.short_side;
		width = image->w * height / image->h;
	}
	if (width>max_width) {
		width = max_width;
		height = image->h * max_width / image->w;
	}
	if (height>max_height) {
		height = max_height;
		width = image->w * max_height / image->h;
	}
	if (width<1) width = 1;
	if (height<1) height = 1;
	
	SDL_Surface* scaled = scaleImage(image, width, height);
	SDL_FreeSurface(image);
	return scaled;
}
static void Cover_blit(SDL_Surface* surface, Entry* entry) {
	char path[256];
	getCoverPath(entry, path);
	if (!exactMatch(path, cover_path)) {
		if (cover) SDL_FreeSurface(cover);
		cover = Cover_load(path);
		strcpy(cover_path, path);
	}
	
	int inset = Screen.main.cover.inset;
	int width = (cover ? cover->w : Screen.main.cover.short_side) + (2 * inset); // without one, as large as a square cover
	int height = (cover ? cover->h : Screen.main.cover.short_side) + (2 * inset);
	int x = Screen.main.cover.x + Screen.main.cover.width - width;
	int y = Screen.main.cover.y;
	GFX_blitWindow(surface, x, y, width, height, 2);
	if (cover) {
		SDL_BlitSurface(cover, NULL, surface, &(SDL_Rect){x+inset,y+inset});
		return;
	}
	
	GFX_blitWindow(surface, x+inset, y+inset, width-(2*inset), height-(2*inset), 0);
	int content_height = no_cover_icon->h + Screen.main.cover.oy + no_cover_txt->h;
	int oy = y + (height - content_height) / 2;
	SDL_BlitSurface(no_cover_icon, NULL, surface, &(SDL_Rect){x+(width-no_cover_icon->w)/2,oy});
	SDL_BlitSurface(no_cover_txt, NULL, surface, &(SDL_Rect){x+(width-no_cover_txt->w)/2,oy+no_cover_icon->h+Screen.main.cover.oy});
}
static int getListWidth(Directory* dir) { // leaves room for the cover
	int width = Screen.width - (2 * Screen.main.list.x);
	int cover_width = Screen.main.cover.x - Screen.main.cover.ox - Screen.main.list.x;
	if (dir->has_covers && width>cover_width) width = cover_width;
	return width;
}

///////////////////////////////////////

// wifi, joins networks over the control interface of wpa_supplicant, which saves them in its config
// WiFi.pak/wifi.sh switches the hardware and the services, $USERDATA_PATH/.wifi/wifi_on.txt keeps the setting,
// ftp_on.txt and ntp_on.txt next to it those of FTP and NTP

#define kWifiCtrlPath "/var/run/wpa_supplicant/wlan0"
#define kWifiReplyPath "/tmp/miniui-wpa" // our end of the control interface
#define kWifiReplyTimeout 2000
#define kWifiJoinTimeout 30000
#define kMaxNetworks 32

typedef struct Network {
	char ssid[33];
	int level; // signal 1-3
	int secured;
} Network;

static int wifi_fd = -1;
static Network networks[kMaxNetworks]; // found by the last scan
static int network_count = 0;
static char wifi_ssid[33]; // of the joined network, empty without
static Network wifi_target; // joined last or opened in the password page
static int wifi_status = 0; // of wifi_target, 0:none,1:joining,2:wrong password,3:failed
static unsigned long wifi_join_start = 0;

static void Wifi_close(void) {
	if (wifi_fd<0) return;
	close(wifi_fd);
	unlink(kWifiReplyPath);
	wifi_fd = -1;
}
static int Wifi_request(char* cmd, char* reply, int reply_size) { // returns the length of the reply, -1 without wpa_supplicant
	if (wifi_fd<0) {
		struct sockaddr_un local = {.sun_family=AF_UNIX, .sun_path=kWifiReplyPath};
		struct sockaddr_un remote = {.sun_family=AF_UNIX, .sun_path=kWifiCtrlPath};
		wifi_fd = socket(AF_UNIX, SOCK_DGRAM, 0);
		if (wifi_fd<0) return -1;
		unlink(kWifiReplyPath);
		if (bind(wifi_fd, (struct sockaddr*)&local, sizeof(local)) || connect(wifi_fd, (struct sockaddr*)&remote, sizeof(remote))) {
			Wifi_close();
			return -1;
		}
	}

	while (recv(wifi_fd, reply, reply_size, MSG_DONTWAIT)>0); // drops replies that came too late
	if (send(wifi_fd, cmd, strlen(cmd), 0)<0) {
		Wifi_close(); // wpa_supplicant quit or restarted
		return -1;
	}
	struct pollfd pfd = {.fd=wifi_fd, .events=POLLIN};
	if (poll(&pfd, 1, kWifiReplyTimeout)<=0) return -1;
	int len = recv(wifi_fd, reply, reply_size-1, 0);
	if (len<0) {
		Wifi_close();
		return -1;
	}
	reply[len] = '\0';
	return len;
}
static int Wifi_command(char* cmd) { // 1 when wpa_supplicant replied OK
	char reply[64];
	return Wifi_request(cmd, reply, sizeof(reply))>0 && prefixMatch("OK", reply);
}
static void Wifi_run(char* action) { // on, off, renew, ftp or ntp, in the background
	char cmd[256];
	snprintf(cmd, sizeof(cmd), "LD_PRELOAD= '%s/WiFi.pak/wifi.sh' %s > /dev/null 2>&1 &", Paths.paksDir, action);
	system(cmd);
}
static void Wifi_toggle(void) {
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi", Paths.userdataDir);
	mkdir(path, 0755);
	snprintf(path, sizeof(path), "%s/.wifi/wifi_on.txt", Paths.userdataDir);
	if (isWifiOn()) {
		unlink(path);
		Wifi_close();
		wifi_ssid[0] = '\0';
		wifi_status = 0;
		Wifi_run("off");
	}
	else {
		touch(path);
		Wifi_run("on");
	}
}
static int Wifi_isServiceOn(char* service) { // ftp or ntp
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi/%s_on.txt", Paths.userdataDir, service);
	return exists(path);
}
static void Wifi_toggleService(char* service) {
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi/%s_on.txt", Paths.userdataDir, service);
	if (exists(path)) unlink(path);
	else touch(path);
	Wifi_run(service); // starts or stops it to match
}

static void decodeSsid(char* in, char* out, int out_size) { // undoes the escaping in the replies of wpa_supplicant
	int len = 0;
	while (*in && len<out_size-1) {
		char c = *in++;
		if (c=='\\' && *in) {
			c = *in++;
			if (c=='n') c = '\n';
			else if (c=='r') c = '\r';
			else if (c=='t') c = '\t';
			else if (c=='e') c = '\033';
			else if (c=='x' && isxdigit(in[0]) && isxdigit(in[1])) {
				char hex[3] = {in[0],in[1],'\0'};
				c = strtol(hex, NULL, 16);
				in += 2;
			}
		}
		out[len++] = c;
	}
	out[len] = '\0';
}
static int splitTabs(char* line, char** fields, int count) { // in place, returns the number of fields
	int i = 0;
	fields[i++] = line;
	while (i<count && (line=strchr(line, '\t'))) {
		*line++ = '\0';
		fields[i++] = line;
	}
	return i;
}

static void Wifi_updateStatus(void) { // the joined network
	char reply[1024];
	wifi_ssid[0] = '\0';
	if (Wifi_request("STATUS", reply, sizeof(reply))<0 || !strstr(reply, "wpa_state=COMPLETED")) return;

	char* ssid = strstr(reply, "\nssid=");
	if (!ssid) return;
	ssid += strlen("\nssid=");
	char* end = strchr(ssid, '\n');
	if (end) *end = '\0';
	decodeSsid(ssid, wifi_ssid, sizeof(wifi_ssid));
}
static int Wifi_getNetwork(char* ssid, int* temp_disabled) { // id of the saved network, -1 without
	char reply[4096];
	if (Wifi_request("LIST_NETWORKS", reply, sizeof(reply))<0) return -1;

	char* save;
	char* line = strtok_r(reply, "\n", &save); // header
	while ((line=strtok_r(NULL, "\n", &save))) {
		char* fields[4]; // network id, ssid, bssid, flags
		if (splitTabs(line, fields, 4)<4) continue;

		char name[33];
		decodeSsid(fields[1], name, sizeof(name));
		if (!exactMatch(name, ssid)) continue;

		if (temp_disabled) *temp_disabled = strstr(fields[3], "[TEMP-DISABLED]")!=NULL; // eg. after a wrong password
		return atoi(fields[0]);
	}
	return -1;
}
static int Network_compare(const void* a, const void* b) { // joined first, then by signal and name
	Network* network_a = (Network*)a;
	Network* network_b = (Network*)b;
	int joined_a = exactMatch(network_a->ssid, wifi_ssid);
	int joined_b = exactMatch(network_b->ssid, wifi_ssid);
	if (joined_a!=joined_b) return joined_b - joined_a;
	if (network_a->level!=network_b->level) return network_b->level - network_a->level;
	return strcasecmp(network_a->ssid, network_b->ssid);
}
static void Wifi_updateNetworks(void) {
	char reply[4096];
	network_count = 0;
	if (Wifi_request("SCAN_RESULTS", reply, sizeof(reply))<0) return;

	char* save;
	char* line = strtok_r(reply, "\n", &save); // header
	while ((line=strtok_r(NULL, "\n", &save)) && network_count<kMaxNetworks) {
		char* fields[5]; // bssid, frequency, signal level, flags, ssid
		if (splitTabs(line, fields, 5)<5) continue;

		Network network;
		decodeSsid(fields[4], network.ssid, sizeof(network.ssid));
		if (!network.ssid[0]) continue; // hidden
		int signal = atoi(fields[2]); // dBm
		network.level = signal>=-60 ? 3 : (signal>=-75 ? 2 : 1);
		network.secured = strstr(fields[3], "WPA") || strstr(fields[3], "RSN") || strstr(fields[3], "WEP");

		// one row per name, access points of the same network share it
		int i = 0;
		while (i<network_count && !exactMatch(networks[i].ssid, network.ssid)) i++;
		if (i==network_count) networks[network_count++] = network;
		else if (networks[i].level<network.level) networks[i].level = network.level;
	}
	qsort(networks, network_count, sizeof(Network), Network_compare);
}
static int Wifi_select(char* password) { // starts joining wifi_target, password NULL keeps the saved one, returns 1 on success
	char cmd[256];
	int id = Wifi_getNetwork(wifi_target.ssid, NULL);
	if (id<0) {
		char reply[16];
		if (Wifi_request("ADD_NETWORK", reply, sizeof(reply))<=0 || !isdigit(reply[0])) return 0;
		id = atoi(reply);

		// in hex, the name may hold quotes
		int len = snprintf(cmd, sizeof(cmd), "SET_NETWORK %i ssid ", id);
		for (char* c=wifi_target.ssid; *c; c++) len += snprintf(cmd+len, sizeof(cmd)-len, "%02x", (unsigned char)*c);
		if (!Wifi_command(cmd)) return 0;

		if (!wifi_target.secured) {
			snprintf(cmd, sizeof(cmd), "SET_NETWORK %i key_mgmt NONE", id);
			if (!Wifi_command(cmd)) return 0;
		}
	}
	if (password) {
		snprintf(cmd, sizeof(cmd), "SET_NETWORK %i psk \"%s\"", id, password);
		if (!Wifi_command(cmd)) return 0;
	}
	snprintf(cmd, sizeof(cmd), "SELECT_NETWORK %i", id); // disables the other networks until ENABLE_NETWORK
	return Wifi_command(cmd);
}
static void Wifi_join(char* password) {
	int len = password ? strlen(password) : 0;
	if (password && (len<8 || len>63)) { // wpa_supplicant only takes passphrases of this length
		wifi_status = 2;
		return;
	}

	if (Wifi_select(password)) {
		wifi_status = 1;
		wifi_join_start = SDL_GetTicks();
	}
	else {
		wifi_status = 3;
		Wifi_command("RECONFIGURE"); // drops what was set, back to the saved networks
	}
}
static void Wifi_poll(void) { // follows joining wifi_target, call after Wifi_updateStatus()
	if (wifi_status!=1) return;

	if (exactMatch(wifi_ssid, wifi_target.ssid)) {
		Wifi_command("ENABLE_NETWORK all");
		Wifi_command("SAVE_CONFIG");
		Wifi_run("renew"); // an address from the new network
		wifi_status = 0;
		return;
	}

	int temp_disabled = 0;
	Wifi_getNetwork(wifi_target.ssid, &temp_disabled);
	if (temp_disabled || SDL_GetTicks()-wifi_join_start>=kWifiJoinTimeout) {
		wifi_status = temp_disabled && wifi_target.secured ? 2 : 3;
		Wifi_command("RECONFIGURE"); // back to the saved networks
	}
}

///////////////////////////////////////

// settings, opened with MENU, the wifi networks and the keyboard for their password

enum {
	kPageGames,
	kPageSettings,
	kPageNetworks,
	kPagePassword,
};

enum {
	kSettingWifi,
	kSettingNetwork, // from here to kSettingNtp only shown with wifi on
	kSettingIp,
	kSettingFtp,
	kSettingNtp,
	kSettingBrightness,
	kSettingVolume,
	kSettingPowerButton,
	kSettingInfo,
};
#define kSettingCount 9

#define kKeyLayerCount 3
#define kKeyRowCount 4
#define kKeyColCount 10
static char* key_layers[kKeyLayerCount][kKeyRowCount] = { // a row shorter than kKeyColCount ends with the space key
	{"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm."},
	{"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM."},
	{"!@#$%^&*()", "-_=+[]{}\\|", ";:'\",.<>/?", "`~"},
};
static char* key_layer_names[kKeyLayerCount] = {"abc", "ABC", "#+="};
#define kMaxPassword 63

static int settings_selected = 0;
static int settings_start = 0; // first visible row
static int network_selected = 0;
static int network_start = 0; // first visible row
static char password[kMaxPassword+1];
static int key_layer = 0;
static int key_row = 0;
static int key_col = 0; // the space key spans several columns
static char release[256];

static SDL_Surface* pill_dark_gray;
static SDL_Surface* pill_menu;
static SDL_Surface* pill_key;
static SDL_Surface* pill_key_dark_gray;
static SDL_Surface* bar_white;
static SDL_Surface* bar_dark_gray;
static SDL_Surface* bar_gray;
static SDL_Surface* wifi_lock;
static SDL_Surface* wifi_lock_highlighted;
static SDL_Surface* wifi_connected;
static SDL_Surface* wifi_connected_highlighted;
static SDL_Surface* wifi_signal[3];
static SDL_Surface* wifi_signal_highlighted[3];

static void Settings_init(void) {
	pill_dark_gray = GFX_loadImage("pill-dark-gray.png");
	pill_menu = GFX_loadImage("pill-menu.png");
	pill_key = GFX_loadImage("pill-key.png");
	pill_key_dark_gray = GFX_loadImage("pill-key-dark-gray.png");
	bar_white = GFX_loadImage("bar-white.png");
	bar_dark_gray = GFX_loadImage("bar-dark-gray.png");
	bar_gray = GFX_loadImage("bar-gray.png");
	wifi_lock = GFX_loadImage("wifi-lock.png");
	wifi_lock_highlighted = GFX_loadImage("wifi-lock-highlighted.png");
	wifi_connected = GFX_loadImage("wifi-connected.png");
	wifi_connected_highlighted = GFX_loadImage("wifi-connected-highlighted.png");
	for (int i=0; i<3; i++) {
		char name[64];
		snprintf(name, sizeof(name), "wifi-signal-%i.png", i+1);
		wifi_signal[i] = GFX_loadImage(name);
		snprintf(name, sizeof(name), "wifi-signal-%i-highlighted.png", i+1);
		wifi_signal_highlighted[i] = GFX_loadImage(name);
	}

	getFile("./version.txt", release, sizeof(release));
	trimTrailingNewlines(release);
}
static void Settings_quit(void) {
	SDL_FreeSurface(pill_dark_gray);
	SDL_FreeSurface(pill_menu);
	SDL_FreeSurface(pill_key);
	SDL_FreeSurface(pill_key_dark_gray);
	SDL_FreeSurface(bar_white);
	SDL_FreeSurface(bar_dark_gray);
	SDL_FreeSurface(bar_gray);
	SDL_FreeSurface(wifi_lock);
	SDL_FreeSurface(wifi_lock_highlighted);
	SDL_FreeSurface(wifi_connected);
	SDL_FreeSurface(wifi_connected_highlighted);
	for (int i=0; i<3; i++) {
		SDL_FreeSurface(wifi_signal[i]);
		SDL_FreeSurface(wifi_signal_highlighted[i]);
	}
	Wifi_close();
}

static void blitTitle(SDL_Surface* surface, char* name, int group_width) { // like in the in-game menu, ends at the group at the top right
	SDL_Surface* title = GFX_getText(name, 2, 0);
	int max_width = Screen.width - (2 * Screen.group.padding) - group_width - (2 * Screen.menu.title.ox);
	int title_width = title->w<max_width ? title->w : max_width;
	GFX_blitPillShape(surface, pill_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), Screen.group.padding, Screen.group.padding, title_width + (2 * Screen.menu.title.ox));
	SDL_BlitSurface(title, &(SDL_Rect){0,0,max_width,title->h}, surface, &(SDL_Rect){Screen.group.padding+Screen.menu.title.ox,Screen.group.padding+Screen.menu.title.oy});
	SDL_FreeSurface(title);
}
static void blitBar(SDL_Surface* surface, int x, int y, int value, int min_value, int max_value, int selected) {
	SDL_Surface* track = selected ? bar_gray : bar_dark_gray;
	SDL_Surface* fill = selected ? bar_dark_gray : bar_white;
	GFX_blitPillShape(surface, track, selected ? SDL_MapRGB(surface->format, GRAY_TRIAD) : SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, Screen.group.bar.width);
	int w = Screen.group.bar.width * (value-min_value) / (max_value-min_value);
	if (w>0) GFX_blitPillShape(surface, fill, selected ? SDL_MapRGB(surface->format, DARK_GRAY_TRIAD) : SDL_MapRGB(surface->format, WHITE_TRIAD), x, y, w);
}

static int Settings_getRows(int* rows) { // the settings shown, returns their number
	int count = 0;
	int wifi_on = isWifiOn();
	for (int i=0; i<kSettingCount; i++) {
		if (!wifi_on && i>=kSettingNetwork && i<=kSettingNtp) continue;
		rows[count++] = i;
	}
	return count;
}
static void Settings_move(int step) { // to the next row shown, keeps it visible
	int rows[kSettingCount];
	int count = Settings_getRows(rows);
	int row = 0;
	while (row<count-1 && rows[row]!=settings_selected) row++;
	row = (row + count + step) % count;
	settings_selected = rows[row];

	int row_count = Screen.main.list.row_count;
	if (row<settings_start) settings_start = row;
	else if (row>=settings_start+row_count) settings_start = row - row_count + 1;
}

static void Settings_blit(SDL_Surface* surface, int group_width) {
	blitTitle(surface, "Settings", group_width);

	int wifi_on = isWifiOn();
	if (wifi_on) Wifi_updateStatus();

	char* labels[kSettingCount] = {"WiFi", "Network", "IP", "FTP", "NTP", "Brightness", "Volume", "Power button", "Info"};
	int rows[kSettingCount];
	int count = Settings_getRows(rows);
	for (int j=0; j<Screen.main.list.row_count && settings_start+j<count; j++) {
		int i = rows[settings_start+j];
		int selected = i==settings_selected;

		char* value = NULL;
		char ip[16];
		int bar_value = -1;
		int bar_min = 0;
		int bar_max = 0;
		switch (i) {
			case kSettingWifi: value = wifi_on ? "On" : "Off"; break;
			case kSettingNetwork: value = wifi_ssid[0] ? wifi_ssid : "Not connected"; break;
			case kSettingIp: if (selected) { getWifiIp(ip, sizeof(ip)); value = ip[0] ? ip : "Not connected"; } break;
			case kSettingFtp: value = Wifi_isServiceOn("ftp") ? "On" : "Off"; break;
			case kSettingNtp: value = Wifi_isServiceOn("ntp") ? "On" : "Off"; break;
			case kSettingBrightness: bar_value = GetBrightness(); bar_min = MIN_BRIGHTNESS; bar_max = MAX_BRIGHTNESS; break;
			case kSettingVolume: bar_value = GetVolume(); bar_min = MIN_VOLUME; bar_max = MAX_VOLUME; break;
			case kSettingPowerButton: value = GetPowerButton() ? "Power off" : "Sleep"; break;
			case kSettingInfo: if (selected) value = release; break;
		}
		if (value && !value[0]) value = NULL;

		int x = Screen.main.list.x;
		int y = Screen.main.list.y + (j * Screen.main.list.line_height);
		int pill_y = y - ((Screen.main.list.row_height - Screen.main.list.line_height) / 2);
		int value_x = Screen.settings.list.value_x;
		int max_value_width = Screen.width - Screen.main.list.x - Screen.main.list.ox - value_x;

		SDL_Surface* label_text = GFX_getText(labels[i], 2, selected ? 2 : 0);
		SDL_Surface* value_text = value ? GFX_getText(value, 2, selected ? 1 : 3) : NULL;
		int value_width = value_text ? (value_text->w<max_value_width ? value_text->w : max_value_width) : 0;

		if (selected) {
			int width = (2 * Screen.main.list.ox) + label_text->w;
			if (bar_value>=0) width = value_x + Screen.group.bar.width + Screen.main.list.ox - x;
			else if (value_text) width = value_x + value_width + Screen.main.list.ox - x;
			GFX_blitPillShape(surface, pill_menu, SDL_MapRGB(surface->format, WHITE_TRIAD), x, pill_y, width);
		}

		SDL_BlitSurface(label_text, NULL, surface, &(SDL_Rect){x+Screen.main.list.ox,y+Screen.main.list.oy});
		SDL_FreeSurface(label_text);
		if (value_text) {
			SDL_BlitSurface(value_text, &(SDL_Rect){0,0,max_value_width,value_text->h}, surface, &(SDL_Rect){value_x,y+Screen.main.list.oy});
			SDL_FreeSurface(value_text);
		}
		if (bar_value>=0) blitBar(surface, value_x, pill_y + ((pill_menu->h - Screen.group.bar.height) / 2), bar_value, bar_min, bar_max, selected);
	}
}

static void Networks_scroll(void) { // keeps the selected row visible
	int row_count = Screen.main.list.row_count;
	if (network_selected>=network_count) network_selected = network_count>0 ? network_count-1 : 0;
	if (network_selected<network_start) network_start = network_selected;
	else if (network_selected>=network_start+row_count) network_start = network_selected - row_count + 1;
}
static void Networks_update(void) { // keeps the selected network when the rows move
	char ssid[33] = "";
	if (network_selected<network_count) strcpy(ssid, networks[network_selected].ssid);
	Wifi_updateNetworks();
	for (int i=0; i<network_count; i++) {
		if (exactMatch(networks[i].ssid, ssid)) network_selected = i;
	}
	Networks_scroll();
}

static void Networks_blit(SDL_Surface* surface, int group_width) {
	blitTitle(surface, "WiFi networks", group_width);

	if (network_count==0) {
		GFX_blitBodyCopy(surface, "Searching\xE2\x80\xA6", 0,0,Screen.width,Screen.height);
		return;
	}

	for (int i=network_start,j=0; i<network_count && j<Screen.main.list.row_count; i++,j++) {
		Network* network = &networks[i];
		int selected = i==network_selected;
		int x = Screen.main.list.x;
		int y = Screen.main.list.y + (j * Screen.main.list.line_height);
		int pill_y = y - ((Screen.main.list.row_height - Screen.main.list.line_height) / 2);
		int width = Screen.width - (2 * Screen.main.list.x);
		if (selected) GFX_blitPillShape(surface, pill_menu, SDL_MapRGB(surface->format, WHITE_TRIAD), x, pill_y, width);

		// from the right: the signal, the lock and the status
		int right = x + width - Screen.main.list.ox;
		SDL_Surface* signal = (selected ? wifi_signal_highlighted : wifi_signal)[network->level-1];
		right -= signal->w;
		SDL_BlitSurface(signal, NULL, surface, &(SDL_Rect){right,pill_y+(Screen.main.list.row_height-signal->h)/2});

		if (network->secured) {
			SDL_Surface* lock = selected ? wifi_lock_highlighted : wifi_lock;
			right -= Screen.settings.networks.gap + lock->w;
			SDL_BlitSurface(lock, NULL, surface, &(SDL_Rect){right,pill_y+(Screen.main.list.row_height-lock->h)/2});
		}

		char* status = NULL;
		if (exactMatch(network->ssid, wifi_ssid)) {
			SDL_Surface* connected = selected ? wifi_connected_highlighted : wifi_connected;
			right -= Screen.settings.networks.gap + connected->w;
			SDL_BlitSurface(connected, NULL, surface, &(SDL_Rect){right,pill_y+(Screen.main.list.row_height-connected->h)/2});
		}
		else if (exactMatch(network->ssid, wifi_target.ssid)) {
			if (wifi_status==1) status = "Connecting\xE2\x80\xA6";
			else if (wifi_status==2) status = "Wrong password";
			else if (wifi_status==3) status = "Failed";
		}
		if (status) {
			SDL_Surface* text = GFX_getText(status, 0, selected ? 1 : 3);
			right -= Screen.settings.networks.gap + text->w;
			SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){right,pill_y+(Screen.main.list.row_height-text->h)/2});
			SDL_FreeSurface(text);
		}

		int name_x = x + Screen.main.list.ox;
		int max_width = right - Screen.settings.networks.gap - name_x;
		SDL_Surface* name = GFX_getText(network->ssid, 2, selected ? 2 : 0);
		SDL_BlitSurface(name, &(SDL_Rect){0,0,max_width,name->h}, surface, &(SDL_Rect){name_x,y+Screen.main.list.oy});
		SDL_FreeSurface(name);
	}
}

static void Password_blit(SDL_Surface* surface, int group_width) {
	blitTitle(surface, wifi_target.ssid, group_width);

	// input, shows the end of a long password
	int x = Screen.main.list.x;
	int y = Screen.settings.keyboard.input_y;
	int width = Screen.width - (2 * Screen.main.list.x);
	GFX_blitPillShape(surface, pill_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, width);

	int text_x = x + Screen.main.list.ox;
	int text_y = y + Screen.settings.keyboard.input_oy;
	int cursor_x = text_x;
	if (password[0]) {
		SDL_Surface* text = GFX_getText(password, 2, 0);
		int max_width = width - (2 * Screen.main.list.ox) - Screen.settings.keyboard.cursor_ox - Screen.settings.keyboard.cursor_width;
		int ox = text->w>max_width ? text->w-max_width : 0;
		SDL_BlitSurface(text, &(SDL_Rect){ox,0,max_width,text->h}, surface, &(SDL_Rect){text_x,text_y});
		cursor_x += text->w - ox + Screen.settings.keyboard.cursor_ox;
		SDL_FreeSurface(text);
	}
	SDL_FillRect(surface, &(SDL_Rect){cursor_x,text_y+Screen.settings.keyboard.cursor_oy,Screen.settings.keyboard.cursor_width,Screen.settings.keyboard.cursor_height}, SDL_MapRGB(surface->format, WHITE_TRIAD));

	// keys
	int key_pitch = Screen.settings.keyboard.key_width + Screen.settings.keyboard.key_gap;
	for (int row=0; row<kKeyRowCount; row++) {
		char* keys = key_layers[key_layer][row];
		int len = strlen(keys);
		for (int col=0; col<kKeyColCount; col++) {
			int is_space = col>=len;
			int selected = row==key_row && (is_space ? key_col>=len : key_col==col);
			int key_x = Screen.settings.keyboard.x + (col * key_pitch);
			int key_y = Screen.settings.keyboard.y + (row * (pill_key->h + Screen.settings.keyboard.row_gap));
			int key_width = ((is_space ? kKeyColCount-len : 1) * key_pitch) - Screen.settings.keyboard.key_gap;
			GFX_blitPillShape(surface, selected ? pill_key : pill_key_dark_gray, selected ? SDL_MapRGB(surface->format, WHITE_TRIAD) : SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), key_x, key_y, key_width);

			char label[2] = {keys[col], '\0'};
			SDL_Surface* text = GFX_getText(is_space ? "space" : label, 1, selected ? 2 : 0);
			SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){key_x+(key_width-text->w)/2,key_y+(pill_key->h-text->h)/2});
			SDL_FreeSurface(text);
			if (is_space) break;
		}
	}
}

///////////////////////////////////////

int main (int argc, char *argv[]) {
	if (autoResume()) return 0; // nothing to do
	
	is_simple = exists(kEnableSimpleModePath);
	
	dump("MiniUI");
	
	putenv("SDL_HIDE_BATTERY=1");
	
	SDL_Init(SDL_INIT_VIDEO);
	TTF_Init();
	
	SDL_ShowCursor(0);
	SDL_EnableKeyRepeat(300,100);
	
	InitSettings();
	
	SDL_Surface* screen = SDL_SetVideoMode(Screen.width, Screen.height, 16, SDL_HWSURFACE | SDL_DOUBLEBUF);
	
	GFX_init();
	GFX_ready();
	Cover_init();
	Settings_init();
	
	Menu_init();
	
	Input_reset();
	int dirty = 1;
	int was_charging = isCharging();
	int was_charge = getInt("/tmp/battery");
	unsigned long charge_start = SDL_GetTicks();
	int page = kPageGames;
	unsigned long networks_start = 0;
	unsigned long scan_start = 0;
	int show_setting = 0; // 1=brightness,2=volume
	int setting_value = 0;
	int setting_min = 0;
	int setting_max = 0;
	unsigned long setting_start = 0;
	unsigned long cancel_start = SDL_GetTicks();
	unsigned long power_start = 0;
	unsigned long wifi_start = 0;
	int wifi_state = -1;
	int group_width = 0; // of the pill at the top right, the first row ends there
	while (!quit) {
		unsigned long frame_start = SDL_GetTicks();
		
		Input_poll();
			
		int selected = top->selected;
		int total = top->entries->count;
		
		if (page!=kPageGames && Input_justReleased(kButtonMenu) && show_setting == 0) {
			page = kPageGames;
			dirty = 1;
		}
		else if (page==kPageSettings) {
			if (Input_justPressed(kButtonB)) {
				page = kPageGames;
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonUp)) {
				Settings_move(-1);
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonDown)) {
				Settings_move(1);
				dirty = 1;
			}
			else if (Input_justPressed(kButtonA)) {
				if (settings_selected==kSettingWifi) {
					Wifi_toggle();
				}
				else if (settings_selected==kSettingFtp) {
					Wifi_toggleService("ftp");
				}
				else if (settings_selected==kSettingNtp) {
					Wifi_toggleService("ntp");
				}
				else if (settings_selected==kSettingNetwork) {
					page = kPageNetworks;
					network_selected = 0;
					network_start = 0;
					networks_start = 0; // refreshes right away
					scan_start = 0;
				}
				else if (settings_selected==kSettingPowerButton) {
					SetPowerButton(!GetPowerButton());
				}
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonLeft) || Input_justRepeated(kButtonRight)) {
				int step = Input_justRepeated(kButtonLeft) ? -1 : 1;
				if (settings_selected==kSettingBrightness) {
					int value = GetBrightness() + step;
					if (value>=MIN_BRIGHTNESS && value<=MAX_BRIGHTNESS) SetBrightness(value);
				}
				else if (settings_selected==kSettingVolume) {
					int value = GetVolume() + step;
					if (value>=MIN_VOLUME && value<=MAX_VOLUME) {
						SetVolume(value);
						SetMute(value==0); // like keymon
					}
				}
				dirty = 1;
			}
		}
		else if (page==kPageNetworks) {
			if (Input_justPressed(kButtonB)) {
				page = kPageSettings;
				dirty = 1;
			}
			else if (network_count>0 && (Input_justRepeated(kButtonUp) || Input_justRepeated(kButtonDown))) {
				int step = Input_justRepeated(kButtonUp) ? -1 : 1;
				network_selected = (network_selected + network_count + step) % network_count;
				Networks_scroll();
				dirty = 1;
			}
			else if (network_count>0 && Input_justPressed(kButtonA) && wifi_status!=1) {
				Network* network = &networks[network_selected];
				if (!exactMatch(network->ssid, wifi_ssid)) {
					int failed = exactMatch(network->ssid, wifi_target.ssid) && wifi_status>=2;
					wifi_target = *network;
					wifi_status = 0;
					if (network->secured && (failed || Wifi_getNetwork(network->ssid, NULL)<0)) {
						password[0] = '\0';
						key_layer = 0;
						key_row = 0;
						key_col = 0;
						page = kPagePassword;
					}
					else {
						Wifi_join(NULL);
					}
					dirty = 1;
				}
			}
		}
		else if (page==kPagePassword) {
			char* keys = key_layers[key_layer][key_row];
			int len = strlen(keys);
			int first_col = key_col<len ? key_col : len; // of the selected key
			int last_col = key_col<len ? key_col : kKeyColCount-1;
			if (Input_justRepeated(kButtonUp)) {
				key_row = (key_row + kKeyRowCount - 1) % kKeyRowCount;
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonDown)) {
				key_row = (key_row + 1) % kKeyRowCount;
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonLeft)) {
				key_col = first_col>0 ? first_col-1 : kKeyColCount-1;
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonRight)) {
				key_col = last_col<kKeyColCount-1 ? last_col+1 : 0;
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonA)) {
				int length = strlen(password);
				if (length<kMaxPassword) {
					password[length] = key_col<len ? keys[key_col] : ' ';
					password[length+1] = '\0';
				}
				dirty = 1;
			}
			else if (Input_justPressed(kButtonB)) {
				int length = strlen(password);
				if (length>0) password[length-1] = '\0';
				else page = kPageNetworks;
				dirty = 1;
			}
			else if (Input_justPressed(kButtonSelect)) {
				key_layer = (key_layer + 1) % kKeyLayerCount;
				dirty = 1;
			}
			else if (Input_justPressed(kButtonStart)) {
				Wifi_join(password);
				page = kPageNetworks;
				dirty = 1;
			}
		}
		else {
			if (!is_simple && Input_justReleased(kButtonMenu) && show_setting == 0) {
				page = kPageSettings;
				settings_selected = 0;
				settings_start = 0;
				dirty = 1;
			}
			
			if (total>0) {
				if (Input_justRepeated(kButtonUp)) {
					selected -= 1;
					if (selected<0) {
						selected = total-1;
						int start = total - Screen.main.list.row_count;
						top->start = (start<0) ? 0 : start;
						top->end = total;
					}
					else if (selected<top->start) {
						top->start -= 1;
						top->end -= 1;
					}
				}
				else if (Input_justRepeated(kButtonDown)) {
					selected += 1;
					if (selected>=total) {
						selected = 0;
						top->start = 0;
						top->end = (total<Screen.main.list.row_count) ? total : Screen.main.list.row_count;
					}
					else if (selected>=top->end) {
						top->start += 1;
						top->end += 1;
					}
				}
				if (Input_justRepeated(kButtonLeft)) {
					selected -= Screen.main.list.row_count;
					if (selected<0) {
						selected = 0;
						top->start = 0;
						top->end = (total<Screen.main.list.row_count) ? total : Screen.main.list.row_count;
					}
					else if (selected<top->start) {
						top->start -= Screen.main.list.row_count;
						if (top->start<0) top->start = 0;
						top->end = top->start + Screen.main.list.row_count;
					}
				}
				else if (Input_justRepeated(kButtonRight)) {
					selected += Screen.main.list.row_count;
					if (selected>=total) {
						selected = total-1;
						int start = total - Screen.main.list.row_count;
						top->start = (start<0) ? 0 : start;
						top->end = total;
					}
					else if (selected>=top->end) {
						top->end += Screen.main.list.row_count;
						if (top->end>total) top->end = total;
						top->start = top->end - Screen.main.list.row_count;
					}
				}
			}
			
			if (!Input_isPressed(kButtonStart) && !Input_isPressed(kButtonSelect)) { 
				if (Input_justRepeated(kButtonL)) { // previous alpha
					Entry* entry = top->entries->items[selected];
					int i = entry->alpha-1;
					if (i>=0) {
						selected = top->alphas->items[i];
						if (total>Screen.main.list.row_count) {
							top->start = selected;
							top->end = top->start + Screen.main.list.row_count;
							if (top->end>total) top->end = total;
							top->start = top->end - Screen.main.list.row_count;
						}
					}
				}
				else if (Input_justRepeated(kButtonR)) { // next alpha
					Entry* entry = top->entries->items[selected];
					int i = entry->alpha+1;
					if (i<top->alphas->count) {
						selected = top->alphas->items[i];
						if (total>Screen.main.list.row_count) {
							top->start = selected;
							top->end = top->start + Screen.main.list.row_count;
							if (top->end>total) top->end = total;
							top->start = top->end - Screen.main.list.row_count;
						}
					}
				}
			}

			if (selected!=top->selected) {
				top->selected = selected;
				dirty = 1;
			}

			if (dirty && total>0){
				readyResume(top->entries->items[top->selected]);
				readyFavorite(top->entries->items[top->selected]);
			}

			if (total>0 && Input_justReleased(kButtonAltEmu) && ((can_fav && favorites->count<kMaxFavorites) || can_unfav)) {
				Entry* self = top->entries->items[top->selected];
				if (editFavorite(self->path))
					strcat(self->name, " \xE2\x98\x85");
				else
					self->name[strlen(self->name)-4] = 0;
				dirty = 1;
				if (prefixMatch(Paths.fauxFavDir,top->path)){

					int selected = 0;
					int start = selected;
					int end = 0;
					if (top && top->entries->count>0) {
						if (restore_depth==stack->count && top->selected==restore_relative) {
							selected = restore_selected;
							start = restore_start;
							end = restore_end;
						}
					}

					top = Directory_new(Paths.fauxFavDir, selected);
					top->start = start;
					top->end = end ? end : ((top->entries->count<Screen.main.list.row_count) ? top->entries->count : Screen.main.list.row_count);

					total = top->entries->count;

					if (total>0) {
						// TODO: Figure out why all the favorite logic is so buggy and inconsistent
						top->selected = 0;

						//if (preselected<top->entries->count){
						//	top->selected = preselected;
						//}
						//else{
						//	top->selected = preselected-1;
						//}
					}
					else{
						GFX_blitBodyCopy(screen, "Empty folder", 0,0,Screen.width,Screen.height);
					}

					SDL_Flip(screen);
				}
				readyFavorite(top->entries->items[top->selected]);
			}

			if (total>0 && Input_justReleased(kButtonResume)) {
				if (can_resume) {
					should_resume = 1;
					Entry_open(top->entries->items[top->selected]);
					dirty = 1;
				}
			}
			else if (total>0 && Input_justPressed(kButtonA)) {
				Entry_open(top->entries->items[top->selected]);
				total = top->entries->count;
				dirty = 1;
	
				if (total>0) {
					readyResume(top->entries->items[top->selected]);
					readyFavorite(top->entries->items[top->selected]);
				}
			}
			else if (Input_justPressed(kButtonB) && stack->count>1) {
				closeDirectory();
				total = top->entries->count;
				dirty = 1;
				// can_resume = 0;
				if (total>0) {
					readyResume(top->entries->items[top->selected]);
					readyFavorite(top->entries->items[top->selected]);
				}
			}
		}

		unsigned long now = SDL_GetTicks();
		if (Input_anyPressed()) cancel_start = now;

		#define kChargeDelay 1000
		int charge_changed = 0;
		if (dirty || now-charge_start>=kChargeDelay) {
			int is_charging = isCharging();
			if (was_charging!=is_charging) {
				was_charging = is_charging;
				dirty = 1;
			}
			int charge = getInt("/tmp/battery");
			if (was_charge!=charge) {
				was_charge = charge;
				charge_changed = 1;
			}
			charge_start = now;
		}

		if ((power_start && now-power_start>=1000) || (Input_justReleased(kButtonSleep) && GetPowerButton())) {
			powerOff();
			// return 0; // we should never reach this point
		}
		if (Input_justPressed(kButtonSleep)) {
			power_start = now;
		}

		#define kSleepDelay 30000
		if (now-cancel_start>=kSleepDelay && preventAutosleep()) cancel_start = now;

		if (now-cancel_start>=kSleepDelay || Input_justReleased(kButtonSleep)) // || Input_justPressed(kButtonMenu))
		{
			fauxSleep();
			cancel_start = SDL_GetTicks();
			power_start = 0;
			dirty = 1;
		}

		#define kWifiCheckDelay 1000
		if (!dirty && now-wifi_start>=kWifiCheckDelay) {
			if (getWifiState() != wifi_state)
				dirty = 1;
		}

		#define kNetworksDelay 1000
		#define kScanDelay 10000
		if ((page==kPageNetworks || wifi_status==1) && now-networks_start>=kNetworksDelay) {
			if (page==kPageNetworks && wifi_status!=1 && (network_count==0 || now-scan_start>=kScanDelay)) { // a scan would hold up joining
				Wifi_command("SCAN"); // the results come in a few seconds later
				scan_start = now;
			}
			Wifi_updateStatus();
			Wifi_poll();
			if (page==kPageNetworks) Networks_update();
			networks_start = now;
			dirty = 1;
		}

		int was_dirty = dirty; // dirty list (not including settings/battery)
		if (charge_changed) dirty = 1;

		int old_setting = show_setting;
		int old_value = setting_value;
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
		}

		if (old_setting && !show_setting) setting_start = SDL_GetTicks();

		if (old_value != setting_value) dirty = 1;
		else if (!old_setting && show_setting) dirty = 1;
		else if (setting_start > 0 && SDL_GetTicks() - setting_start > 500) {
			dirty = 1;
			setting_start = 0;
		}

		if (dirty) {
			SDL_FillRect(screen, NULL, 0);

			if (show_setting) {
				group_width = GFX_blitSettingsGroup(screen, show_setting==1?0:(setting_value>0?1:2), setting_value,setting_min,setting_max);
			}
			else {
				group_width = GFX_blitHardwareGroup(screen);
				wifi_start = now;
				wifi_state = lastWifiState;
			}

			if (page==kPageSettings) {
				Settings_blit(screen, group_width);
			}
			else if (page==kPageNetworks) {
				Networks_blit(screen, group_width);
			}
			else if (page==kPagePassword) {
				Password_blit(screen, group_width);
			}
			else {
				blitTitle(screen, stack->count>1 ? top->name : "Systems", group_width);
				if (total>0) {
					int selected_row = top->selected - top->start;
					for (int i=top->start,j=0; i<top->end; i++,j++) {
						Entry* entry = top->entries->items[i];
						int available_width = getListWidth(top);
						GFX_blitMenu(screen, entry->name, entry->path, entry->unique, j, selected_row, available_width);
					}
					if (top->has_covers) Cover_blit(screen, top->entries->items[top->selected]);
				}
				else {
					GFX_blitBodyCopy(screen, "Empty folder", 0,0,Screen.width,Screen.height);
				}
			}

			if (page==kPagePassword) {
				GFX_blitButtonGroup(screen, (char*[]){ "SELECT",key_layer_names[(key_layer+1)%kKeyLayerCount], NULL }, 0);
			}
			else if (can_resume && page==kPageGames) {
				GFX_blitButtonGroup(screen, (char*[]){ HINT_RESUME,"RESUME", NULL }, 0);
			}
			else {
				GFX_blitButtonGroup(screen, (char*[]){ HINT_SLEEP,GetPowerButton() ? "POWER OFF" : "SLEEP", NULL }, 0);
			}

			if (page==kPageSettings) {
				if (settings_selected==kSettingWifi || settings_selected==kSettingFtp || settings_selected==kSettingNtp || settings_selected==kSettingPowerButton) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","CHANGE", NULL }, 1);
				}
				else if (settings_selected==kSettingNetwork) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","OPEN", NULL }, 1);
				}
				else if (settings_selected==kSettingBrightness || settings_selected==kSettingVolume) {
					GFX_blitButtonGroup(screen, (char*[]){ "LEFT/RIGHT","CHANGE", NULL }, 1); // no room for B next to POWER OFF
				}
				else {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", NULL }, 1);
				}
			}
			else if (page==kPageNetworks) {
				if (network_count>0 && wifi_status!=1 && !exactMatch(networks[network_selected].ssid, wifi_ssid)) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","CONNECT", NULL }, 1);
				}
				else {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", NULL }, 1);
				}
			}
			else if (page==kPagePassword) {
				GFX_blitButtonGroup(screen, (char*[]){ "B",password[0] ? "DELETE" : "BACK", "START","OK", NULL }, 1);
			}
			else if (total==0) {
				if (stack->count>1) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", NULL }, 1);
				}
			}
			else if (stack->count>1) {
				GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","OPEN", NULL }, 1);
			}
			else {
				GFX_blitButtonGroup(screen, (char*[]){ "A","OPEN", NULL }, 1);
			}
		}

		// scroll long names
		if (total>0 && page==kPageGames) {
			int selected_row = top->selected - top->start;
			Entry* entry = top->entries->items[top->selected];
			int available_width = getListWidth(top);
			if (GFX_scrollMenu(screen, entry->name, entry->path, entry->unique, selected_row, top->selected, was_dirty, dirty, available_width)) dirty = 1;
		}

		if (dirty) {
			SDL_Flip(screen);
			dirty = 0;
		}		
		// slow down to 60fps
		unsigned long frame_duration = SDL_GetTicks() - frame_start;
		#define kTargetFrameDuration 17
		if (frame_duration<kTargetFrameDuration) SDL_Delay(kTargetFrameDuration-frame_duration);
	}

	SDL_FillRect(screen, NULL, 0);
	SDL_Flip(screen);

	Menu_quit();
	Settings_quit();
	Cover_quit();
	GFX_quit();

	SDL_Quit();
	QuitSettings();
}
