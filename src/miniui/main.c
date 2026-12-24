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
#include <sys/statvfs.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <math.h>
#include <pthread.h>
#include <errno.h>
#include <netdb.h>
#include <strings.h>
#include <zlib.h>
#include <mbedtls/ssl.h>
#include <mbedtls/net_sockets.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/sha256.h>
#include <psa/crypto.h>

#include "../common/common.h"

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

static int isFbaDir(char* path) {
	char emu_name[256];
	getEmuName(path, emu_name);
	return exactMatch(emu_name, "FBA");
}

static void* libmamedb = 0;
static char* (*_fbadb_en)(char* name) = (void*)-1;
static char* getFbaTitle(char* display_name) { // the full name in the db, with its regions and versions
	if (_fbadb_en == (void*)-1) {
		if (!libmamedb) libmamedb = dlopen("libmamedb.so", RTLD_LAZY);
		if (libmamedb) _fbadb_en = dlsym(libmamedb, "fbadb_en");
		else _fbadb_en = 0;
	}
	if (_fbadb_en) _fbadb_en(display_name);
	return display_name;
}
static char* getFbaName(char* display_name) {
	getFbaTitle(display_name);
	trimTrailingParens(display_name); // the db names end in regions and versions too
	char* other = strstr(display_name, " / "); // and add other titles, as the Japanese one
	if (other) other[0] = '\0';
	return display_name;
}

static int isPortsDir(char* path) { // Roms/PORTS, the SD card ignores case
	char emu_name[256];
	getEmuName(path, emu_name);
	return strcasecmp(emu_name, "PORTS")==0;
}

static Entry* Entry_new(char* path, int type) {
	char display_name[256];
	getDisplayName(path, display_name);
	if (isFbaDir(path)) getFbaName(display_name);
	else if (isPortsDir(path) && type==kEntryRom) getPortName(path, display_name);
	Entry* self = malloc(sizeof(Entry));
	self->path = strdup(path);
	self->name = strdup(display_name);
	self->unique = NULL;
	self->type = type;
	self->alpha = 0;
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
	// rendering
	int selected;
	double position; // of the carousel, follows selected like a spring
	double velocity;
	int box_width; // of the widest box and spine, they space the carousel, 0 until it is shown
	int box_depth;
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
	snprintf(out_name, 256, "%s (%s)", entry->name, emu_tag);
}

static void Directory_index(Directory* self) {
	int skip_index = exactMatch(Paths.fauxRecentDir, self->path) || prefixMatch(Paths.collectionsDir, self->path); // not alphabetized
	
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
			if (a!=alpha && self->alphas->count<kIntArrayMax) { // names past z, eg. accented ones, can start a 28th group
				index = self->alphas->count;
				IntArray_push(self->alphas, i);
				alpha = a;
			}
			entry->alpha = index;
		}
		
		prior = entry;
	}
}

static void getPortValue(char* line, char* key, char* value);
static void getCoverPath(Entry* entry, char* cover_path) { // <rom dir>/Imgs/<rom name without extension>.png, the SD card ignores case
	char dir_path[256];
	strcpy(dir_path, entry->path);
	char* name = strrchr(dir_path, '/');
	name[0] = '\0';
	name += 1;
	if (entry->type==kEntryRom) {
		char* tmp = strrchr(name, '.');
		if (tmp) tmp[0] = '\0';
	}
	char* dir = dir_path;
	if (isPortsDir(entry->path) && entry->type==kEntryRom) dir = Paths.portsDir; // Onion's Roms/PORTS/Imgs, for the shortcuts of its category folders too
	snprintf(cover_path, 256, "%s/%s/%s.png", dir, kCoverDir, name);
	if (dir==Paths.portsDir && !exists(cover_path)) { // else a port's is named after its GameDir, as the Collection's two VVVVVV
		char game_dir[256] = "";
		FILE* file = fopen(entry->path, "r");
		if (!file) return;
		char line[256];
		while (fgets(line,256,file)!=NULL) getPortValue(line, "GameDir=", game_dir);
		fclose(file);
		if (game_dir[0]) snprintf(cover_path, 256, "%s/%s/%s.png", dir, kCoverDir, game_dir);
	}
}

static Array* getRoot(void);
static Array* getRecents(void);
static Array* getCollection(char* path);
static Array* getDiscs(char* path);
static Array* getPorts(void);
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
	else if (!exactMatch(path, Paths.collectionsDir) && prefixMatch(Paths.collectionsDir, path)) {
		self->entries = getCollection(path);
	}
	else if (suffixMatch(".m3u", path)) {
		self->entries = getDiscs(path);
	}
	else if (exactMatch(path, Paths.portsDir)) {
		self->entries = getPorts();
	}
	else {
		self->entries = getEntries(path);
	}
	self->alphas = IntArray_new();
	self->selected = selected;
	self->position = selected;
	self->velocity = 0;
	self->box_width = 0;
	self->box_depth = 0;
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
static void Directory_step(Directory* self, int step) { // selects the next entry, wraps around, the carousel turns on from where it is
	int count = self->entries->count;
	int selected = self->selected + step;
	int wrapped = ((selected % count) + count) % count;
	self->position += wrapped - selected;
	self->selected = wrapped;
}
static void Directory_jump(Directory* self, int selected) { // selects any entry, the carousel turns by one box at most
	double offset = selected - self->position;
	if (offset>1) offset = 1;
	else if (offset<-1) offset = -1;
	self->position = selected - offset;
	self->selected = selected;
}
#define kSpring 16 // per second, how fast the carousel follows the selection
static int Directory_turn(Directory* self, double dt) { // moves the carousel towards the selected entry like a critically damped spring, returns 1 while it moves
	if (fabs(self->position-self->selected)<=0.0005 && fabs(self->velocity)<=0.0005) return 0;
	double h = dt / 4;
	for (int i=0; i<4; i++) {
		double acceleration = -kSpring*kSpring*(self->position-self->selected) - 2*kSpring*self->velocity;
		self->velocity += acceleration * h;
		self->position += self->velocity * h;
	}
	if (fabs(self->position-self->selected)<0.0005 && fabs(self->velocity)<0.0005) {
		self->position = self->selected;
		self->velocity = 0;
	}
	return 1;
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
static void Recent_free(Recent* self) {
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
static void RecentArray_free(Array* self) {
	for (int i=0; i<self->count; i++) {
		Recent_free(self->items[i]);
	}
	Array_free(self);
}

///////////////////////////////////////

static Directory* top;
static Array* stack; // DirectoryArray, the root, a shelf and its subfolders
static Directory** shelves; // the Directory of each root entry once shown, the stack borrows the one shown
static Array* recents; // RecentArray

static int quit = 0;
static int can_resume = 0;
static int should_resume = 0; // set to 1 on kButtonResume but only if can_resume==1
static char slot_path[256];

static int restore_depth = -1;
static int restore_relative = -1;
static int restore_selected = 0;

///////////////////////////////////////

#define kMaxRecents 21 // a multiple of all menu rows
static void saveRecents(void) {
	size_t size = 1;
	for (int i=0; i<recents->count; i++) {
		Recent* recent = recents->items[i];
		size += strlen(recent->path) + 1;
	}
	char* contents = malloc(size);
	if (!contents) return;
	char* end = contents;
	*end = '\0';
	for (int i=0; i<recents->count; i++) {
		Recent* recent = recents->items[i];
		end += sprintf(end, "%s\n", recent->path);
	}
	putFileAtomic(Paths.recentPath, contents);
	free(contents);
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

static int hasCollections(void) {
	int has = 0;
	if (!exists(Paths.collectionsDir)) return has;
	
	DIR *dh = opendir(Paths.collectionsDir);
	if (!dh) return has; // eg. a file named Collections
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
	return has;
}
static int hasPorts(void) {
	int has = 0;
	if (!hasEmu("PORTS")) return has;
	Array* ports = getPorts();
	has = ports->count>0;
	EntryArray_free(ports);
	return has;
}
static Array* getRoot(void) {
	Array* root = Array_new();

	if (hasRecents()) Array_push(root, Entry_new(Paths.fauxRecentDir, kEntryDir));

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
			if (isPortsDir(dp->d_name)) continue; // a shelf after the systems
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

	if (hasCollections()) { // each collection is a shelf of its own, before the systems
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
				Array_push(root, collections->items[i]);
			}
			Array_free(collections); // just free the array part, root now owns collections entries
			closedir(dh);
		}
	}

	// add systems to root
	for (int i=0; i<entries->count; i++) {
		Array_push(root, entries->items[i]);
	}
	Array_free(entries); // root now owns entries' entries

	if (hasPorts()) Array_push(root, Entry_new(Paths.portsDir, kEntryDir));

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

static void getPortValue(char* line, char* key, char* value) { // the first line key="value" sets it, as Onion's import.sh greps it
	if (value[0]) return;
	while (isblank(*line)) line += 1;
	if (strncmp(line, key, strlen(key))) return;
	char* start = strchr(line, '"');
	char* end = strrchr(line, '"');
	if (!start || end==start) return;
	start += 1;
	int length = end - start;
	if (length>255) length = 255;
	strncpy(value, start, length);
	value[length] = '\0';
}
static int hasPortFile(char* dir_path, char* file_name, int depth) { // as find <dir> -maxdepth <depth> -type f -iname <file>
	int has = 0;
	DIR *dh = opendir(dir_path);
	if (dh!=NULL) {
		struct dirent *dp;
		char full_path[256];
		while(!has && (dp = readdir(dh)) != NULL) {
			if (dp->d_type==DT_REG) has = strcasecmp(dp->d_name, file_name)==0;
			else if (dp->d_type==DT_DIR && depth>1 && !exactMatch(dp->d_name, ".") && !exactMatch(dp->d_name, "..")) {
				snprintf(full_path, sizeof(full_path), "%s/%s", dir_path, dp->d_name);
				has = hasPortFile(full_path, file_name, depth-1);
			}
		}
		closedir(dh);
	}
	return has;
}
static int isPortReady(char* path) { // a shortcut with its data in Roms/PORTS/Games, checked as Onion's import.sh does for .port and .notfound alike
	char game_dir[256] = "";
	char rom_dir[256] = "";
	char data_file[256] = "";
	char game_file[256] = "";
	char rom_file[256] = "";
	char core[256] = "";
	FILE* file = fopen(path, "r");
	if (!file) return 0;
	char line[256];
	while (fgets(line,256,file)!=NULL) {
		if (strstr(line, "launch_python2.sh")) { // box-os has no Python
			fclose(file);
			return 0;
		}
		getPortValue(line, "GameDir=", game_dir);
		getPortValue(line, "RomDir=", rom_dir);
		getPortValue(line, "GameDataFile=", data_file);
		getPortValue(line, "GameExecutable=", game_file);
		getPortValue(line, "RomFile=", rom_file);
		getPortValue(line, "Core=", core);
	}
	fclose(file);

	char dir_path[256];
	char* dir = game_dir[0] ? game_dir : rom_dir;
	if (dir[0]) snprintf(dir_path, sizeof(dir_path), "%s/Games/%s", Paths.portsDir, dir); // miyoo64's climbs to App/<game>
	else snprintf(dir_path, sizeof(dir_path), "%s/Emus/PORTS.pak/cores", Paths.paksDir); // a RetroArch port without a file, 2048 say, needs only its core
	char core_file[256] = "";
	if (core[0]) snprintf(core_file, sizeof(core_file), "%s_libretro.so", core);
	char* name = data_file[0] ? data_file : game_file[0] ? game_file : rom_file[0] ? rom_file : core_file;
	if (!name[0]) return 0;
	return hasPortFile(dir_path, name, 2);
}
static void addPorts(Array* entries, char* path) { // the shortcuts of a folder and of its category folders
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
			if (dp->d_type==DT_DIR) addPorts(entries, full_path);
			else if ((suffixMatch(".port", dp->d_name) || suffixMatch(".notfound", dp->d_name)) && isPortReady(full_path)) {
				Array_push(entries, Entry_new(full_path, kEntryRom));
			}
		}
		closedir(dh);
	}
}
static Array* getPorts(void) {
	Array* entries = Array_new();
	char path[256];
	snprintf(path, sizeof(path), "%s/Shortcuts", Paths.portsDir);
	addPorts(entries, path);
	EntryArray_sort(entries);
	return entries;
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

static void saveLast(char* path);
static void loadLast(void);

static int autoResume(void) {
	// NOTE: bypasses recents

	if (!exists(kAutoResumePath)) return 0;
	if (isBatteryEmpty()) return 0; // the launcher powers off right away, the quicksave is resumed on the next start with enough charge
	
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
	if (top && top->entries->count>0) {
		if (restore_depth==stack->count && top->selected==restore_relative) {
			selected = restore_selected;
		}
	}
	
	top = Directory_new(path, selected);

	Array_push(stack, top);
}
static void closeDirectory(void) { // a subfolder, never the shelf
	restore_selected = top->selected;
	DirectoryArray_pop(stack);
	restore_depth = stack->count;
	top = stack->items[stack->count-1];
	restore_relative = top->selected;
}
static Directory* getShelf(int index) { // of a root entry, opened the first time
	if (!shelves[index]) {
		Directory* root = stack->items[0];
		Entry* entry = root->entries->items[index];
		shelves[index] = Directory_new(entry->path, 0);
	}
	return shelves[index];
}
static void Shelf_step(int step) { // shows the shelf above or below, call with only a shelf open
	restore_depth = -1; // the selection to restore belongs to a folder of the shelf shown before
	Directory* root = stack->items[0];
	Directory_step(root, step);
	top = getShelf(root->selected);
	stack->items[1] = top;
}

static void Entry_open(Entry* self) {
	if (self->type==kEntryRom) {
		char *last = NULL;
		char last_path[256]; // outside the if, openRom() uses it
		if (prefixMatch(Paths.collectionsDir, top->path)) {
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
	if (exactMatch(top->path, Paths.fauxRecentDir)) {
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
	char filename[256] = "";
	tmp = strrchr(last_path, '/');
	if (tmp) strcpy(filename, tmp);
	
	Array* last = Array_new();
	while (!exactMatch(last_path, Paths.rootDir)) {
		char* slash = strrchr(last_path, '/');
		if (!slash) break; // not below Paths.rootDir, eg. an empty file
		Array_push(last, strdup(last_path));
		slash[0] = '\0';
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

			for (int i=0; i<top->entries->count; i++) {
				Entry* entry = top->entries->items[i];

				// NOTE: strlen() is required for collated_path, '\0' wasn't reading as NULL for some reason
				if (exactMatch(entry->path, path) || (strlen(collated_path) && prefixMatch(collated_path, entry->path)) || (prefixMatch(Paths.collectionsDir, full_path) && suffixMatch(filename, entry->path))) {
					top->selected = i;		
					top->position = i;
					if (last->count==0 && !exactMatch(entry->path, Paths.fauxRecentDir) && !(!exactMatch(entry->path, Paths.collectionsDir) && prefixMatch(Paths.collectionsDir, entry->path))) break; // don't show contents of auto-launch dirs
				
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

	openDirectory(Paths.rootDir, 0);
	Directory* root = top;
	shelves = calloc(root->entries->count+1, sizeof(Directory*));
	loadLast(); // restore state when available

	if (stack->count==1 && root->entries->count>0) { // starts on a shelf
		Entry* entry = root->entries->items[root->selected];
		openDirectory(entry->path, 0);
	}
	if (stack->count>1) shelves[root->selected] = stack->items[1];
}
static void Menu_quit(void) {
	RecentArray_free(recents);

	Directory* root = stack->items[0];
	int shelf_count = root->entries->count;
	while (stack->count>2) DirectoryArray_pop(stack);
	if (stack->count>1) Array_pop(stack); // the shelf, freed with the others
	DirectoryArray_free(stack);
	for (int i=0; i<shelf_count; i++) {
		if (shelves[i]) Directory_free(shelves[i]);
	}
	free(shelves);
}

///////////////////////////////////////

// carousel, the entries of a folder as boxes turning around the selected one in the middle, Up and Down switch the shelf
// the boxes only turn around their vertical axis, so each face is drawn column by column, without a GPU
// the covers decode in a thread, the selected one first, until then and without one a box shows its name on gray

#define kSlotCount 6 // the selected box and the ones beside it, the last slot is never drawn
static float slot_scales[kSlotCount] = {1, 0.8, 0.68, 0.6, 0.55, 0.52};
static float slot_dims[kSlotCount] = {1, 0.82, 0.62, 0.5, 0.42, 0.4}; // brightness
static int slot_gaps[kSlotCount] = {0, 0, 8, 6, 6, 6}; // between the boxes, the one of the neighbours is Screen.main.carousel.gap
static float slot_angles[kSlotCount]; // in radians, see Carousel_init()
#define kTurn 45 // degrees the neighbours turn, the boxes further out turn towards 90
#define kBoxScale 0.92f
#define kReflection 0.22f // of the height of a box
#define kLightY 0.482f // towards the light above the camera
#define kLightZ 0.876f
#define kLaunchZoom 220 // ms the selected box grows while the others fade
#define kLaunchFade 420 // ms until the screen is black and the entry opens
#define kMaxBoxes 32 // textures kept, the least recently used ones are painted again
#define kMaxPlaced 24 // boxes on screen, of two shelves while one slides in
#define kMaxNameLines 8
#define kMaxFontSize 32

typedef struct Shape {
	char* tag; // in parentheses of the system folder, NULL for the other systems
	int width; // of the box, Carousel_init() scales it to fill the stage
	int height;
	int depth; // of the spine, 0 without one
	float zoom; // that much larger or smaller than the stage allows, 0 for as large
} Shape;
static Shape shapes[] = {
	{"FBA",		176,240,44,1.05f}, // as deep as the Mega Drive's, like Neo Geo boxes, and 5% larger, their lid still below the title
	{"GB",		230,230,36,0.9f}, // square, like their covers, and 10% smaller, else they look larger than the upright boxes
	{"GBC",		230,230,36,0.9f},
	{"GBA",		230,230,36,0.9f},
	{"FC",		168,240,40},
	{"MD",		172,240,44},
	{"SMS",		170,240,44}, // as deep as the Mega Drive's
	{"GG",		171,240,40},
	{"PS",		212,212,16,0.95f}, // square, like their covers, and 5% smaller, a little less than the Game Boy boxes
	{"SFC",		240,168,44},
	{NULL,		180,240,40},
};
static Shape* getShape(char* path) { // of the boxes of an entry's system
	char emu_name[256];
	getEmuName(path, emu_name);
	Shape* shape = shapes;
	while (shape->tag && !exactMatch(shape->tag, emu_name)) shape++;
	return shape;
}

enum {
	kCoverWaiting, // not looked for yet
	kCoverLoading, // in the thread
	kCoverDone, // shown, or there is none
};
typedef struct Box {
	char path[256]; // of the entry, empty while unused
	char name[256]; // on the spine, and on the front without a cover
	int width; // of the front, a cover keeps its own shape inside the system's box
	int height;
	int depth; // of the spine, 0 without one
	uint16_t* front; // RGB565, column by column
	uint16_t* spine; // NULL without one
	uint16_t lid;
	int cover; // kCover*
	int covered; // painted with its cover, else with its name
	unsigned long used; // the last frame that showed or wanted it
} Box;
static Box boxes[kMaxBoxes];
static unsigned long box_frame = 0;
static TTF_Font* name_font; // on the front without a cover
static TTF_Font* spine_fonts[kMaxFontSize]; // by size, a narrow spine needs a smaller one

static pthread_t cover_thread;
static pthread_mutex_t cover_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cover_cond = PTHREAD_COND_INITIALIZER;
static int cover_state = 0; // 0:idle,1:requested,2:decoded
static int cover_quit = 0;
static char cover_box[256]; // path of the entry whose cover is requested
static char cover_path[256];
static int cover_width; // of the system's box, the cover fits inside
static int cover_height;
static SDL_Surface* cover_image; // decoded, NULL without
static uint32_t cover_average; // its color, 0xRRGGBB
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
static SDL_Surface* fitImage(SDL_Surface* image, int width, int height) { // into width x height, keeps its shape
	double scale = (double)width / image->w;
	if ((double)height / image->h < scale) scale = (double)height / image->h;
	int fitted_width = image->w * scale + 0.5;
	int fitted_height = image->h * scale + 0.5;
	if (fitted_width<8) fitted_width = 8;
	if (fitted_height<8) fitted_height = 8;
	return scaleImage(image, fitted_width, fitted_height);
}
static SDL_Surface* loadCover(char* path, int width, int height, uint32_t* average) { // fitted into width x height, keeps its shape, NULL without one
	if (!exists(path)) return NULL;
	
	SDL_Surface* image = IMG_Load(path);
	if (!image) {
		printf("IMG_Load: %s\n", IMG_GetError());
		return NULL;
	}
	
	SDL_Surface* fitted = fitImage(image, width, height);
	SDL_FreeSurface(image);

	uint64_t a = 0, r = 0, g = 0, b = 0; // the colors weighted by their alpha
	uint32_t* px = fitted->pixels;
	int stride = fitted->pitch / 4;
	for (int y=0; y<fitted->h; y++) {
		for (int x=0; x<fitted->w; x++) {
			uint32_t c = px[y * stride + x];
			uint32_t alpha = c >> 24;
			a += alpha;
			r += ((c >> 16) & 0xff) * alpha;
			g += ((c >> 8) & 0xff) * alpha;
			b += (c & 0xff) * alpha;
		}
	}
	*average = a ? (r / a) << 16 | (g / a) << 8 | (b / a) : 0;
	return fitted;
}
static void* coverThread(void* arg) { // decodes the requested cover, one at a time
	pthread_mutex_lock(&cover_mutex);
	while (!cover_quit) {
		if (cover_state!=1) {
			pthread_cond_wait(&cover_cond, &cover_mutex);
			continue;
		}
		char path[256];
		strcpy(path, cover_path);
		int width = cover_width;
		int height = cover_height;
		pthread_mutex_unlock(&cover_mutex);

		uint32_t average = 0;
		SDL_Surface* image = loadCover(path, width, height, &average);

		pthread_mutex_lock(&cover_mutex);
		cover_image = image;
		cover_average = average;
		cover_state = 2;
	}
	pthread_mutex_unlock(&cover_mutex);
	return NULL;
}

static uint16_t* getColumns(SDL_Surface* canvas, int on_side) { // RGB565 column by column, on_side: a spine painted lying, its text upright, the top of the text becomes the last column
	int width = on_side ? canvas->h : canvas->w;
	int height = on_side ? canvas->w : canvas->h;
	uint16_t* columns = malloc(width * height * sizeof(uint16_t));
	uint32_t* px = canvas->pixels;
	int stride = canvas->pitch / 4;
	for (int u=0; u<width; u++) {
		for (int v=0; v<height; v++) {
			uint32_t c = on_side ? px[(canvas->h - 1 - u) * stride + v] : px[v * stride + u];
			columns[u * height + v] = ((c >> 8) & 0xf800) | ((c >> 5) & 0x07e0) | ((c >> 3) & 0x001f);
		}
	}
	return columns;
}
static void lightenBorder(SDL_Surface* canvas) { // a faint light edge around the front
	uint32_t* px = canvas->pixels;
	int stride = canvas->pitch / 4;
	for (int y=0; y<canvas->h; y++) {
		int step = (y==0 || y==canvas->h-1 || canvas->w<2) ? 1 : canvas->w-1; // the whole first and last row, the ends of the others
		for (int x=0; x<canvas->w; x+=step) {
			uint32_t c = px[y * stride + x];
			int r = (c >> 16) & 0xff;
			int g = (c >> 8) & 0xff;
			int b = c & 0xff;
			r += (255 - r) * 14 / 100;
			g += (255 - g) * 14 / 100;
			b += (255 - b) * 14 / 100;
			px[y * stride + x] = r << 16 | g << 8 | b;
		}
	}
}
static int wrapName(char* name, int max_width, char lines[][256]) { // at spaces, a word wider than max_width gets a line of its own, returns the number of lines
	char text[256];
	strcpy(text, name);
	int count = 1;
	lines[0][0] = '\0';
	char* word = text;
	while (word) {
		char* next = strchr(word, ' ');
		if (next) *next++ = '\0';
		char* line = lines[count-1];
		char joined[256];
		if (line[0]) snprintf(joined, sizeof(joined), "%s %s", line, word);
		else snprintf(joined, sizeof(joined), "%s", word);
		int width = 0;
		TTF_SizeUTF8(name_font, joined, &width, NULL);
		if (line[0] && width>max_width && count<kMaxNameLines) {
			count += 1;
			snprintf(lines[count-1], 256, "%s", word);
		}
		else strcpy(line, joined);
		word = next;
	}
	return count;
}
static void paintName(SDL_Surface* canvas, char* name) { // gray, wrapped and centered
	char lines[kMaxNameLines][256];
	int count = wrapName(name, canvas->w - (2 * Screen.main.carousel.name_ox), lines);
	int line_height = Screen.main.carousel.name_line_height;
	int y = (canvas->h / 2) - (count * line_height / 2) + Screen.main.carousel.name_oy - TTF_FontAscent(name_font);
	for (int i=0; i<count; i++) {
		if (!lines[i][0]) continue;
		SDL_Surface* text = TTF_RenderUTF8_Blended(name_font, lines[i], (SDL_Color){GRAY_TRIAD});
		if (!text) continue;
		SDL_BlitSurface(text, NULL, canvas, &(SDL_Rect){(canvas->w - text->w) / 2, y + (i * line_height)});
		SDL_FreeSurface(text);
	}
}
static TTF_Font* getSpineFont(int size) {
	if (size<1) size = 1;
	if (size>=kMaxFontSize) size = kMaxFontSize-1;
	if (!spine_fonts[size]) spine_fonts[size] = GFX_openFont(size);
	return spine_fonts[size];
}
static void paintSpine(SDL_Surface* canvas, char* name, SDL_Color ink) { // lying, the name runs along it, squeezed when it is too long
	int size = canvas->h - 4;
	if (size>Screen.main.carousel.spine_size) size = Screen.main.carousel.spine_size;
	TTF_Font* font = getSpineFont(size);
	int max_width = canvas->w - (2 * Screen.main.carousel.spine_oy);
	if (!font || !name[0] || max_width<1) return;
	
	SDL_Surface* text = TTF_RenderUTF8_Blended(font, name, ink);
	if (!text) return;
	if (text->w>max_width) {
		SDL_Surface* squeezed = scaleImage(text, max_width, text->h);
		SDL_FreeSurface(text);
		text = squeezed;
	}
	SDL_BlitSurface(text, NULL, canvas, &(SDL_Rect){Screen.main.carousel.spine_oy, (canvas->h - text->h) / 2});
	SDL_FreeSurface(text);
}
static uint16_t getRGB565(uint32_t rgb) {
	return ((rgb >> 8) & 0xf800) | ((rgb >> 5) & 0x07e0) | ((rgb >> 3) & 0x001f);
}
static void Box_paint(Box* self, SDL_Surface* cover, uint32_t average) { // its textures, with the colors of the cover or gray without one
	Shape* shape = getShape(self->path);
	self->covered = cover!=NULL;
	self->width = cover ? cover->w : shape->width;
	self->height = cover ? cover->h : shape->height;
	self->depth = shape->depth;
	if (self->front) free(self->front);
	if (self->spine) free(self->spine);
	self->front = NULL;
	self->spine = NULL;

	uint32_t spine_rgb = 0x1e1e1e;
	uint32_t lid_rgb = 0x2a2a2a;
	SDL_Color ink = {GRAY_TRIAD};
	if (cover) { // darker than the cover, the lid a little lighter than the spine
		int r = (((average >> 16) & 0xff) * 65 + 50) / 100;
		int g = (((average >> 8) & 0xff) * 65 + 50) / 100;
		int b = ((average & 0xff) * 65 + 50) / 100;
		spine_rgb = r << 16 | g << 8 | b;
		if ((r * 299) + (g * 587) + (b * 114) > 150000) ink = (SDL_Color){0x2b,0x21,0x18};
		else ink = (SDL_Color){WHITE_TRIAD};
		r += ((255 - r) * 22 + 50) / 100;
		g += ((255 - g) * 22 + 50) / 100;
		b += ((255 - b) * 22 + 50) / 100;
		lid_rgb = r << 16 | g << 8 | b;
	}
	self->lid = getRGB565(lid_rgb);

	SDL_Surface* canvas = SDL_CreateRGBSurface(SDL_SWSURFACE, self->width, self->height, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0);
	SDL_FillRect(canvas, NULL, SDL_MapRGB(canvas->format, 0x26,0x26,0x26));
	if (cover) SDL_BlitSurface(cover, NULL, canvas, NULL);
	else paintName(canvas, self->name);
	lightenBorder(canvas);
	self->front = getColumns(canvas, 0);
	SDL_FreeSurface(canvas);

	if (self->depth>0) {
		canvas = SDL_CreateRGBSurface(SDL_SWSURFACE, self->height, self->depth, 32, 0x00ff0000, 0x0000ff00, 0x000000ff, 0);
		SDL_FillRect(canvas, NULL, SDL_MapRGB(canvas->format, spine_rgb >> 16, (spine_rgb >> 8) & 0xff, spine_rgb & 0xff));
		paintSpine(canvas, self->name, ink);
		self->spine = getColumns(canvas, 1);
		SDL_FreeSurface(canvas);
	}
}
static Box* findBox(char* path) {
	for (int i=0; i<kMaxBoxes; i++) {
		if (boxes[i].path[0] && exactMatch(boxes[i].path, path)) return &boxes[i];
	}
	return NULL;
}
static Box* Box_new(Entry* entry) { // takes an unused box or the least recently used one, shows the name until the cover is decoded
	Box* box = NULL;
	for (int i=0; i<kMaxBoxes; i++) {
		Box* candidate = &boxes[i];
		if (!candidate->path[0]) {
			box = candidate;
			break;
		}
		if (!box || candidate->used<box->used) box = candidate;
	}
	
	char* name = entry->name;
	trimSortingMeta(&name);
	strcpy(box->path, entry->path);
	int i = 0;
	for (; name[i] && i<(int)sizeof(box->name)-1; i++) box->name[i] = toupper((unsigned char)name[i]);
	box->name[i] = '\0';
	box->cover = kCoverWaiting;
	box->used = box_frame;
	Box_paint(box, NULL, 0);
	return box;
}

typedef struct Corner {
	float x; // on screen, from the middle of the box
	float w; // distance from the camera
	float k; // scale by the distance
} Corner;
enum {
	kFrontLeft,
	kFrontRight,
	kBackLeft,
	kBackRight,
};
static void getCorners(float width, float depth, float scale, float angle, Corner* corners) { // of the bottom of a box turned around its inner front edge
	float c = cosf(angle);
	float s = sinf(angle);
	float px = angle>0 ? -width/2 : (angle<0 ? width/2 : 0);
	float pz = depth/2;
	float xs[4] = {-width/2, width/2, -width/2, width/2};
	float zs[4] = {depth/2, depth/2, -depth/2, -depth/2};
	for (int i=0; i<4; i++) {
		float ux = xs[i] - px;
		float uz = zs[i] - pz;
		float xr = px + (ux * c) + (uz * s);
		float zr = pz - (ux * s) + (uz * c);
		corners[i].w = Screen.main.carousel.perspective - zr;
		corners[i].k = Screen.main.carousel.perspective / corners[i].w;
		corners[i].x = scale * xr * corners[i].k;
	}
}
static void getExtents(float width, float depth, float scale, float angle, float* left, float* right) { // of a box on screen, from its middle
	Corner corners[4];
	getCorners(width, depth, scale, angle, corners);
	*left = *right = corners[0].x;
	for (int i=1; i<4; i++) {
		if (corners[i].x<*left) *left = corners[i].x;
		if (corners[i].x>*right) *right = corners[i].x;
	}
}
static inline uint16_t shade(uint16_t c, int brightness) { // 256 keeps the color
	int r = ((c >> 11) * brightness) >> 8;
	int g = (((c >> 5) & 63) * brightness) >> 8;
	int b = ((c & 31) * brightness) >> 8;
	if (r>31) r = 31;
	if (g>63) g = 63;
	if (b>31) b = 31;
	return (r << 11) | (g << 5) | b;
}
static void blitFace(uint16_t* pixels, int pitch, uint16_t* texture, int tw, int th, Corner* a, Corner* b, float horizon, float scale, float camera, int brightness, int edge, float edge_amount) { // column by column from corner a (u=0) to b (u=tw) and its reflection, edge=1:bright at a,2:bright at b, edge_amount: how bright, 0 to 1
	float span = b->x - a->x;
	if (span<0.01f) return; // seen from behind, or edge on
	float iwa = 1 / a->w;
	float iwb = 1 / b->w;
	float yta = horizon + (scale * (camera - th) * a->k);
	float yba = horizon + (scale * camera * a->k);
	float ytb = horizon + (scale * (camera - th) * b->k);
	float ybb = horizon + (scale * camera * b->k);
	int x0 = ceilf(fminf(a->x, b->x) - 0.5f);
	int x1 = ceilf(fmaxf(a->x, b->x) - 0.5f);
	if (x0<0) x0 = 0;
	if (x1>Screen.width) x1 = Screen.width;
	float aspan = fabsf(span);
	int full_brightness = (int)((brightness * 1.45f) + 0.5f) + 24;
	int edge_brightness = brightness + (int)(((full_brightness - brightness) * edge_amount) + 0.5f);
	for (int x=x0; x<x1; x++) {
		float t = (x + 0.5f - a->x) / span;
		if (t<0 || t>1) continue;
		float iw = iwa + ((iwb - iwa) * t);
		int u = tw * iwb * t / iw; // perspective correct
		if (u>=tw) u = tw-1;
		float yt = yta + ((ytb - yta) * t);
		float yb = yba + ((ybb - yba) * t);
		float height = yb - yt;
		if (height<=0) continue;
		int bright = brightness;
		if ((edge==1 && t*aspan<1) || (edge==2 && (1-t)*aspan<1)) bright = edge_brightness;
		uint16_t* column = texture + (u * th);
		float vs = th / height;
		int y0 = ceilf(yt - 0.5f);
		int y1 = ceilf(yb - 0.5f);
		if (y0<0) y0 = 0;
		if (y1>Screen.height) y1 = Screen.height;
		for (int y=y0; y<y1; y++) {
			int v = (y + 0.5f - yt) * vs;
			if (v>=th) v = th-1;
			pixels[(y * pitch) + x] = shade(column[v], bright);
		}

		// mirrored under the box, darker towards the floor
		int r0 = ceilf(yb - 0.5f);
		int r1 = ceilf(yb + (height * kReflection) - 0.5f);
		if (r0<0) r0 = 0;
		if (r1>Screen.height) r1 = Screen.height;
		for (int y=r0; y<r1; y++) {
			float d = (y + 0.5f - yb) / height;
			int v = th - 1 - (int)(d * th);
			if (v<0) v = 0;
			int reflection_brightness = brightness * 0.32f * (1 - (d / kReflection));
			if (reflection_brightness<0) reflection_brightness = 0;
			pixels[(y * pitch) + x] = shade(column[v], reflection_brightness);
		}
	}
}
static void blitLid(uint16_t* pixels, int pitch, float* xs, float* ys, uint16_t color) { // filled column by column between the edges of the quad
	float min_x = xs[0];
	float max_x = xs[0];
	for (int i=1; i<4; i++) {
		if (xs[i]<min_x) min_x = xs[i];
		if (xs[i]>max_x) max_x = xs[i];
	}
	int x0 = ceilf(min_x - 0.5f);
	int x1 = ceilf(max_x - 0.5f);
	if (x0<0) x0 = 0;
	if (x1>Screen.width) x1 = Screen.width;
	for (int x=x0; x<x1; x++) {
		float xc = x + 0.5f;
		float lo = 1e9f;
		float hi = -1e9f;
		for (int i=0; i<4; i++) {
			int j = (i + 1) % 4;
			if (fabsf(xs[j] - xs[i])<1e-6f || xc<fminf(xs[i], xs[j]) || xc>fmaxf(xs[i], xs[j])) continue;
			float y = ys[i] + ((ys[j] - ys[i]) * (xc - xs[i]) / (xs[j] - xs[i]));
			if (y<lo) lo = y;
			if (y>hi) hi = y;
		}
		if (lo>hi) continue;
		int y0 = ceilf(lo - 0.5f);
		int y1 = ceilf(hi - 0.5f);
		if (y0<0) y0 = 0;
		if (y1>Screen.height) y1 = Screen.height;
		for (int y=y0; y<y1; y++) {
			pixels[(y * pitch) + x] = color;
		}
	}
}
static float getLight(float ny, float nz) { // of a face by its normal, the light comes from above the camera
	float d = (ny * kLightY) + (nz * kLightZ);
	return 0.3f + (0.7f * (d>0 ? d : 0));
}

typedef struct Placed { // a box where it stands this frame
	Box* box;
	float distance; // from the selected slot, the farthest are drawn first
	float scale;
	float angle;
	float x; // of its middle
	float floor_y;
	float dim;
} Placed;
static int getBrightness(float light, float dim) {
	return (256 * light * dim) + 0.5f;
}
static void blitBox(uint16_t* pixels, int pitch, Placed* placed) {
	Box* box = placed->box;
	float camera = box->height + Screen.main.carousel.lid; // above the floor, so the lid shows
	float horizon = placed->floor_y - (placed->scale * camera);
	Corner corners[4];
	getCorners(box->width, box->depth, placed->scale, placed->angle, corners);
	for (int i=0; i<4; i++) {
		corners[i].x += placed->x;
	}
	float c = cosf(placed->angle);
	float s = sinf(placed->angle);
	float edge_amount = placed->distance<1 ? placed->distance : 1; // the bright edges fade in as the box turns away from the middle, so nothing pops when it settles

	if (box->depth>0) {
		int order[4] = {kFrontLeft, kFrontRight, kBackRight, kBackLeft};
		float xs[4];
		float ys[4];
		for (int i=0; i<4; i++) {
			Corner* corner = &corners[order[i]];
			xs[i] = corner->x;
			ys[i] = horizon + (placed->scale * (camera - box->height) * corner->k);
		}
		blitLid(pixels, pitch, xs, ys, shade(box->lid, getBrightness(getLight(1, 0), placed->dim)));
	}
	if (box->depth>0 && placed->angle>0.0001f) {
		blitFace(pixels, pitch, box->spine, box->depth, box->height, &corners[kBackLeft], &corners[kFrontLeft], horizon, placed->scale, camera, getBrightness(getLight(0, s) * 0.85f, placed->dim), 2, edge_amount);
	}
	if (box->depth>0 && placed->angle<-0.0001f) {
		blitFace(pixels, pitch, box->spine, box->depth, box->height, &corners[kFrontRight], &corners[kBackRight], horizon, placed->scale, camera, getBrightness(getLight(0, -s) * 0.85f, placed->dim), 1, edge_amount);
	}
	int edge = placed->angle>0.0001f ? 1 : (placed->angle<-0.0001f ? 2 : 0); // the corner towards the middle
	blitFace(pixels, pitch, box->front, box->width, box->height, &corners[kFrontLeft], &corners[kFrontRight], horizon, placed->scale, camera, getBrightness(getLight(0, c), placed->dim), edge, edge_amount);
}

static float lerp(float a, float b, float f) {
	return a + ((b - a) * f);
}
static int placeShelf(Directory* dir, float oy, float zoom, Placed* placed, int count) { // adds the boxes that show, oy: a shelf sliding in from above or below, zoom: of the launch
	int total = dir->entries->count;
	if (!total) return count;
	if (!dir->box_width) { // the widest box and spine, the slots are spaced by them
		for (int i=0; i<total; i++) {
			Entry* entry = dir->entries->items[i];
			Shape* shape = getShape(entry->path);
			if (shape->width>dir->box_width) dir->box_width = shape->width;
			if (shape->depth>dir->box_depth) dir->box_depth = shape->depth;
		}
	}
	
	float offsets[kSlotCount]; // of the slots from the middle of the screen
	float left, right, prior_right;
	getExtents(dir->box_width, dir->box_depth, slot_scales[0] * kBoxScale, 0, &left, &prior_right);
	offsets[0] = 0;
	for (int k=1; k<kSlotCount; k++) {
		getExtents(dir->box_width, dir->box_depth, slot_scales[k] * kBoxScale, slot_angles[k], &left, &right);
		int gap = k==1 ? Screen.main.carousel.gap : slot_gaps[k];
		offsets[k] = offsets[k-1] + prior_right - left + gap;
		if (k==1) { // wide boxes: the gap shrinks, so the neighbours stay on screen
			float edge = (Screen.width / 2) - right - Screen.main.carousel.edge_ox;
			if (offsets[k]>edge) offsets[k] = edge;
		}
		if (k==2) { // three boxes show, the next one waits just past the screen edge
			float edge = (Screen.width / 2) - left + Screen.main.carousel.edge_ox;
			if (offsets[k]<edge) offsets[k] = edge;
		}
		prior_right = right;
	}

	int window = total<=12 ? total : 12; // the entries around the selected one
	int first = total<=12 ? 0 : (int)floor(dir->position) - 5;
	for (int j=0; j<window && count<kMaxPlaced; j++) {
		int i = (((first + j) % total) + total) % total;
		double o = fmod(i - dir->position, total);
		if (o<0) o += total;
		if (o>=total/2.0) o -= total;
		float a = fabs(o);
		if (a>=kSlotCount-1) continue;
		int k = a;
		float f = a - k;
		int sign = o>0 ? 1 : (o<0 ? -1 : 0);
		float scale = lerp(slot_scales[k], slot_scales[k+1], f) * kBoxScale;
		float dim = lerp(slot_dims[k], slot_dims[k+1], f);
		if (zoom>0) {
			if (dir==top && i==top->selected) scale *= 1 + (0.08f * zoom);
			else dim *= 1 - zoom;
		}
		float angle = sign * lerp(slot_angles[k], slot_angles[k+1], f);
		float x = (Screen.width / 2) + (sign * lerp(offsets[k], offsets[k+1], f));

		Entry* entry = dir->entries->items[i];
		Box* box = findBox(entry->path);
		Shape* shape = getShape(entry->path);
		int width = box ? box->width : shape->width;
		int height = box ? box->height : shape->height;
		getExtents(width, shape->depth, scale, angle, &left, &right);
		if (x+left>Screen.width || x+right<0) continue;
		float lift = a<1 ? Screen.main.carousel.lift * (1 - a) : 0;
		float floor_y = Screen.main.carousel.floor_y - lift + oy;
		if (floor_y - (height * scale * 1.3f) > Screen.height || floor_y + (height * scale * kReflection) < 0) continue;

		if (!box) box = Box_new(entry);
		box->used = box_frame;
		placed[count++] = (Placed){box, a, scale, angle, x, floor_y, dim>0 ? dim : 0};
	}
	return count;
}
static int Placed_compare(const void* a, const void* b) {
	float da = ((Placed*)a)->distance;
	float db = ((Placed*)b)->distance;
	return da<db ? 1 : (da>db ? -1 : 0);
}
static void Carousel_blit(SDL_Surface* surface, float zoom) { // the boxes and the name of the selected one, of both shelves while one slides in, zoom: of the launch
	Directory* dirs[2];
	float oys[2];
	int dir_count = 0;
	if (stack->count==2) {
		Directory* root = stack->items[0];
		int total = root->entries->count;
		for (int j=0; j<total && dir_count<2; j++) {
			double v = fmod(j - root->position, total);
			if (v<0) v += total;
			if (v>=total/2.0) v -= total;
			if (fabs(v)>=1) continue;
			dirs[dir_count] = getShelf(j);
			oys[dir_count] = v * Screen.height;
			dir_count += 1;
		}
	}
	else {
		dirs[dir_count] = top;
		oys[dir_count] = 0;
		dir_count += 1;
	}

	box_frame += 1;
	Placed placed[kMaxPlaced];
	int count = 0;
	for (int i=0; i<dir_count; i++) {
		count = placeShelf(dirs[i], oys[i], zoom, placed, count);
	}
	qsort(placed, count, sizeof(Placed), Placed_compare); // the nearer boxes cover the farther ones

	if (SDL_MUSTLOCK(surface)) SDL_LockSurface(surface);
	for (int i=0; i<count; i++) {
		blitBox(surface->pixels, surface->pitch / 2, &placed[i]);
	}
	if (SDL_MUSTLOCK(surface)) SDL_UnlockSurface(surface);

	for (int i=0; i<dir_count; i++) {
		Directory* dir = dirs[i];
		if (!dir->entries->count) continue;
		Entry* entry = dir->entries->items[dir->selected];
		char* name = entry->unique ? entry->unique : entry->name;
		trimSortingMeta(&name);
		SDL_Surface* text = GFX_getText(name, 1, 0);
		if (!text) continue;
		SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){(Screen.width - text->w) / 2, floorf(Screen.main.carousel.title_y + oys[i] + 0.5f)});
		SDL_FreeSurface(text);
	}
}
static void Carousel_fade(SDL_Surface* surface, float amount) { // the whole screen towards black, 1 is black
	int brightness = 256 * (1 - amount);
	if (brightness<0) brightness = 0;
	if (SDL_MUSTLOCK(surface)) SDL_LockSurface(surface);
	for (int y=0; y<surface->h; y++) {
		uint16_t* row = (uint16_t*)((uint8_t*)surface->pixels + (y * surface->pitch));
		for (int x=0; x<surface->w; x++) {
			row[x] = shade(row[x], brightness);
		}
	}
	if (SDL_MUSTLOCK(surface)) SDL_UnlockSurface(surface);
}
static int Carousel_turn(double dt) { // all shelves and the open subfolder, returns 1 while one moves
	Directory* root = stack->items[0];
	int moving = Directory_turn(root, dt);
	for (int i=0; i<root->entries->count; i++) {
		if (shelves[i] && Directory_turn(shelves[i], dt)) moving = 1;
	}
	if (stack->count>2 && Directory_turn(top, dt)) moving = 1;
	return moving;
}
static int Carousel_load(void) { // takes a decoded cover and requests the next one, returns 1 when a box changed
	pthread_mutex_lock(&cover_mutex);
	int state = cover_state;
	SDL_Surface* image = cover_image;
	uint32_t average = cover_average;
	char path[256];
	strcpy(path, cover_box);
	if (state==2) {
		cover_state = 0;
		cover_image = NULL;
	}
	pthread_mutex_unlock(&cover_mutex);

	int changed = 0;
	if (state==2) {
		Box* box = findBox(path);
		if (box) { // still kept
			if (image) {
				Box_paint(box, image, average);
				changed = 1;
			}
			box->cover = kCoverDone;
		}
		if (image) SDL_FreeSurface(image);
	}
	else if (state==1) return changed; // the thread is busy

	// the selected entry first, then its neighbours, then the selected ones of the shelves above and below
	Entry* wanted[7];
	int count = 0;
	int total = top->entries->count;
	int steps[5] = {0, 1, -1, 2, -2};
	for (int i=0; i<5 && i<total; i++) {
		wanted[count++] = top->entries->items[(((top->selected + steps[i]) % total) + total) % total];
	}
	if (stack->count==2) {
		Directory* root = stack->items[0];
		int shelf_count = root->entries->count;
		for (int i=0; i<2 && shelf_count>1; i++) {
			int index = (((root->selected + (i ? -1 : 1)) % shelf_count) + shelf_count) % shelf_count;
			Directory* shelf = shelves[index];
			if (shelf && shelf->entries->count) wanted[count++] = shelf->entries->items[shelf->selected];
		}
	}

	for (int i=0; i<count; i++) {
		Entry* entry = wanted[i];
		Box* box = findBox(entry->path);
		if (!box) box = Box_new(entry);
		box->used = box_frame;
		if (box->cover!=kCoverWaiting) continue;

		Shape* shape = getShape(entry->path);
		pthread_mutex_lock(&cover_mutex);
		strcpy(cover_box, entry->path);
		getCoverPath(entry, cover_path);
		cover_width = shape->width;
		cover_height = shape->height;
		cover_state = 1;
		pthread_cond_signal(&cover_cond);
		pthread_mutex_unlock(&cover_mutex);
		box->cover = kCoverLoading;
		break;
	}
	return changed;
}
static void Carousel_reload(void) { // the boxes painted without a cover look for it again, Settings › Covers saved new ones
	for (int i=0; i<kMaxBoxes; i++) {
		Box* box = &boxes[i];
		if (box->path[0] && box->cover==kCoverDone && !box->covered) box->cover = kCoverWaiting;
	}
}
static int isLaunchable(Entry* entry) { // opens a game rather than a folder, like openDirectory()
	if (entry->type!=kEntryDir) return 1;
	char auto_path[256];
	if (hasCue(entry->path, auto_path)) return 1;
	char* tmp = strrchr(auto_path, '.') + 1; // extension
	strcpy(tmp, "m3u"); // replace with m3u
	char disc_path[256];
	return exists(auto_path) && getFirstDisc(auto_path, disc_path);
}

static void Carousel_init(void) {
	for (int k=0; k<kSlotCount; k++) {
		float degrees = k==0 ? 0 : 90 - ((90 - kTurn) * powf(0.45f, k-1));
		slot_angles[k] = degrees * M_PI / 180;
	}
	for (Shape* shape=shapes;; shape++) { // each box as large as the stage allows, keeping its shape
		float f = fminf(Screen.main.carousel.stage_width / (shape->width * kBoxScale), Screen.main.carousel.stage_height / (shape->height * kBoxScale));
		if (shape->zoom) f *= shape->zoom;
		shape->width = roundf(shape->width * f);
		shape->height = roundf(shape->height * f);
		shape->depth = roundf(shape->depth * f);
		if (!shape->tag) break; // the last one, for the other systems
	}
	name_font = GFX_openFont(Screen.font.medium_size);
	pthread_create(&cover_thread, NULL, &coverThread, NULL);
}
static void Carousel_quit(void) {
	pthread_mutex_lock(&cover_mutex);
	cover_quit = 1;
	pthread_cond_signal(&cover_cond);
	pthread_mutex_unlock(&cover_mutex);
	pthread_join(cover_thread, NULL);
	if (cover_image) SDL_FreeSurface(cover_image);

	for (int i=0; i<kMaxBoxes; i++) {
		if (boxes[i].front) free(boxes[i].front);
		if (boxes[i].spine) free(boxes[i].spine);
	}
	TTF_CloseFont(name_font);
	for (int i=0; i<kMaxFontSize; i++) {
		if (spine_fonts[i]) TTF_CloseFont(spine_fonts[i]);
	}
}

///////////////////////////////////////

// wifi, joins networks over the control interface of wpa_supplicant, which saves them in its config
// WiFi.pak/wifi.sh switches the hardware and the services, $USERDATA_PATH/.wifi/wifi_on.txt keeps the setting,
// ftp_on.txt next to it that of FTP, ntp_off.txt and powersave_off.txt those of NTP and the power save, on without them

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
static int Covers_isLoading(void);
static void Covers_stop(void);
static void Update_stop(void);

static void Wifi_run(char* action) { // on, off, renew, ftp, ntp or powersave, in the background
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
		Covers_stop();
		Update_stop();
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
static int Wifi_isServiceOn(char* service) { // ftp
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
static int Wifi_isNtpOn(void) { // on unless ntp_off.txt
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi/ntp_off.txt", Paths.userdataDir);
	return !exists(path);
}
static void Wifi_toggleNtp(void) {
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi/ntp_off.txt", Paths.userdataDir);
	if (exists(path)) unlink(path);
	else touch(path);
	Wifi_run("ntp"); // starts or stops it to match
}
static int Wifi_isPowerSaveOn(void) { // on unless powersave_off.txt
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi/powersave_off.txt", Paths.userdataDir);
	return !exists(path);
}
static void Wifi_togglePowerSave(void) {
	char path[256];
	snprintf(path, sizeof(path), "%s/.wifi/powersave_off.txt", Paths.userdataDir);
	if (exists(path)) unlink(path);
	else touch(path);
	if (!Covers_isLoading()) Wifi_run("powersave"); // off while covers load, they switch it to the setting afterwards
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

// covers, Settings › Covers loads the missing box art from the libretro thumbnails' GitHub repositories over https:
// one listing of Named_Boxarts per system, a rom matches by its exact name, else by its name without brackets,
// "The", accents and punctuation, preferring the region chosen; one thread downloads over kept-alive connections
// while a second one fits each cover into its system's box and saves it to Imgs/<rom name>.png
// the wifi's power save is off while they load, then back to its setting

#define kCoversListingHost "api.github.com" // 60 listings an hour without an account
#define kCoversImageHost "raw.githubusercontent.com"
#define kCoversCertificates "cacert.pem" // in res, Mozilla's root certificates as curl.se extracts them
#define kHttpPoll 250 // ms a read waits before it checks whether the load stops
#define kHttpTimeout 15000 // ms without data until a request fails
#define kHttpMaxBody (16*1024*1024) // the largest listing, of the NES, is about 5 MB
#define kMaxCoverSystems 32

static char* covers_repos[][2] = { // the repository of libretro-thumbnails for a system's tag
	{"FBA", "SNK_-_Neo_Geo"}, // the Neo Geo boxes, matched by the full names of the arcade games
	{"GB", "Nintendo_-_Game_Boy"},
	{"GBC", "Nintendo_-_Game_Boy_Color"},
	{"GBA", "Nintendo_-_Game_Boy_Advance"},
	{"FC", "Nintendo_-_Nintendo_Entertainment_System"},
	{"SFC", "Nintendo_-_Super_Nintendo_Entertainment_System"},
	{"MD", "Sega_-_Mega_Drive_-_Genesis"},
	{"SMS", "Sega_-_Master_System_-_Mark_III"},
	{"GG", "Sega_-_Game_Gear"},
	{"PS", "Sony_-_PlayStation"},
	{NULL, NULL},
};
#define kCoversRegionCount 4
static char* covers_regions[kCoversRegionCount] = {"Europe", "USA", "Japan", "World"};

enum {
	kHttpsErrorNone,
	kHttpsErrorNetwork,
	kHttpsErrorClock, // the server's certificate is not valid by the clock
	kHttpsErrorNtp, // the same with NTP off, which would set the clock
	kHttpsErrorLater, // GitHub's limit, or a server error
};
static char* https_errors[] = {"", "No connection", "Check the clock", "Check the clock (enable NTP)", "Try again later"};

enum { // of the load
	kCoversIdle,
	kCoversLoading,
	kCoversFinished, // its thread ended, the main thread joins it
};
enum { // of a system in the load
	kCoversOut,
	kCoversQueued,
	kCoversActive,
};

typedef struct CoverRom {
	char path[256]; // of its cover
	char name[256]; // matched with the names of the boxes
} CoverRom;
typedef struct CoverSystem {
	char path[256]; // of its folder
	char name[256]; // in its row
	char* repo;
	Array* roms; // CoverRom, those without a cover as of the last scan
	int missing; // covers, without the ones not found
	int not_found; // libretro has no box for them
	int done; // of the load, saved or not found
	int total;
	int state; // kCoversOut, kCoversQueued or kCoversActive
} CoverSystem;

static CoverSystem covers_systems[kMaxCoverSystems];
static int covers_system_count = 0;
static int covers_scanned = 0; // the counts are current
static Array* covers_not_found = NULL; // paths of the covers libretro has no box for, until MiniUI quits
static int covers_region = 0; // preferred, $USERDATA_PATH/.miniui/covers_region.txt keeps it

static pthread_t covers_thread; // downloads, starts the one that saves
static pthread_mutex_t covers_mutex = PTHREAD_MUTEX_INITIALIZER; // guards what the threads share
static pthread_cond_t covers_cond = PTHREAD_COND_INITIALIZER; // a downloaded image came or was taken, or the download ended
static int covers_state = kCoversIdle;
static int covers_target = -1; // of the load, a system's index or -1 for all
static int covers_next = -2; // loaded once the load running stopped, -2 for none
static int covers_stop = 0;
static int covers_error = kHttpsErrorNone; // why the last load stopped
static int covers_done = 0; // of the load, saved or not found
static int covers_total = 0;
static int covers_saved = 0; // counts the covers saved, the carousel looks for them
static int covers_version = 0; // counts the changes of the status, the pages redraw
static int covers_shown_version = 0;
static int covers_shown_saved = 0;
static char* covers_image = NULL; // downloaded, NULL once the saving thread took it
static int covers_image_size = 0;
static CoverRom* covers_image_rom = NULL;
static int covers_image_system = 0;
static int covers_downloading = 0; // the saving thread ends once it is 0 and it saved the last image

static int Covers_stopping(void) {
	pthread_mutex_lock(&covers_mutex);
	int stop = covers_stop;
	pthread_mutex_unlock(&covers_mutex);
	return stop;
}

// https, a connection kept alive per host, the certificates checked against Mozilla's roots

typedef struct Https {
	char host[64]; // connected to, empty without
	int fd; // -1 without
	mbedtls_ssl_context ssl;
	unsigned char in[16384]; // received, not read yet
	int in_pos;
	int in_length;
	int (*stopping)(void); // whether the load or the update using it stops, it gives up then
} Https;
static mbedtls_entropy_context https_entropy;
static mbedtls_ctr_drbg_context https_drbg;
static mbedtls_x509_crt https_certificates;
static mbedtls_ssl_config https_config;
static int https_ready = 0;
static pthread_mutex_t https_mutex = PTHREAD_MUTEX_INITIALIZER; // the scraper and the update may start at once

static void Https_quit(void) {
	mbedtls_ssl_config_free(&https_config);
	mbedtls_x509_crt_free(&https_certificates);
	mbedtls_ctr_drbg_free(&https_drbg);
	mbedtls_entropy_free(&https_entropy);
	https_ready = 0;
}
static int Https_init(void) { // once, 0 without the certificates
	pthread_mutex_lock(&https_mutex);
	if (https_ready) {
		pthread_mutex_unlock(&https_mutex);
		return 1;
	}
	mbedtls_entropy_init(&https_entropy);
	mbedtls_ctr_drbg_init(&https_drbg);
	mbedtls_x509_crt_init(&https_certificates);
	mbedtls_ssl_config_init(&https_config);
	char path[256];
	snprintf(path, sizeof(path), "%s/%s", Paths.resDir, kCoversCertificates);
	int ok = psa_crypto_init()==PSA_SUCCESS // tls 1.3 needs it
		&& mbedtls_ctr_drbg_seed(&https_drbg, mbedtls_entropy_func, &https_entropy, (const unsigned char*)"MiniUI", 6)==0
		&& mbedtls_x509_crt_parse_file(&https_certificates, path)>=0
		&& mbedtls_ssl_config_defaults(&https_config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)==0;
	if (!ok) {
		Https_quit();
		pthread_mutex_unlock(&https_mutex);
		return 0;
	}
	mbedtls_ssl_conf_authmode(&https_config, MBEDTLS_SSL_VERIFY_REQUIRED);
	mbedtls_ssl_conf_ca_chain(&https_config, &https_certificates, NULL);
	mbedtls_ssl_conf_rng(&https_config, mbedtls_ctr_drbg_random, &https_drbg);
	https_ready = 1;
	pthread_mutex_unlock(&https_mutex);
	return 1;
}

static int Https_send(void* fd, const unsigned char* data, size_t length) {
	int sent = send(*(int*)fd, data, length, MSG_NOSIGNAL); // no SIGPIPE when the server closed the connection
	return sent<0 ? MBEDTLS_ERR_NET_SEND_FAILED : sent;
}
static int Https_receive(void* fd, unsigned char* data, size_t length) { // waits kHttpPoll at most, then the reader checks whether the load stops
	struct pollfd pfd = {*(int*)fd, POLLIN, 0};
	int ready = poll(&pfd, 1, kHttpPoll);
	if (ready==0 || (ready<0 && errno==EINTR)) return MBEDTLS_ERR_SSL_WANT_READ;
	int received = ready>0 ? recv(*(int*)fd, data, length, 0) : -1;
	return received<0 ? MBEDTLS_ERR_NET_RECV_FAILED : received;
}
static int connectTo(char* host, int (*stopping)(void)) { // over tcp to the https port, -1 when it fails or stopping() says so
	struct addrinfo hints = {0};
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	struct addrinfo* list;
	if (getaddrinfo(host, "443", &hints, &list)!=0) return -1;
	int fd = -1;
	for (struct addrinfo* address=list; address && fd<0; address=address->ai_next) {
		fd = socket(address->ai_family, address->ai_socktype, address->ai_protocol);
		if (fd<0) continue;
		fcntl(fd, F_SETFL, O_NONBLOCK); // to give up in time
		int connected = connect(fd, address->ai_addr, address->ai_addrlen)==0;
		if (!connected && errno==EINPROGRESS) {
			for (int waited=0; waited<kHttpTimeout && !stopping(); waited+=kHttpPoll) {
				struct pollfd pfd = {fd, POLLOUT, 0};
				if (poll(&pfd, 1, kHttpPoll)!=1) continue;
				int error = 0;
				socklen_t error_size = sizeof(error);
				connected = getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &error_size)==0 && error==0;
				break;
			}
		}
		if (connected) fcntl(fd, F_SETFL, 0); // blocking again, Https_receive waits in poll()
		else {
			close(fd);
			fd = -1;
		}
	}
	freeaddrinfo(list);
	return fd;
}

static void Https_close(Https* self) {
	if (self->fd<0) return;
	mbedtls_ssl_free(&self->ssl);
	close(self->fd);
	self->fd = -1;
	self->host[0] = '\0';
	self->in_pos = 0;
	self->in_length = 0;
}
static int Https_connect(Https* self, char* host) { // returns kHttpsError*
	Https_close(self);
	int fd = connectTo(host, self->stopping);
	if (fd<0) return kHttpsErrorNetwork;
	self->fd = fd;
	mbedtls_ssl_init(&self->ssl);
	if (mbedtls_ssl_setup(&self->ssl, &https_config)!=0 || mbedtls_ssl_set_hostname(&self->ssl, host)!=0) {
		Https_close(self);
		return kHttpsErrorNetwork;
	}
	mbedtls_ssl_set_bio(&self->ssl, &self->fd, Https_send, Https_receive, NULL);
	int waited = 0;
	for (;;) {
		int result = mbedtls_ssl_handshake(&self->ssl);
		if (result==0) break;
		if ((result==MBEDTLS_ERR_SSL_WANT_READ || result==MBEDTLS_ERR_SSL_WANT_WRITE) && !self->stopping() && (waited+=kHttpPoll)<kHttpTimeout) continue;
		int error = kHttpsErrorNetwork;
		if (result==MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && (mbedtls_ssl_get_verify_result(&self->ssl) & (MBEDTLS_X509_BADCERT_FUTURE | MBEDTLS_X509_BADCERT_EXPIRED))) error = Wifi_isNtpOn() ? kHttpsErrorClock : kHttpsErrorNtp;
		Https_close(self);
		return error;
	}
	snprintf(self->host, sizeof(self->host), "%s", host);
	return kHttpsErrorNone;
}
static int Https_write(Https* self, char* data, int length) { // 1 when it is all sent
	int waited = 0;
	while (length>0) {
		int sent = mbedtls_ssl_write(&self->ssl, (const unsigned char*)data, length);
		if (sent==MBEDTLS_ERR_SSL_WANT_READ || sent==MBEDTLS_ERR_SSL_WANT_WRITE) {
			if (self->stopping() || (waited+=kHttpPoll)>=kHttpTimeout) return 0;
			continue;
		}
		if (sent<0) return 0;
		data += sent;
		length -= sent;
	}
	return 1;
}
static int Https_fill(Https* self) { // waits for more of the response, 0 when the connection closed or failed
	int waited = 0;
	for (;;) {
		int received = mbedtls_ssl_read(&self->ssl, self->in, sizeof(self->in));
		if (received>0) {
			self->in_pos = 0;
			self->in_length = received;
			return 1;
		}
		if (received==MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) continue;
		if (received!=MBEDTLS_ERR_SSL_WANT_READ && received!=MBEDTLS_ERR_SSL_WANT_WRITE) return 0; // closed, or failed
		if (self->stopping() || (waited+=kHttpPoll)>=kHttpTimeout) return 0;
	}
}
static int Https_line(Https* self, char* line, int size) { // of the head or a chunk's size, without its \r\n, 0 when the connection failed
	int length = 0;
	for (;;) {
		if (self->in_pos>=self->in_length && !Https_fill(self)) return 0;
		char c = self->in[self->in_pos++];
		if (c=='\n') break;
		if (c!='\r' && length<size-1) line[length++] = c;
	}
	line[length] = '\0';
	return 1;
}
static int Https_take(Https* self, char* out, int length) { // exactly length bytes, 0 when the connection failed
	while (length>0) {
		if (self->in_pos>=self->in_length && !Https_fill(self)) return 0;
		int count = self->in_length - self->in_pos;
		if (count>length) count = length;
		memcpy(out, self->in + self->in_pos, count);
		self->in_pos += count;
		out += count;
		length -= count;
	}
	return 1;
}
static char* growBody(char* data, int* capacity, int length) { // room for length bytes and a \0, NULL past kHttpMaxBody
	if (length+1<=*capacity) return data;
	if (length>kHttpMaxBody) {
		free(data);
		return NULL;
	}
	while (*capacity<length+1) *capacity = *capacity ? *capacity * 2 : 65536;
	char* grown = realloc(data, *capacity);
	if (!grown) free(data);
	return grown;
}
static int Https_head(Https* self, char* host, char* path, int* content_length, int* chunked, int* closes, char* location, int location_size) { // sends a GET over the connection and reads the head of its response, location: of a redirect, empty without, NULL to leave it, returns the status, 0 when the connection failed
	char line[4096]; // GitHub's redirect to a release's file is about 1000 characters long
	int length = snprintf(line, sizeof(line), "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: box-os\r\n\r\n", path, host); // GitHub's API needs a User-Agent
	if (length>=(int)sizeof(line) || !Https_write(self, line, length)) return 0;

	int status = 0;
	if (!Https_line(self, line, sizeof(line)) || sscanf(line, "HTTP/%*s %i", &status)!=1) return 0;
	*content_length = -1;
	*chunked = 0;
	*closes = 0;
	if (location) location[0] = '\0';
	for (;;) { // the headers, until an empty line
		if (!Https_line(self, line, sizeof(line))) return 0;
		if (!line[0]) break;
		if (strncasecmp(line, "Content-Length:", 15)==0) *content_length = atoi(line+15);
		else if (strncasecmp(line, "Transfer-Encoding:", 18)==0 && strstr(line+18, "chunked")) *chunked = 1;
		else if (strncasecmp(line, "Connection:", 11)==0 && strstr(line+11, "close")) *closes = 1;
		else if (location && strncasecmp(line, "Location:", 9)==0) {
			char* value = line + 9;
			while (*value==' ') value++;
			snprintf(location, location_size, "%s", value);
		}
	}
	return status;
}
static int Https_request(Https* self, char* host, char* path, char** body, int* size) { // a GET over the connection, returns the status of the response, 0 when the connection failed
	int content_length;
	int chunked;
	int closes;
	int status = Https_head(self, host, path, &content_length, &chunked, &closes, NULL, 0);
	if (!status) return 0;

	char line[1024]; // a chunk's size
	char* data = NULL;
	int capacity = 0;
	int ok = 1;
	int length = 0;
	if (chunked) { // the API's listings
		for (;;) {
			if (!Https_line(self, line, sizeof(line))) {
				ok = 0;
				break;
			}
			int chunk = strtol(line, NULL, 16);
			if (chunk<=0) { // the last one, then trailers until an empty line
				while ((ok = Https_line(self, line, sizeof(line))) && line[0]);
				break;
			}
			if (!(data = growBody(data, &capacity, length+chunk)) || !Https_take(self, data+length, chunk) || !Https_line(self, line, sizeof(line))) {
				ok = 0;
				break;
			}
			length += chunk;
		}
	}
	else if (content_length>=0) { // the images
		ok = (data = growBody(data, &capacity, content_length)) && Https_take(self, data, content_length);
		length = content_length;
	}
	else { // until the server closes the connection
		closes = 1;
		do {
			int count = self->in_length - self->in_pos;
			if (!count) continue;
			if (!(data = growBody(data, &capacity, length+count))) {
				ok = 0;
				break;
			}
			memcpy(data+length, self->in + self->in_pos, count);
			self->in_pos = self->in_length;
			length += count;
		} while (Https_fill(self));
	}
	if (ok && !data) ok = (data = growBody(data, &capacity, 0))!=NULL; // an empty body
	if (!ok) {
		free(data);
		return 0;
	}
	data[length] = '\0';
	if (closes) Https_close(self);
	*body = data;
	*size = length;
	return status;
}
static int Https_get(Https* self, char* host, char* path, char** body, int* size) { // the status of the response and its body to free, ending in \0, or -kHttpsError* without a response
	*body = NULL;
	*size = 0;
	int kept = exactMatch(self->host, host); // the server may have closed a connection kept alive, then once more over a new one
	for (;;) {
		if (!exactMatch(self->host, host)) {
			int error = Https_connect(self, host);
			if (error) return -error;
		}
		int status = Https_request(self, host, path, body, size);
		if (status>0) return status;
		Https_close(self);
		if (!kept || self->stopping()) return -kHttpsErrorNetwork;
		kept = 0;
	}
}

// the boxes of a system and the one of a rom

typedef struct Boxart {
	char* key; // of the name, in text after it
	char text[]; // the name of its file without .png, then the key
} Boxart;

static void getCoverKey(char* name, char* key, int size) { // its words in lowercase letters and digits, without brackets, "the" and accents
	static char* plain = "aaaaaaaceeeeiiiidnooooo ouuuuy saaaaaaaceeeeiiiidnooooo ouuuuy y"; // U+00C0 to U+00FF without their accents
	char words[512];
	int count = 0;
	int depth = 0;
	for (unsigned char* c=(unsigned char*)name; *c && count<(int)sizeof(words)-1; c++) {
		char letter = ' ';
		if (*c=='(' || *c=='[') depth++;
		else if (*c==')' || *c==']') {
			if (depth>0) depth--;
		}
		else if (depth) continue;
		else if (isalnum(*c)) letter = tolower(*c);
		else if (c[0]==0xC3 && c[1]>=0x80 && c[1]<=0xBF) letter = plain[*++c - 0x80];
		words[count++] = letter;
	}
	words[count] = '\0';

	int length = 0;
	char* rest;
	for (char* word=strtok_r(words, " ", &rest); word; word=strtok_r(NULL, " ", &rest)) {
		int word_length = strlen(word);
		if (exactMatch(word, "the") || length+word_length>=size) continue;
		memcpy(key+length, word, word_length);
		length += word_length;
	}
	key[length] = '\0';
}
static int getRegionScore(char* name) { // lower for a better box: the region chosen, World, the other regions, the rest, betas, demos and protos last
	char* tags = strchr(name, '(');
	if (!tags) return 50;
	int score = 50;
	if (strstr(tags, covers_regions[covers_region])) score = 0;
	else if (strstr(tags, "World")) score = 10;
	else {
		for (int i=0; i<kCoversRegionCount; i++) {
			if (strstr(tags, covers_regions[i])) {
				score = 20 + i;
				break;
			}
		}
	}
	if (strstr(tags, "(Beta") || strstr(tags, "(Proto") || strstr(tags, "(Demo") || strstr(tags, "(Sample") || strstr(tags, "(Pirate") || strstr(tags, "(Unl")) score += 100;
	return score;
}
static Boxart* findBoxart(Array* boxarts, char* name) { // of a rom, by its exact name, else by its key, NULL without
	char exact[256]; // with the characters libretro replaces in its file names
	int i = 0;
	for (; name[i] && i<(int)sizeof(exact)-1; i++) exact[i] = strchr("&*/:`<>?\\|\"", name[i]) ? '_' : name[i];
	exact[i] = '\0';
	char key[256];
	getCoverKey(name, key, sizeof(key));

	Boxart* best = NULL;
	int best_score = 0;
	for (int j=0; j<boxarts->count; j++) {
		Boxart* boxart = boxarts->items[j];
		if (exactMatch(boxart->text, exact)) return boxart;
		if (!key[0] || !exactMatch(boxart->key, key)) continue;
		int score = getRegionScore(boxart->text) * 1000 + strlen(boxart->text); // then the shortest name, with the fewest tags
		if (!best || score<best_score) {
			best = boxart;
			best_score = score;
		}
	}
	return best;
}

static char* readJsonString(char* in, char* out, int size) { // from after its opening quote, unescaped into out, returns where it ends, NULL when it is broken
	int count = 0;
	while (*in && *in!='"') {
		unsigned int c = (unsigned char)*in++;
		if (c=='\\') {
			c = (unsigned char)*in++;
			if (c=='u') { // as utf-8, the listings keep most characters as they are
				for (int i=0; i<4; i++) {
					if (!isxdigit((unsigned char)in[i])) return NULL;
				}
				unsigned int code = 0;
				sscanf(in, "%4x", &code);
				in += 4;
				char utf8[3];
				int length = 0;
				if (code<0x80) utf8[length++] = code;
				else if (code<0x800) {
					utf8[length++] = 0xC0 | (code >> 6);
					utf8[length++] = 0x80 | (code & 0x3F);
				}
				else {
					utf8[length++] = 0xE0 | (code >> 12);
					utf8[length++] = 0x80 | ((code >> 6) & 0x3F);
					utf8[length++] = 0x80 | (code & 0x3F);
				}
				for (int i=0; i<length && count<size-1; i++) out[count++] = utf8[i];
				continue;
			}
			if (!c) return NULL;
			c = c=='n' ? '\n' : c=='t' ? '\t' : c=='r' ? '\r' : c=='b' ? '\b' : c=='f' ? '\f' : c; // \" \\ and \/ stay
		}
		if (count<size-1) out[count++] = c;
	}
	if (*in!='"') return NULL;
	out[count] = '\0';
	return in+1;
}
static void readListing(char* json, Array* boxarts) { // GitHub's tree of a folder, its entries each {"path": "<name>.png", ...}, a link's file holds the name of another
	char* p = json;
	while ((p = strstr(p, "\"path\""))) {
		p += 6;
		while (isspace((unsigned char)*p)) p++;
		if (*p++!=':') continue;
		while (isspace((unsigned char)*p)) p++;
		if (*p++!='"') continue;
		char name[512];
		if (!(p = readJsonString(p, name, sizeof(name)))) break;
		if (!suffixMatch(".png", name)) continue;
		name[strlen(name)-4] = '\0';
		char key[512];
		getCoverKey(name, key, sizeof(key));
		int length = strlen(name) + 1;
		Boxart* boxart = malloc(sizeof(Boxart) + length + strlen(key) + 1);
		strcpy(boxart->text, name);
		boxart->key = boxart->text + length;
		strcpy(boxart->key, key);
		Array_push(boxarts, boxart);
	}
}
static int Covers_list(Https* https, CoverSystem* sys, Array* boxarts) { // the boxes libretro has for a system, returns kHttpsError*
	char path[256];
	snprintf(path, sizeof(path), "/repos/libretro-thumbnails/%s/git/trees/master:Named_Boxarts", sys->repo);
	char* body;
	int size;
	int status = Https_get(https, kCoversListingHost, path, &body, &size);
	if (status<0) return -status;
	if (status==200) readListing(body, boxarts);
	free(body);
	return status==200 ? kHttpsErrorNone : kHttpsErrorLater;
}
static void encodeUrl(char* in, char* out, int size) { // percent-encodes all but letters, digits and -._~
	int count = 0;
	for (unsigned char* c=(unsigned char*)in; *c && count<size-4; c++) {
		if (isalnum(*c) || strchr("-._~", *c)) out[count++] = *c;
		else count += sprintf(out+count, "%%%02X", *c);
	}
	out[count] = '\0';
}
static int Covers_fetch(Https* https, CoverSystem* sys, Boxart* boxart, char** image, int* size) { // its png to free, *image stays NULL when libretro has none, returns kHttpsError*
	*image = NULL;
	char name[512];
	snprintf(name, sizeof(name), "%s", boxart->text);
	for (int hop=0; hop<2; hop++) { // a link holds the name of another file, followed once
		char encoded[1024];
		encodeUrl(name, encoded, sizeof(encoded));
		char path[1280];
		snprintf(path, sizeof(path), "/libretro-thumbnails/%s/master/Named_Boxarts/%s.png", sys->repo, encoded);
		char* body;
		int length;
		int status = Https_get(https, kCoversImageHost, path, &body, &length);
		if (status<0) return -status;
		if (status==200 && length>8 && memcmp(body, "\x89PNG", 4)==0) {
			*image = body;
			*size = length;
			return kHttpsErrorNone;
		}
		if (status==200 && !hop && length<(int)sizeof(name)) { // a link, to a file in the same folder
			char* target = strrchr(body, '/');
			snprintf(name, sizeof(name), "%s", target ? target+1 : body);
			trimTrailingNewlines(name);
			if (suffixMatch(".png", name)) name[strlen(name)-4] = '\0';
			free(body);
			continue;
		}
		free(body);
		return status==403 || status==429 || status>=500 ? kHttpsErrorLater : kHttpsErrorNone; // else there is none
	}
	return kHttpsErrorNone;
}

// saving, the cover fitted into its system's box as a png

static void putChunk(FILE* file, char* type, unsigned char* data, uint32_t length) { // of a png, with its crc
	unsigned char head[8] = {length >> 24, length >> 16, length >> 8, length, type[0], type[1], type[2], type[3]};
	fwrite(head, 1, 8, file);
	uLong crc = crc32(0, head+4, 4);
	if (length) {
		fwrite(data, 1, length, file);
		crc = crc32(crc, data, length);
	}
	unsigned char tail[4] = {crc >> 24, crc >> 16, crc >> 8, crc};
	fwrite(tail, 1, 4, file);
}
static int savePng(SDL_Surface* image, char* path) { // a 32 bit surface as 8 bit RGB, or RGBA when it has transparent pixels, 1 when it is written
	uint32_t* px = image->pixels;
	int stride = image->pitch / 4;
	int channels = 3;
	for (int y=0; y<image->h && channels==3; y++) {
		for (int x=0; x<image->w; x++) {
			if ((px[y * stride + x] >> 24)!=0xff) {
				channels = 4;
				break;
			}
		}
	}

	int row_size = 1 + (image->w * channels);
	uLong raw_size = row_size * image->h;
	unsigned char* raw = malloc(raw_size);
	for (int y=0; y<image->h; y++) {
		unsigned char* row = raw + (y * row_size);
		row[0] = 1; // the Sub filter: each byte less the one of the pixel before
		unsigned char prior[4] = {0,0,0,0};
		for (int x=0; x<image->w; x++) {
			uint32_t c = px[y * stride + x];
			unsigned char bytes[4] = {c >> 16, c >> 8, c, c >> 24};
			for (int i=0; i<channels; i++) {
				row[1 + (x * channels) + i] = bytes[i] - prior[i];
				prior[i] = bytes[i];
			}
		}
	}
	uLong packed_size = compressBound(raw_size);
	unsigned char* packed = malloc(packed_size);
	int ok = compress2(packed, &packed_size, raw, raw_size, Z_DEFAULT_COMPRESSION)==Z_OK;
	free(raw);

	FILE* file = ok ? fopen(path, "wb") : NULL;
	if (file) {
		uint32_t w = image->w;
		uint32_t h = image->h;
		unsigned char header[13] = {w >> 24, w >> 16, w >> 8, w, h >> 24, h >> 16, h >> 8, h, 8, channels==4 ? 6 : 2, 0, 0, 0};
		fwrite("\x89PNG\r\n\x1a\n", 1, 8, file);
		putChunk(file, "IHDR", header, sizeof(header));
		putChunk(file, "IDAT", packed, packed_size);
		putChunk(file, "IEND", NULL, 0);
		ok = !ferror(file);
		if (fclose(file)!=0) ok = 0;
	}
	else ok = 0;
	free(packed);
	return ok;
}
static int Covers_save(char* data, int size, char* path, Shape* shape) { // fits a downloaded box into its system's and writes it, 1 when it did
	SDL_Surface* image = IMG_Load_RW(SDL_RWFromConstMem(data, size), 1);
	if (!image) return 0;
	SDL_Surface* fitted = fitImage(image, shape->width, shape->height);
	SDL_FreeSurface(image);

	char dir_path[256];
	strcpy(dir_path, path);
	*strrchr(dir_path, '/') = '\0';
	mkdir(dir_path, 0755); // Imgs, next to the roms, an imgs of older versions is kept
	char part_path[264]; // the carousel never reads a cover half written
	snprintf(part_path, sizeof(part_path), "%s.part", path);
	int saved = savePng(fitted, part_path) && rename(part_path, path)==0;
	if (!saved) unlink(part_path);
	SDL_FreeSurface(fitted);
	return saved;
}
static void Covers_count(CoverSystem* sys, CoverRom* rom, int saved) { // a rom of the load is done, saved or not found, call with covers_mutex locked
	sys->missing -= 1;
	sys->done += 1;
	if (sys->done>=sys->total) sys->state = kCoversOut;
	covers_done += 1;
	if (saved) covers_saved += 1;
	else {
		sys->not_found += 1;
		Array_push(covers_not_found, strdup(rom->path));
	}
	covers_version += 1;
}
static void* Covers_saveThread(void* arg) { // the downloaded covers, one at a time while the next one downloads
	pthread_mutex_lock(&covers_mutex);
	for (;;) {
		if (!covers_image) {
			if (!covers_downloading) break;
			pthread_cond_wait(&covers_cond, &covers_mutex);
			continue;
		}
		char* data = covers_image;
		int size = covers_image_size;
		CoverRom* rom = covers_image_rom;
		CoverSystem* sys = &covers_systems[covers_image_system];
		covers_image = NULL;
		pthread_cond_broadcast(&covers_cond); // the next one may come
		pthread_mutex_unlock(&covers_mutex);

		int saved = Covers_save(data, size, rom->path, getShape(sys->path));
		free(data);

		pthread_mutex_lock(&covers_mutex);
		Covers_count(sys, rom, saved);
	}
	pthread_mutex_unlock(&covers_mutex);
	return NULL;
}
static void* Covers_downloadThread(void* arg) { // the boxes of the systems queued, hands each to the saving thread
	system("LD_PRELOAD= powersave off > /dev/null 2>&1"); // answers sooner, Wifi_run("powersave") switches it to the setting afterwards

	pthread_mutex_lock(&covers_mutex);
	covers_downloading = 1;
	pthread_mutex_unlock(&covers_mutex);
	pthread_t save_thread;
	pthread_create(&save_thread, NULL, &Covers_saveThread, NULL);

	Https listing = {.fd=-1, .stopping=Covers_stopping};
	Https images = {.fd=-1, .stopping=Covers_stopping};
	int error = Https_init() ? kHttpsErrorNone : kHttpsErrorNetwork;
	for (int i=0; i<covers_system_count && !error && !Covers_stopping(); i++) {
		CoverSystem* sys = &covers_systems[i];
		pthread_mutex_lock(&covers_mutex);
		int queued = sys->state==kCoversQueued;
		if (queued) {
			sys->state = kCoversActive; // until its last cover is saved
			covers_version += 1;
		}
		pthread_mutex_unlock(&covers_mutex);
		if (!queued) continue;

		Array* boxarts = Array_new();
		error = Covers_list(&listing, sys, boxarts);
		for (int j=0; j<sys->roms->count && !error && !Covers_stopping(); j++) {
			CoverRom* rom = sys->roms->items[j];
			Boxart* boxart = findBoxart(boxarts, rom->name);
			char* image = NULL;
			int size = 0;
			if (boxart) error = Covers_fetch(&images, sys, boxart, &image, &size);
			if (error) break;

			pthread_mutex_lock(&covers_mutex);
			if (image) {
				while (covers_image) pthread_cond_wait(&covers_cond, &covers_mutex); // the one before is still saving
				covers_image = image;
				covers_image_size = size;
				covers_image_rom = rom;
				covers_image_system = i;
				pthread_cond_broadcast(&covers_cond);
			}
			else Covers_count(sys, rom, 0); // libretro has no box for it
			pthread_mutex_unlock(&covers_mutex);
		}
		StringArray_free(boxarts);
	}
	Https_close(&listing);
	Https_close(&images);

	pthread_mutex_lock(&covers_mutex);
	covers_downloading = 0;
	pthread_cond_broadcast(&covers_cond);
	pthread_mutex_unlock(&covers_mutex);
	pthread_join(save_thread, NULL);
	Wifi_run("powersave"); // back to its setting

	pthread_mutex_lock(&covers_mutex);
	for (int i=0; i<covers_system_count; i++) covers_systems[i].state = kCoversOut;
	covers_error = covers_stop ? kHttpsErrorNone : error;
	covers_state = kCoversFinished;
	covers_version += 1;
	pthread_mutex_unlock(&covers_mutex);
	return NULL;
}

// the systems and their roms without a cover, read by the main thread while none load

static int Covers_isNotFound(char* path) {
	for (int i=0; i<covers_not_found->count; i++) {
		if (exactMatch(covers_not_found->items[i], path)) return 1;
	}
	return 0;
}
static void Covers_addRoms(CoverSystem* sys, char* path, int is_fba, char* last_path) { // of a folder and its subfolders
	Array* entries = getEntries(path);
	for (int i=0; i<entries->count; i++) {
		Entry* entry = entries->items[i];
		if (entry->type==kEntryPak) continue;
		if (!isLaunchable(entry)) {
			Covers_addRoms(sys, entry->path, is_fba, last_path);
			continue;
		}
		char cover_path[256];
		getCoverPath(entry, cover_path);
		if (exactMatch(cover_path, last_path) || exists(cover_path)) continue; // eg. the cue and the bin of a game share one
		strcpy(last_path, cover_path);
		if (Covers_isNotFound(cover_path)) {
			sys->not_found += 1;
			continue;
		}
		CoverRom* rom = malloc(sizeof(CoverRom));
		strcpy(rom->path, cover_path);
		strcpy(rom->name, strrchr(cover_path, '/') + 1);
		rom->name[strlen(rom->name)-4] = '\0'; // without .png
		if (is_fba) getFbaTitle(rom->name);
		Array_push(sys->roms, rom);
	}
	EntryArray_free(entries);
}
static int Covers_comparePaths(const void* a, const void* b) { // ignores case, as the SD card does
	return strcasecmp(*(char**)a, *(char**)b);
}
static void Covers_removeUnused(char* path) { // the covers in the Imgs of a folder and its subfolders that no entry shows, eg. of roms deleted
	Array* entries = getEntries(path);
	Array* used = Array_new(); // the covers of the entries
	Array* dirs = Array_new(); // the folders of the entries, more than one where a system's folders collate
	for (int i=0; i<entries->count; i++) {
		Entry* entry = entries->items[i];
		if (!isLaunchable(entry)) Covers_removeUnused(entry->path);
		char cover_path[256];
		getCoverPath(entry, cover_path); // a folder's too, its box shows one
		Array_push(used, strdup(cover_path));
		char* dir = strdup(entry->path);
		*strrchr(dir, '/') = '\0';
		int known = 0;
		for (int j=0; j<dirs->count && !known; j++) known = exactMatch(dirs->items[j], dir);
		if (known) free(dir);
		else Array_push(dirs, dir);
	}
	qsort(used->items, used->count, sizeof(void*), Covers_comparePaths);
	for (int i=0; i<dirs->count; i++) {
		char imgs_path[256];
		snprintf(imgs_path, sizeof(imgs_path), "%s/%s", (char*)dirs->items[i], kCoverDir);
		DIR* dh = opendir(imgs_path);
		if (!dh) continue;
		struct dirent* dp;
		while ((dp = readdir(dh))) {
			if (dp->d_type!=DT_REG || !suffixMatch(".png", dp->d_name)) continue;
			char cover_path[256];
			snprintf(cover_path, sizeof(cover_path), "%s/%s", imgs_path, dp->d_name);
			char* key = cover_path;
			if (!bsearch(&key, used->items, used->count, sizeof(void*), Covers_comparePaths)) unlink(cover_path);
		}
		closedir(dh);
	}
	StringArray_free(dirs);
	StringArray_free(used);
	EntryArray_free(entries);
}
static void Covers_scan(void) {
	for (int i=0; i<covers_system_count; i++) StringArray_free(covers_systems[i].roms);
	covers_system_count = 0;
	if (!covers_not_found) covers_not_found = Array_new();

	Directory* root = stack->items[0];
	for (int i=0; i<root->entries->count && covers_system_count<kMaxCoverSystems; i++) {
		Entry* entry = root->entries->items[i];
		if (!prefixMatch(Paths.romsDir, entry->path)) continue; // recents and collections
		char tag[256];
		getEmuName(entry->path, tag);
		char* repo = NULL;
		for (int j=0; covers_repos[j][0] && !repo; j++) {
			if (exactMatch(covers_repos[j][0], tag)) repo = covers_repos[j][1];
		}
		if (!repo) continue;

		CoverSystem* sys = &covers_systems[covers_system_count++];
		strcpy(sys->path, entry->path);
		char* name = entry->name;
		trimSortingMeta(&name);
		strcpy(sys->name, name);
		sys->repo = repo;
		sys->roms = Array_new();
		sys->not_found = 0;
		sys->done = 0;
		sys->total = 0;
		sys->state = kCoversOut;
		char last_path[256] = "";
		Covers_addRoms(sys, entry->path, isFbaDir(entry->path), last_path);
		sys->missing = sys->roms->count;
	}
	covers_scanned = 1;
}
static int Covers_isIdle(void) {
	pthread_mutex_lock(&covers_mutex);
	int idle = covers_state==kCoversIdle;
	pthread_mutex_unlock(&covers_mutex);
	return idle;
}
static void Covers_rescan(void) { // the counts are read again once they are shown
	if (Covers_isIdle()) covers_scanned = 0;
}
static void Covers_ensureScanned(void) {
	if (!covers_scanned && Covers_isIdle()) Covers_scan();
}

// the load, started, stopped and shown by the main thread

static void Covers_init(void) {
	char path[256];
	snprintf(path, sizeof(path), "%s/.miniui/covers_region.txt", Paths.userdataDir);
	covers_region = getInt(path);
	if (covers_region<0 || covers_region>=kCoversRegionCount) covers_region = 0;
}
static void Covers_setRegion(int step) {
	covers_region = (covers_region + kCoversRegionCount + step) % kCoversRegionCount;
	char path[256];
	snprintf(path, sizeof(path), "%s/.miniui/covers_region.txt", Paths.userdataDir);
	putInt(path, covers_region);
}
static void Covers_start(int target) { // call while none load
	Covers_scan();
	covers_done = 0;
	covers_total = 0;
	for (int i=0; i<covers_system_count; i++) {
		CoverSystem* sys = &covers_systems[i];
		if (target<0 || target==i) Covers_removeUnused(sys->path);
		if ((target<0 || target==i) && sys->missing) {
			sys->state = kCoversQueued;
			sys->total = sys->missing;
			covers_total += sys->total;
		}
	}
	if (!covers_total) return;
	covers_target = target;
	covers_error = kHttpsErrorNone;
	covers_stop = 0;
	covers_next = -2;
	covers_state = kCoversLoading;
	covers_version += 1;
	pthread_create(&covers_thread, NULL, &Covers_downloadThread, NULL);
}
static void Covers_load(int target) { // of a system, or of all with -1, a load running stops first
	pthread_mutex_lock(&covers_mutex);
	int idle = covers_state==kCoversIdle;
	if (!idle) {
		covers_stop = 1;
		covers_next = target;
	}
	pthread_mutex_unlock(&covers_mutex);
	if (idle) Covers_start(target);
}
static void Covers_stop(void) {
	pthread_mutex_lock(&covers_mutex);
	if (covers_state==kCoversLoading) {
		covers_stop = 1;
		covers_next = -2;
	}
	pthread_mutex_unlock(&covers_mutex);
}
static int Covers_isLoading(void) {
	pthread_mutex_lock(&covers_mutex);
	int loading = covers_state==kCoversLoading;
	pthread_mutex_unlock(&covers_mutex);
	return loading;
}
static int Covers_isLoadingTarget(int target) { // eg. A on its row stops it
	pthread_mutex_lock(&covers_mutex);
	int loading = covers_state==kCoversLoading && !covers_stop && covers_target==target;
	pthread_mutex_unlock(&covers_mutex);
	return loading;
}
static int Covers_getMissing(int index) { // of a system, of all with -1
	Covers_ensureScanned();
	pthread_mutex_lock(&covers_mutex);
	int missing = 0;
	for (int i=0; i<covers_system_count; i++) {
		if (index<0 || i==index) missing += covers_systems[i].missing;
	}
	pthread_mutex_unlock(&covers_mutex);
	return missing;
}
static char* Covers_getStatus(int index, int settings, char* status, int size, int* done, int* total) { // of a system's row, of all with -1, settings: of the row in Settings, of the whole load, done: of the bar, -1 without
	Covers_ensureScanned();
	pthread_mutex_lock(&covers_mutex);
	*done = -1;
	*total = 0;
	int loading = covers_state==kCoversLoading;
	CoverSystem* sys = index>=0 ? &covers_systems[index] : NULL;
	if (loading && !sys && (settings || covers_target<0)) {
		*done = covers_done;
		*total = covers_total;
	}
	else if (loading && sys && sys->state==kCoversActive) {
		*done = sys->done;
		*total = sys->total;
	}
	else if (loading && sys && sys->state==kCoversQueued) snprintf(status, size, "Waiting");
	else if (!loading && covers_error && covers_target==index) snprintf(status, size, "%s", https_errors[covers_error]);
	else {
		int missing = 0;
		int not_found = 0;
		for (int i=0; i<covers_system_count; i++) {
			if (index>=0 && i!=index) continue;
			missing += covers_systems[i].missing;
			not_found += covers_systems[i].not_found;
		}
		if (missing) snprintf(status, size, "%i missing", missing);
		else if (not_found) snprintf(status, size, "%i not found", not_found);
		else snprintf(status, size, "Complete");
	}
	if (*done>=0) snprintf(status, size, "%i/%i", *done, *total);
	pthread_mutex_unlock(&covers_mutex);
	return status;
}
static int Covers_update(void) { // each frame: joins a finished load and starts the next, the carousel looks for new covers, returns 1 when the status changed
	pthread_mutex_lock(&covers_mutex);
	int finished = covers_state==kCoversFinished;
	int changed = covers_version!=covers_shown_version;
	int saved = covers_saved!=covers_shown_saved;
	int next = covers_next;
	covers_shown_version = covers_version;
	covers_shown_saved = covers_saved;
	pthread_mutex_unlock(&covers_mutex);

	if (saved) Carousel_reload();
	if (finished) {
		pthread_join(covers_thread, NULL);
		pthread_mutex_lock(&covers_mutex);
		covers_state = kCoversIdle;
		covers_next = -2;
		pthread_mutex_unlock(&covers_mutex);
		if (next>=-1) Covers_start(next);
		changed = 1;
	}
	return changed;
}
static int Covers_quit(void) { // 1 when its thread ended, else it still uses https
	Covers_stop();
	int joined = Covers_isIdle();
	for (int i=0; i<300 && !joined; i++) { // a download stops within kHttpPoll, a name lookup may take longer, then the exit ends it
		pthread_mutex_lock(&covers_mutex);
		int finished = covers_state==kCoversFinished;
		pthread_mutex_unlock(&covers_mutex);
		if (finished) {
			pthread_join(covers_thread, NULL);
			joined = 1;
		}
		else SDL_Delay(10);
	}
	if (!joined) { // still uses what follows
		Wifi_run("powersave");
		return 0;
	}
	for (int i=0; i<covers_system_count; i++) StringArray_free(covers_systems[i].roms);
	if (covers_not_found) StringArray_free(covers_not_found);
	return 1;
}

///////////////////////////////////////

// the update, Settings › Update installs the newest release of box-os over wifi: GitHub's API names its tag and its zip,
// a thread downloads the zip to update_dir, checks its size and SHA-256 and unpacks it there with miniunz, then moves its
// miyoo354 to the root of the card in one step, as a manual update copies it there; the next start installs it

#define kUpdateHost "api.github.com" // the scraper's listings share its 60 requests an hour
#define kUpdatePath "/repos/samil-kale/box-os/releases/latest"
#define kUpdateAsset "-base.zip" // the release's zip, box-os-<tag>-base.zip
#define kUpdateInstaller "/mnt/SDCARD/miyoo354" // the system's runtime.sh hands over to it at the next start
#define kUpdateMinCharge 20 // percent, unless it charges
#define kUpdateSpace 4 // the zip's size free so often: the zip, its unpacked copy and the installer's new system
#define kUpdateRedirects 3 // GitHub sends the zip from its file server

enum { // why the update stopped, after the https errors
	kUpdateErrorBattery = kHttpsErrorLater + 1,
	kUpdateErrorSpace,
	kUpdateErrorDownload, // the zip is not the one the API named, or it did not unpack
};
static char* update_errors[] = {"Battery low", "Not enough space", "Download failed"}; // from kUpdateErrorBattery on

enum { // of its thread
	kUpdateIdle,
	kUpdateRunning,
	kUpdateFinished, // its thread ended, the main thread joins it
};
enum { // what A does on its row
	kUpdateActionNone,
	kUpdateActionCheck,
	kUpdateActionUpdate,
	kUpdateActionStop,
	kUpdateActionRestart,
};
static char* update_actions[] = {NULL, "CHECK", "UPDATE", "STOP", "RESTART"}; // in the hint

typedef struct UpdateRelease {
	char tag[64]; // <yyyymmdd>-<n>
	char url[1024]; // of its zip
	int size; // of its zip
	unsigned char sha256[32]; // of its zip
} UpdateRelease;

static pthread_t update_thread; // checks, or downloads and unpacks
static pthread_mutex_t update_mutex = PTHREAD_MUTEX_INITIALIZER; // guards what the threads share
static int update_state = kUpdateIdle;
static int update_download = 0; // of the thread, else it checks; after an error, what A tries again
static int update_stop = 0;
static int update_checked = 0; // once after MiniUI starts
static int update_error = kHttpsErrorNone; // why the last check or download stopped
static int update_newer = 0; // update_release is newer than the version installed
static int update_ready = 0; // the installer is on the card
static int update_unpacking = 0;
static int update_done = 0; // bytes of the zip downloaded
static int update_version = 0; // counts the changes of the status, Settings redraws
static int update_shown_version = 0;
static UpdateRelease update_release; // the newest, once found
static char update_dir[256]; // $USERDATA_PATH/update, the zip and its unpacked copy
static char release[256]; // the version installed, Settings_init reads it

static int Update_stopping(void) {
	pthread_mutex_lock(&update_mutex);
	int stop = update_stop;
	pthread_mutex_unlock(&update_mutex);
	return stop;
}

// the newest release, as GitHub's API describes it

static int isNewerRelease(char* installed, char* tag) { // a release's tag is <yyyymmdd>-<n>, a test build is named box-os-<yyyymmdd>-<word> and takes a release of a later day only
	int tag_date;
	int tag_number;
	if (sscanf(tag, "%8d-%d", &tag_date, &tag_number)!=2) return 0;
	int date;
	char dot[64];
	if (sscanf(installed, "box-os-%8d-%63s", &date, dot)!=2) return 1; // unknown, eg. without its version.txt
	if (tag_date!=date) return tag_date>date;
	char* end;
	long number = strtol(dot, &end, 10);
	return end!=dot && !*end && tag_number>number;
}
static char* skipJson(char* p) { // past the value at p, NULL when it is broken
	if (*p=='"') {
		for (p++; *p!='"'; p++) {
			if (!*p || (*p=='\\' && !*++p)) return NULL;
		}
		return p+1;
	}
	if (*p!='{' && *p!='[') { // a number, true, false or null
		while (*p && !strchr(",}] \t\r\n", *p)) p++;
		return p;
	}
	int depth = 0;
	while (*p) {
		if (*p=='"') {
			if (!(p = skipJson(p))) return NULL;
			continue;
		}
		if (*p=='{' || *p=='[') depth++;
		else if ((*p=='}' || *p==']') && --depth==0) return p+1;
		p++;
	}
	return NULL;
}
static char* findJson(char* json, char* key) { // the value of the first key so named, in an object within too, NULL without
	char quoted[64];
	snprintf(quoted, sizeof(quoted), "\"%s\"", key);
	char* p = strstr(json, quoted); // a quote within a string is escaped, so is never found
	if (!p) return NULL;
	p += strlen(quoted);
	while (isspace((unsigned char)*p)) p++;
	if (*p++!=':') return NULL;
	while (isspace((unsigned char)*p)) p++;
	return p;
}
static int readJsonText(char* value, char* out, int size) { // a string value into out, 0 when it is none
	return value && *value=='"' && readJsonString(value+1, out, size);
}
static int readSha256(char* digest, unsigned char* sha256) { // of GitHub's sha256:<64 hex digits>, 0 when it is none
	if (!prefixMatch("sha256:", digest) || strlen(digest)!=7+64) return 0;
	for (int i=0; i<32; i++) {
		char* hex = digest + 7 + (2 * i);
		unsigned int byte;
		if (!isxdigit((unsigned char)hex[0]) || !isxdigit((unsigned char)hex[1]) || sscanf(hex, "%2x", &byte)!=1) return 0;
		sha256[i] = byte;
	}
	return 1;
}
static int Update_readRelease(char* json, UpdateRelease* found) { // GitHub's newest release, its tag and its zip, 0 without
	if (!readJsonText(findJson(json, "tag_name"), found->tag, sizeof(found->tag))) return 0;
	char* p = findJson(json, "assets");
	if (!p || *p!='[') return 0;
	p++;
	for (;;) {
		while (isspace((unsigned char)*p) || *p==',') p++;
		if (*p!='{') return 0; // the end of the list
		char* end = skipJson(p);
		if (!end) return 0;
		char kept = *end;
		*end = '\0'; // the asset alone, its uploader within has none of the keys read
		char name[256];
		char digest[128];
		char* size;
		int found_zip = readJsonText(findJson(p, "name"), name, sizeof(name)) && suffixMatch(kUpdateAsset, name)
			&& readJsonText(findJson(p, "browser_download_url"), found->url, sizeof(found->url))
			&& (size = findJson(p, "size")) && (found->size = atoi(size))>0
			&& readJsonText(findJson(p, "digest"), digest, sizeof(digest)) && readSha256(digest, found->sha256);
		*end = kept;
		if (found_zip) return 1;
		p = end;
	}
}
static int Update_check(Https* https) { // looks for the newest release, returns kHttpsError*
	char* body;
	int size;
	int status = Https_get(https, kUpdateHost, kUpdatePath, &body, &size);
	if (status<0) return -status;
	UpdateRelease found;
	int newer = 0;
	int error = kHttpsErrorNone;
	if (status==200 && Update_readRelease(body, &found)) newer = isNewerRelease(release, found.tag);
	else if (status!=404) error = kHttpsErrorLater; // GitHub's limit, or a release without its zip yet; 404: none released
	free(body);
	if (!error) {
		pthread_mutex_lock(&update_mutex);
		update_newer = newer;
		if (newer) update_release = found;
		pthread_mutex_unlock(&update_mutex);
	}
	return error;
}

// the download, unpacked next to it, and its installer moved onto the card

static int splitUrl(char* url, char* host, int host_size, char* path, int path_size) { // of https://<host><path>, 0 for another
	if (!prefixMatch("https://", url)) return 0;
	char* start = url + 8;
	char* slash = strchr(start, '/');
	int length = slash ? slash - start : (int)strlen(start);
	if (!length || length>=host_size || (slash && (int)strlen(slash)>=path_size)) return 0;
	memcpy(host, start, length);
	host[length] = '\0';
	snprintf(path, path_size, "%s", slash ? slash : "/");
	return 1;
}
static int Update_fetch(Https* https, UpdateRelease* found, FILE* file, mbedtls_sha256_context* sha) { // the zip into file, following GitHub's redirects, returns kHttpsError* or kUpdateError*
	char url[4096];
	snprintf(url, sizeof(url), "%s", found->url);
	for (int hop=0; hop<=kUpdateRedirects; hop++) {
		char host[64];
		char path[4096];
		if (!splitUrl(url, host, sizeof(host), path, sizeof(path))) return kUpdateErrorDownload;
		int error = Https_connect(https, host); // a new connection, a redirect goes to another server
		if (error) return error;
		int content_length;
		int chunked;
		int closes;
		int status = Https_head(https, host, path, &content_length, &chunked, &closes, url, sizeof(url));
		if (!status) return kHttpsErrorNetwork;
		if (status>=300 && status<400 && url[0]) continue;
		if (status!=200) return status==403 || status==429 || status>=500 ? kHttpsErrorLater : kUpdateErrorDownload;
		if (content_length!=found->size) return kUpdateErrorDownload;

		int percent = 0;
		for (int left=content_length; left>0; ) {
			if (https->in_pos>=https->in_length && !Https_fill(https)) return kHttpsErrorNetwork;
			int count = https->in_length - https->in_pos;
			if (count>left) count = left;
			unsigned char* data = https->in + https->in_pos;
			if (fwrite(data, 1, count, file)!=(size_t)count) return kUpdateErrorSpace;
			mbedtls_sha256_update(sha, data, count);
			https->in_pos += count;
			left -= count;

			pthread_mutex_lock(&update_mutex);
			update_done += count;
			int now = (long long)update_done * 100 / found->size;
			if (now!=percent) { // Settings redraws once a percent
				percent = now;
				update_version += 1;
			}
			pthread_mutex_unlock(&update_mutex);
		}
		return kHttpsErrorNone;
	}
	return kUpdateErrorDownload; // redirected too often
}
static void Update_clean(void) { // what a download left
	if (!exists(update_dir)) return;
	char cmd[300];
	snprintf(cmd, sizeof(cmd), "LD_PRELOAD= rm -rf '%s'", update_dir);
	system(cmd);
}
static int Update_unpack(char* zip_path) { // the release's miyoo354 out of the zip onto the card, returns kUpdateError*
	char unpacked[256];
	snprintf(unpacked, sizeof(unpacked), "%s/unpacked", update_dir);
	mkdir(unpacked, 0755);
	char cmd[768];
	snprintf(cmd, sizeof(cmd), "LD_PRELOAD= miniunz -x -o '%s' -d '%s' > /dev/null 2>&1", zip_path, unpacked);
	if (system(cmd)!=0) return kUpdateErrorDownload; // a file it could not write, eg. on a full card

	char installer[256];
	snprintf(installer, sizeof(installer), "%s/miyoo354", unpacked);
	char path[300];
	snprintf(path, sizeof(path), "%s/app/MainUI", installer);
	int complete = exists(path);
	snprintf(path, sizeof(path), "%s/app/MiniUI.zip", installer);
	complete = complete && exists(path);
	if (!complete || rename(installer, kUpdateInstaller)!=0) return kUpdateErrorDownload; // in one step, the next start finds all of it or none
	sync();
	return kHttpsErrorNone;
}
static int Update_install(Https* https) { // downloads the release found and puts its installer onto the card, returns kHttpsError* or kUpdateError*
	pthread_mutex_lock(&update_mutex);
	UpdateRelease found = update_release;
	pthread_mutex_unlock(&update_mutex);

	struct statvfs card;
	if (statvfs(Paths.rootDir, &card)!=0 || (unsigned long long)card.f_bavail * card.f_frsize < (unsigned long long)found.size * kUpdateSpace) return kUpdateErrorSpace;

	Update_clean();
	mkdir(update_dir, 0755);
	char zip_path[256];
	snprintf(zip_path, sizeof(zip_path), "%s/update.zip", update_dir);
	FILE* file = fopen(zip_path, "wb");
	if (!file) return kUpdateErrorDownload;
	mbedtls_sha256_context sha;
	mbedtls_sha256_init(&sha);
	mbedtls_sha256_starts(&sha, 0);
	int error = Update_fetch(https, &found, file, &sha);
	if (fclose(file)!=0 && !error) error = kUpdateErrorSpace;
	unsigned char sha256[32];
	mbedtls_sha256_finish(&sha, sha256);
	mbedtls_sha256_free(&sha);
	if (!error && memcmp(sha256, found.sha256, sizeof(sha256))!=0) error = kUpdateErrorDownload;

	if (!error && !Update_stopping()) {
		pthread_mutex_lock(&update_mutex);
		update_unpacking = 1;
		update_version += 1;
		pthread_mutex_unlock(&update_mutex);
		error = Update_unpack(zip_path);
		if (!error) {
			pthread_mutex_lock(&update_mutex);
			update_ready = 1;
			pthread_mutex_unlock(&update_mutex);
		}
	}
	Update_clean();
	return error;
}
static void* Update_thread(void* arg) { // checks, or downloads and unpacks the release found
	pthread_mutex_lock(&update_mutex);
	int download = update_download;
	pthread_mutex_unlock(&update_mutex);

	Https https = {.fd=-1, .stopping=Update_stopping};
	int error = Https_init() ? kHttpsErrorNone : kHttpsErrorNetwork;
	if (!error) error = download ? Update_install(&https) : Update_check(&https);
	Https_close(&https);

	pthread_mutex_lock(&update_mutex);
	if (update_stop && !download) update_checked = 0; // stopped as the wifi went off, it checks once it is back
	update_error = update_stop ? kHttpsErrorNone : error;
	update_unpacking = 0;
	update_state = kUpdateFinished;
	update_version += 1;
	pthread_mutex_unlock(&update_mutex);
	return NULL;
}

// the update, started, stopped and shown by the main thread

static void Update_init(void) {
	snprintf(update_dir, sizeof(update_dir), "%s/update", Paths.userdataDir);
	update_ready = exists(kUpdateInstaller);
	Update_clean(); // of a download cut short
}
static void Update_start(int download) { // call while idle
	update_download = download;
	if (!download) update_checked = 1;
	update_stop = 0;
	update_error = kHttpsErrorNone;
	update_done = 0;
	update_state = kUpdateRunning;
	update_version += 1;
	pthread_create(&update_thread, NULL, &Update_thread, NULL);
}
static int Update_isIdle(void) {
	pthread_mutex_lock(&update_mutex);
	int idle = update_state==kUpdateIdle;
	pthread_mutex_unlock(&update_mutex);
	return idle;
}
static int Update_isRunning(void) { // the launcher stays awake meanwhile
	pthread_mutex_lock(&update_mutex);
	int running = update_state==kUpdateRunning;
	pthread_mutex_unlock(&update_mutex);
	return running;
}
static void Update_stop(void) {
	pthread_mutex_lock(&update_mutex);
	if (update_state==kUpdateRunning) update_stop = 1;
	pthread_mutex_unlock(&update_mutex);
}
static void Update_autoCheck(void) { // once Settings shows with the wifi connected
	if (update_ready || !isWifiOn() || !Update_isIdle()) return;
	if (!update_checked && isWifiConnected()) Update_start(0);
}
static int Update_getAction(void) { // what A does on its row
	int wifi_on = isWifiOn();
	pthread_mutex_lock(&update_mutex);
	int action = kUpdateActionNone;
	if (update_ready) action = kUpdateActionRestart; // needs no wifi
	else if (!wifi_on) action = kUpdateActionNone;
	else if (update_state!=kUpdateIdle) action = update_state==kUpdateRunning && update_download && !update_unpacking ? kUpdateActionStop : kUpdateActionNone;
	else if (update_error) action = update_download ? kUpdateActionUpdate : kUpdateActionCheck;
	else if (update_newer) action = kUpdateActionUpdate;
	else if (update_checked) action = kUpdateActionCheck;
	pthread_mutex_unlock(&update_mutex);
	return action;
}
static char* Update_getStatus(char* status, int size, int* done, int* total) { // of its row in Settings, done: of the bar, -1 without
	int wifi_on = isWifiOn();
	int connected = isWifiConnected();
	*done = -1;
	*total = 0;
	pthread_mutex_lock(&update_mutex);
	if (update_ready) snprintf(status, size, "Restart to install");
	else if (!wifi_on) snprintf(status, size, "Needs WiFi");
	else if (update_state!=kUpdateIdle && !update_download) snprintf(status, size, "Checking");
	else if (update_state!=kUpdateIdle && update_unpacking) snprintf(status, size, "Preparing");
	else if (update_state!=kUpdateIdle) {
		*done = (long long)update_done * 100 / update_release.size; // in percent, the bytes would overflow the bar's math
		*total = 100;
		snprintf(status, size, "%i%%", *done);
	}
	else if (update_error) snprintf(status, size, "%s", update_error>=kUpdateErrorBattery ? update_errors[update_error-kUpdateErrorBattery] : https_errors[update_error]);
	else if (update_newer) snprintf(status, size, "%s available", update_release.tag);
	else if (update_checked) snprintf(status, size, "Up to date");
	else snprintf(status, size, "%s", connected ? "Checking" : "Not connected"); // Update_autoCheck() checks once connected
	pthread_mutex_unlock(&update_mutex);
	return status;
}
static void Update_press(void) { // A on its row
	int action = Update_getAction();
	if (action==kUpdateActionRestart) queueNext("shutdown -r"); // launch.sh runs it once MiniUI quits, then the system's runtime.sh hands over to the installer
	else if (action==kUpdateActionStop) Update_stop();
	else if (action==kUpdateActionCheck) Update_start(0);
	else if (action==kUpdateActionUpdate) {
		if (!isCharging() && exists("/tmp/battery") && getInt("/tmp/battery")<kUpdateMinCharge) { // keymon writes the charge
			update_download = 1; // A tries the download again
			update_error = kUpdateErrorBattery;
			update_version += 1;
		}
		else Update_start(1);
	}
}
static int Update_update(void) { // each frame: joins a finished thread, returns 1 when the status changed
	pthread_mutex_lock(&update_mutex);
	int finished = update_state==kUpdateFinished;
	int changed = update_version!=update_shown_version;
	update_shown_version = update_version;
	pthread_mutex_unlock(&update_mutex);
	if (finished) {
		pthread_join(update_thread, NULL);
		pthread_mutex_lock(&update_mutex);
		update_state = kUpdateIdle;
		pthread_mutex_unlock(&update_mutex);
		changed = 1;
	}
	return changed;
}
static int Update_quit(void) { // 1 when its thread ended, else it still uses https
	Update_stop();
	int joined = Update_isIdle();
	for (int i=0; !joined; i++) { // a download stops within kHttpPoll, a name lookup may take longer, then the exit ends it; miniunz can't stop, it is waited for
		pthread_mutex_lock(&update_mutex);
		int finished = update_state==kUpdateFinished;
		int unpacking = update_unpacking;
		pthread_mutex_unlock(&update_mutex);
		if (finished) {
			pthread_join(update_thread, NULL);
			joined = 1;
		}
		else if (i<300 || unpacking) SDL_Delay(10);
		else break;
	}
	return joined;
}

///////////////////////////////////////

// settings, opened with MENU, the wifi networks, the keyboard for their password and the covers to load

enum {
	kPageGames,
	kPageSettings,
	kPageNetworks,
	kPagePassword,
	kPageScraper,
	kPageMissing, // what the port started last misses
};

enum {
	kSettingWifi,
	kSettingNetwork, // from here to kSettingPowerSave only shown with wifi on
	kSettingIp,
	kSettingFtp,
	kSettingNtp,
	kSettingPowerSave,
	kSettingScraper,
	kSettingUpdate,
	kSettingBrightness,
	kSettingVolume,
	kSettingPowerButton,
	kSettingAutoSleep,
	kSettingInfo,
};
#define kSettingCount 13
#define kAutoSleepCount 3
static char* auto_sleeps[kAutoSleepCount] = {"30 sec", "60 sec", "Off"}; // as GetAutoSleep() counts them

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
static int scraper_selected = 1; // row, 0:the region,1:all systems,2 on:a system
static int scraper_start = 0; // first visible row
static char password[kMaxPassword+1];
static int key_layer = 0;
static int key_row = 0;
static int key_col = 0; // the space key spans several columns

static SDL_Surface* pill_dark_gray;
static SDL_Surface* pill_menu;
static SDL_Surface* pill_menu_dark_gray;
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
	pill_menu_dark_gray = GFX_loadImage("pill-menu-dark-gray.png");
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
	SDL_FreeSurface(pill_menu_dark_gray);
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
	char upper[256]; // titles are uppercase
	int i = 0;
	for (; name[i] && i<(int)sizeof(upper)-1; i++) upper[i] = toupper((unsigned char)name[i]);
	upper[i] = '\0';
	SDL_Surface* title = GFX_getText(upper, 3, 0);
	int max_width = Screen.width - (2 * Screen.group.padding) - group_width - (2 * Screen.menu.title.ox);
	int title_width = title->w<max_width ? title->w : max_width;
	GFX_blitPillShape(surface, pill_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), Screen.group.padding, Screen.group.padding, title_width + (2 * Screen.menu.title.ox));
	SDL_BlitSurface(title, &(SDL_Rect){0,0,max_width,title->h}, surface, &(SDL_Rect){Screen.group.padding+Screen.menu.title.ox,Screen.group.padding+(Screen.group.size-title->h)/2});
	SDL_FreeSurface(title);
}
static void blitBar(SDL_Surface* surface, int x, int y, int value, int min_value, int max_value, int selected) {
	SDL_Surface* track = selected ? bar_gray : bar_dark_gray;
	SDL_Surface* fill = selected ? bar_dark_gray : bar_white;
	GFX_blitPillShape(surface, track, selected ? SDL_MapRGB(surface->format, GRAY_TRIAD) : SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, Screen.settings.list.bar_width);
	int w = Screen.settings.list.bar_width * (value-min_value) / (max_value-min_value);
	if (w>0) GFX_blitPillShape(surface, fill, selected ? SDL_MapRGB(surface->format, DARK_GRAY_TRIAD) : SDL_MapRGB(surface->format, WHITE_TRIAD), x, y, w);
}

static int Settings_getRows(int* rows) { // the settings shown, returns their number
	int count = 0;
	int wifi_on = isWifiOn();
	for (int i=0; i<kSettingCount; i++) {
		if (!wifi_on && i>=kSettingNetwork && i<=kSettingPowerSave) continue;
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

	char* labels[kSettingCount] = {"WiFi", "Network", "IP", "FTP", "NTP", "Power save", "Scraper", "Update", "Brightness", "Volume", "Power button", "Auto sleep", "Info"};
	int rows[kSettingCount];
	int count = Settings_getRows(rows);
	for (int j=0; j<Screen.main.list.row_count && settings_start+j<count; j++) {
		int i = rows[settings_start+j];
		int selected = i==settings_selected;
		int disabled = (i==kSettingScraper && !wifi_on) || (i==kSettingUpdate && !wifi_on && !update_ready); // grayed out, it needs wifi

		char* value = NULL;
		char ip[16];
		char covers[64];
		char update[64];
		char widest[32] = ""; // with a bar, as wide as the count next to it may get
		int bar_value = -1;
		int bar_min = 0;
		int bar_max = 0;
		switch (i) {
			case kSettingWifi: value = wifi_on ? "On" : "Off"; break;
			case kSettingNetwork: value = wifi_ssid[0] ? wifi_ssid : "Not connected"; break;
			case kSettingIp: getWifiIp(ip, sizeof(ip)); value = ip[0] ? ip : "Not connected"; break;
			case kSettingFtp: value = Wifi_isServiceOn("ftp") ? "On" : "Off"; break;
			case kSettingNtp: value = Wifi_isNtpOn() ? "On" : "Off"; break;
			case kSettingPowerSave: value = Wifi_isPowerSaveOn() ? "On" : "Off"; break;
			case kSettingScraper:
				value = wifi_on ? Covers_getStatus(-1, 1, covers, sizeof(covers), &bar_value, &bar_max) : "Needs WiFi";
				snprintf(widest, sizeof(widest), "%i/%i", bar_max, bar_max);
				break;
			case kSettingUpdate:
				value = Update_getStatus(update, sizeof(update), &bar_value, &bar_max);
				snprintf(widest, sizeof(widest), "%i%%", bar_max);
				break;
			case kSettingBrightness: bar_value = GetBrightness(); bar_min = MIN_BRIGHTNESS; bar_max = MAX_BRIGHTNESS; break;
			case kSettingVolume: bar_value = GetVolume(); bar_min = MIN_VOLUME; bar_max = MAX_VOLUME; break;
			case kSettingPowerButton: value = GetPowerButton() ? "Power off" : "Sleep"; break;
			case kSettingAutoSleep: value = auto_sleeps[GetAutoSleep()]; break;
			case kSettingInfo: value = release; break;
		}
		if (value && !value[0]) value = NULL;

		int x = Screen.main.list.x;
		int y = Screen.main.list.y + (j * Screen.main.list.line_height);
		int pill_y = y - ((Screen.main.list.row_height - Screen.main.list.line_height) / 2);
		int value_x = Screen.settings.list.value_x;
		int max_value_width = Screen.width - Screen.main.list.x - Screen.main.list.ox - value_x;

		SDL_Surface* label_text = GFX_getText(labels[i], 2, disabled ? -1 : (selected ? 2 : 0));
		SDL_Surface* value_text = value ? GFX_getText(value, 2, disabled ? -1 : (selected ? 1 : 3)) : NULL;
		int value_width = value_text ? (value_text->w<max_value_width ? value_text->w : max_value_width) : 0;
		int text_x = value_x;
		if (bar_value>=0 && value_text) { // the count after the bar keeps the room of its widest, 0 being the widest digit, so the pill stays put while it counts
			for (char* c=widest; *c; c++) if (isdigit((unsigned char)*c)) *c = '0';
			SDL_Surface* room = GFX_getText(widest, 2, 3);
			value_width = room->w>value_text->w ? room->w : value_text->w;
			SDL_FreeSurface(room);
			text_x = value_x + Screen.settings.list.bar_width + Screen.settings.networks.gap + value_width - value_text->w;
		}

		if (selected) {
			int width = (2 * Screen.main.list.ox) + label_text->w;
			if (bar_value>=0) width = value_x + Screen.settings.list.bar_width + (value_text ? Screen.settings.networks.gap + value_width : 0) + Screen.main.list.ox - x;
			else if (value_text) width = value_x + value_width + Screen.main.list.ox - x;
			GFX_blitPillShape(surface, pill_menu, SDL_MapRGB(surface->format, WHITE_TRIAD), x, pill_y, width);
		}

		SDL_BlitSurface(label_text, NULL, surface, &(SDL_Rect){x+Screen.main.list.ox,y+Screen.main.list.oy});
		SDL_FreeSurface(label_text);
		if (value_text) {
			SDL_BlitSurface(value_text, &(SDL_Rect){0,0,max_value_width,value_text->h}, surface, &(SDL_Rect){text_x,y+Screen.main.list.oy});
			SDL_FreeSurface(value_text);
		}
		if (bar_value>=0) blitBar(surface, value_x, pill_y + ((pill_menu->h - Screen.group.bar.height) / 2), bar_value, bar_min, bar_max, selected);
	}
}

static void Scraper_open(void) { // the page, with the counts Settings read
	Covers_ensureScanned();
	int count = 2 + covers_system_count;
	if (scraper_selected>=count) scraper_selected = count-1;
	if (scraper_start>scraper_selected) scraper_start = scraper_selected;
}
static void Scraper_move(int step) { // to the next row, keeps it visible
	int count = 2 + covers_system_count; // the region, all systems, then a row per system
	scraper_selected = (scraper_selected + count + step) % count;
	int row_count = Screen.main.list.row_count;
	if (scraper_selected<scraper_start) scraper_start = scraper_selected;
	else if (scraper_selected>=scraper_start+row_count) scraper_start = scraper_selected - row_count + 1;
}
static void Scraper_blit(SDL_Surface* surface, int group_width) {
	blitTitle(surface, "Scraper", group_width);

	int count = 2 + covers_system_count;
	for (int j=0; j<Screen.main.list.row_count && scraper_start+j<count; j++) {
		int row = scraper_start + j;
		int selected = row==scraper_selected;
		char* label;
		char status[64];
		int done = -1;
		int total = 0;
		if (row==0) {
			label = "Region";
			snprintf(status, sizeof(status), "%s", covers_regions[covers_region]);
		}
		else {
			int index = row - 2; // -1 for all
			label = index<0 ? "All systems" : covers_systems[index].name;
			Covers_getStatus(index, 0, status, sizeof(status), &done, &total);
		}

		int x = Screen.main.list.x;
		int y = Screen.main.list.y + (j * Screen.main.list.line_height);
		int pill_y = y - ((Screen.main.list.row_height - Screen.main.list.line_height) / 2);
		int width = Screen.width - (2 * Screen.main.list.x);
		if (selected) GFX_blitPillShape(surface, pill_menu, SDL_MapRGB(surface->format, WHITE_TRIAD), x, pill_y, width);

		// from the right: the status, then the bar of the progress
		int right = x + width - Screen.main.list.ox;
		SDL_Surface* text = GFX_getText(status, 0, selected ? 1 : 3);
		SDL_BlitSurface(text, NULL, surface, &(SDL_Rect){right-text->w,pill_y+(Screen.main.list.row_height-text->h)/2});
		if (done>=0) { // the count keeps the room of the widest of the load, 0 being the widest digit, so the bars stay put while they count
			char widest[32];
			snprintf(widest, sizeof(widest), "%i/%i", covers_total, covers_total);
			for (char* c=widest; *c; c++) if (*c!='/') *c = '0';
			SDL_Surface* room = GFX_getText(widest, 0, 3);
			right -= (room->w>text->w ? room->w : text->w) + Screen.settings.networks.gap + Screen.settings.list.bar_width;
			SDL_FreeSurface(room);
			blitBar(surface, right, pill_y + ((pill_menu->h - Screen.group.bar.height) / 2), done, 0, total, selected);
		}
		else right -= text->w;
		SDL_FreeSurface(text);

		int name_x = x + Screen.main.list.ox;
		int max_width = right - Screen.settings.networks.gap - name_x;
		SDL_Surface* name = GFX_getText(label, 2, selected ? 2 : 0);
		SDL_BlitSurface(name, &(SDL_Rect){0,0,max_width,name->h}, surface, &(SDL_Rect){name_x,y+Screen.main.list.oy});
		SDL_FreeSurface(name);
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
	GFX_blitPillShape(surface, pill_menu_dark_gray, SDL_MapRGB(surface->format, DARK_GRAY_TRIAD), x, y, width);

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

#define kMissingPortPath "/tmp/MissingPortFile.tmp" // a port's launch script writes it when the port's data is not there, as on Onion
static char missing_port[512]; // what is missing, the launcher shows it when it starts again

static int Missing_read(void) { // 1 when the port started last found its data missing
	if (!exists(kMissingPortPath)) return 0;
	getFile(kMissingPortPath, missing_port, sizeof(missing_port));
	unlink(kMissingPortPath);
	trimTrailingNewlines(missing_port);
	char* tmp;
	while ((tmp = strstr(missing_port, "\\n"))) { // echo leaves the \n of its text as it is
		tmp[0] = '\n';
		memmove(tmp+1, tmp+2, strlen(tmp+2)+1);
	}
	return 1;
}
static void Missing_blit(SDL_Surface* surface, int group_width) {
	Entry* entry = top->entries->count>0 ? top->entries->items[top->selected] : NULL; // the port, selected again
	blitTitle(surface, entry ? entry->name : "Ports", group_width);
	GFX_blitBodyCopy(surface, missing_port, 0,0,Screen.width,Screen.height);
}

///////////////////////////////////////

int main (int argc, char *argv[]) {
	if (autoResume()) return 0; // nothing to do

	putenv("SDL_HIDE_BATTERY=1");
	
	SDL_Init(SDL_INIT_VIDEO);
	TTF_Init();
	
	SDL_ShowCursor(0);
	SDL_EnableKeyRepeat(300,100);
	
	InitSettings();
	
	SDL_Surface* screen = SDL_SetVideoMode(Screen.width, Screen.height, 16, SDL_HWSURFACE | SDL_DOUBLEBUF);
	
	GFX_init();
	GFX_ready();
	Carousel_init();
	Settings_init();
	Covers_init();
	Update_init();
	
	Menu_init();
	
	Input_reset();
	int dirty = 1;
	int was_charging = isCharging();
	int was_charge = getInt("/tmp/battery");
	unsigned long charge_start = SDL_GetTicks();
	int page = kPageGames;
	if (Missing_read()) page = kPageMissing;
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
	unsigned long launch_start = 0; // of the launch animation, 0 without
	unsigned long prior_frame_start = SDL_GetTicks();
	Entry* resume_entry = NULL; // the hint shows whether it resumes
	while (!quit) {
		unsigned long frame_start = SDL_GetTicks();
		
		Input_poll();
			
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
					Wifi_toggleNtp();
				}
				else if (settings_selected==kSettingPowerSave) {
					Wifi_togglePowerSave();
				}
				else if (settings_selected==kSettingScraper && isWifiOn()) {
					page = kPageScraper;
					Scraper_open();
				}
				else if (settings_selected==kSettingUpdate) {
					Update_press();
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
				else if (settings_selected==kSettingAutoSleep) {
					SetAutoSleep((GetAutoSleep() + 1) % kAutoSleepCount);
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
		else if (page==kPageScraper) {
			if (Input_justPressed(kButtonB)) {
				page = kPageSettings;
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonUp)) {
				Scraper_move(-1);
				dirty = 1;
			}
			else if (Input_justRepeated(kButtonDown)) {
				Scraper_move(1);
				dirty = 1;
			}
			else if (scraper_selected==0 && (Input_justRepeated(kButtonLeft) || Input_justRepeated(kButtonRight))) {
				Covers_setRegion(Input_justRepeated(kButtonLeft) ? -1 : 1);
				dirty = 1;
			}
			else if (scraper_selected>0 && Input_justPressed(kButtonA)) {
				int target = scraper_selected - 2; // -1 for all
				if (Covers_isLoadingTarget(target)) Covers_stop();
				else if (Covers_getMissing(target)) Covers_load(target);
				dirty = 1;
			}
		}
		else if (page==kPageMissing) {
			if (Input_justPressed(kButtonB)) {
				page = kPageGames;
				dirty = 1;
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
		else if (launch_start) { // the selected box zooms, then the screen fades to black and it opens
			if (frame_start-launch_start>=kLaunchFade) {
				Entry_open(top->entries->items[top->selected]);
				if (!quit) launch_start = 0; // eg. an m3u without discs opens as a folder
			}
			dirty = 1;
		}
		else {
			if (Input_justReleased(kButtonMenu) && show_setting == 0) {
				page = kPageSettings;
				settings_selected = 0;
				settings_start = 0;
				Covers_rescan();
				dirty = 1;
			}
			
			if (stack->count==2 && ((Directory*)stack->items[0])->entries->count>1) { // only a shelf open, switches it
				if (Input_justRepeated(kButtonUp)) Shelf_step(-1);
				else if (Input_justRepeated(kButtonDown)) Shelf_step(1);
				total = top->entries->count;
			}

			if (total>1) {
				if (Input_justRepeated(kButtonLeft)) Directory_step(top, -1);
				else if (Input_justRepeated(kButtonRight)) Directory_step(top, 1);
			}
			
			if (total>0 && !Input_isPressed(kButtonStart) && !Input_isPressed(kButtonSelect)) { // an empty folder has no entry to jump from
				if (Input_justRepeated(kButtonL)) { // previous alpha
					Entry* entry = top->entries->items[top->selected];
					int i = entry->alpha-1;
					if (i>=0) Directory_jump(top, top->alphas->items[i]);
				}
				else if (Input_justRepeated(kButtonR)) { // next alpha
					Entry* entry = top->entries->items[top->selected];
					int i = entry->alpha+1;
					if (i<top->alphas->count) Directory_jump(top, top->alphas->items[i]);
				}
			}

			if (total>0 && Input_justReleased(kButtonResume)) {
				if (can_resume) {
					should_resume = 1;
					launch_start = frame_start;
					dirty = 1;
				}
			}
			else if (total>0 && Input_justPressed(kButtonA)) {
				Entry* entry = top->entries->items[top->selected];
				if (isLaunchable(entry)) launch_start = frame_start;
				else Entry_open(entry);
				dirty = 1;
			}
			else if (Input_justPressed(kButtonB) && stack->count>2) {
				closeDirectory();
				dirty = 1;
			}
			total = top->entries->count;
	
			Entry* entry = total>0 ? top->entries->items[top->selected] : NULL;
			if (entry!=resume_entry) {
				resume_entry = entry;
				if (entry) readyResume(entry);
				else can_resume = 0;
				dirty = 1;
			}
		}

		double dt = (frame_start - prior_frame_start) / 1000.0;
		if (dt>0.05) dt = 0.05; // eg. after sleep
		prior_frame_start = frame_start;
		if (Carousel_turn(dt)) dirty = 1;
		if (page==kPageGames && !launch_start && Carousel_load()) dirty = 1;
		if (Covers_update() && (page==kPageSettings || page==kPageScraper)) dirty = 1;
		if (page==kPageSettings) Update_autoCheck();
		if (Update_update() && page==kPageSettings) dirty = 1;

		unsigned long now = SDL_GetTicks();
		if (Input_anyPressed()) cancel_start = now;

		#define kChargeDelay 1000
		int charge_changed = 0;
		int battery_empty = 0;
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
			battery_empty = isBatteryEmpty();
			charge_start = now;
		}

		if (battery_empty || (power_start && now-power_start>=1000) || (Input_justReleased(kButtonSleep) && GetPowerButton())) {
			powerOff(0);
			// return 0; // we should never reach this point
		}
		if (Input_justPressed(kButtonSleep)) {
			power_start = now;
		}

		int sleep_delay = getAutosleepDelay(); // 0:never
		if (sleep_delay && now-cancel_start>=sleep_delay && (preventAutosleep() || Update_isRunning())) cancel_start = now; // a download would stop

		if ((sleep_delay && now-cancel_start>=sleep_delay) || Input_justReleased(kButtonSleep)) // || Input_justPressed(kButtonMenu))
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
			wifi_start = now; // once per second, not every frame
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

			if (page==kPageGames) { // under the pills, a shelf sliding in passes below them
				float zoom = 0;
				if (launch_start) {
					float progress = (now - launch_start) / (float)kLaunchZoom;
					if (progress>1) progress = 1;
					zoom = progress * progress * (3 - (2 * progress));
				}
				Carousel_blit(screen, zoom);
			}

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
			else if (page==kPageScraper) {
				Scraper_blit(screen, group_width);
			}
			else if (page==kPageMissing) {
				Missing_blit(screen, group_width);
			}
			else {
				char* name = stack->count>1 ? top->name : "Systems";
				trimSortingMeta(&name);
				blitTitle(screen, name, group_width);
				if (total==0) GFX_blitBodyCopy(screen, "Empty folder", 0,0,Screen.width,Screen.height);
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
				if (settings_selected==kSettingWifi || settings_selected==kSettingFtp || settings_selected==kSettingNtp || settings_selected==kSettingPowerSave || settings_selected==kSettingPowerButton || settings_selected==kSettingAutoSleep) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","CHANGE", NULL }, 1);
				}
				else if (settings_selected==kSettingNetwork || (settings_selected==kSettingScraper && isWifiOn())) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","OPEN", NULL }, 1);
				}
				else if (settings_selected==kSettingUpdate && Update_getAction()) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A",update_actions[Update_getAction()], NULL }, 1);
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
			else if (page==kPageScraper) {
				int target = scraper_selected - 2; // -1 for all
				if (scraper_selected==0) {
					GFX_blitButtonGroup(screen, (char*[]){ "LEFT/RIGHT","CHANGE", NULL }, 1); // no room for B next to POWER OFF
				}
				else if (Covers_isLoadingTarget(target)) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","STOP", NULL }, 1);
				}
				else if (Covers_getMissing(target)) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","LOAD", NULL }, 1);
				}
				else {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", NULL }, 1);
				}
			}
			else if (page==kPageMissing) {
				GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", NULL }, 1);
			}
			else if (total==0) {
				if (stack->count>2) {
					GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", NULL }, 1);
				}
			}
			else if (stack->count>2) {
				GFX_blitButtonGroup(screen, (char*[]){ "B","BACK", "A","OPEN", NULL }, 1);
			}
			else {
				GFX_blitButtonGroup(screen, (char*[]){ "A","OPEN", NULL }, 1);
			}

			if (launch_start && now-launch_start>kLaunchZoom) { // fades to black
				Carousel_fade(screen, (now - launch_start - kLaunchZoom) / (float)(kLaunchFade - kLaunchZoom));
			}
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

	int covers_ended = Covers_quit();
	int update_ended = Update_quit();
	if (covers_ended && update_ended && https_ready) Https_quit(); // else a thread still uses it, the exit ends it
	Menu_quit();
	Settings_quit();
	Carousel_quit();
	GFX_quit();

	SDL_Quit();
	QuitSettings();
}
