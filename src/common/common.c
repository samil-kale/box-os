#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>

#include "common.h"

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
		.tiny_size		= 14,
		.pill_size		= 16,
		.small_size		= 18,
		.medium_size	= 21,
		.large_size 	= 24,
		.small_oy		= 6,
		.medium_oy 		= 8,
		.large_oy 		= 8,
	},

	.group = {
		.padding		= 14,
		.size			= 44,
		.inset			= 15,
		.button_size	= 28,
		.button_margin	= 8,
		.icon_gap		= 14,
		.bar = {
			.ox		= 10,
			.width	= 132,
			.height	= 6,
		},
	},

	.main = {
		.list = {
			.row_count		= 7,
			.x				= 14,
			.y				= 65,
			.ox				= 18,
			.oy				= 8,
			.line_height	= 50,
			.row_height		= 40,
			.alt_ox			= 48, // from right
			.alt_oy			= 15,
		},
		.carousel = {
			.floor_y		= 338,
			.lift			= 4,
			.lid			= 120,
			.perspective	= 700,
			.stage_width	= 254,
			.stage_height	= 240,
			.gap			= 54,
			.edge_ox		= 4,
			.title_y		= 384,
			.spine_size		= 13,
			.spine_oy		= 12,
			.name_ox		= 12,
			.name_oy		= 17,
			.name_line_height	= 22,
		},
	},

	.menu = {
		.slots = {
			.x	= 412,
			.y	= 358,
			.ox	= 12,
		},
		.disc = {
			.ox = 136,
			.oy = 15,
		},
		.preview = {
			.x		= 292,
			.y		= 105,
			.width	= 332,
			.height	= 270,
			.inset	= 6,
		},

		.title = {
			.ox = 16,
		},
		.window = {
			.x		= 14,
			.y		= 105,
			.width	= 274,
			.height	= 270,
		},
		.list = {
			.x				=  46,
			.y				=  115,
			.oy				=  8,
			.line_height	=  50,
			.row_height		=  40,
			.pill_ox		=  15, // as far from the window as the first pill from its top
		},
		.arrow = {
			.ox = 32, // from right
			.oy = 16,
		},
	},

	.settings = {
		.list = {
			.value_x	= 206,
			.bar_width	= 120,
		},
		.networks = {
			.gap = 15,
		},
		.keyboard = {
			.input_y		= 70,
			.input_oy		= 1,
			.cursor_width	= 3,
			.cursor_height	= 27,
			.cursor_ox		= 2,
			.cursor_oy		= 2,
			.x				= 98,
			.y				= 130,
			.key_width		= 39,
			.key_gap		= 6,
			.row_gap		= 10,
		},
	},

	.body = {
		.line_height = 36, // paired with Screen.font.large_size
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
	.collectionsDir = "/mnt/SDCARD/Collections",
	.portsDir		= "/mnt/SDCARD/Roms/PORTS", // Onion's, a shelf of the shortcuts in its Shortcuts folder
};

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
	return (file_name[0]=='.' || file_name[0]=='_' || suffixMatch(".sbi", file_name) || strcasecmp(kCoverDir, file_name)==0); // imgs of older versions too
}

void trimTrailingParens(char* name) {
	char* tmp;
	
	// remove trailing parens (round and square)
	char safe_name[256];
	strcpy(safe_name,name);
	while ((tmp=strrchr(name, '('))!=NULL || (tmp=strrchr(name, '['))!=NULL) {
		if (tmp==name) break;
		tmp[0] = '\0';
		tmp = name;
	}
	
	// make sure we haven't nuked the entire name
	if (name[0]=='\0') strcpy(name, safe_name);
	
	// remove trailing whitespace
	tmp = name + strlen(name) - 1;
	while(tmp>name && isspace((unsigned char)*tmp)) tmp--;
	tmp[1] = '\0';
}
void trimSortingMeta(char** str) { // eg. `001) `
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
void getDisplayName(const char* in_name, char* out_name) {
	char* tmp;
	strcpy(out_name, in_name);
	
	// extract just the filename if necessary
	tmp = strrchr(in_name, '/');
	if (tmp) strcpy(out_name, tmp+1);
	
	// remove extension
	tmp = strrchr(out_name, '.');
	if (tmp && strlen(tmp)<=4) tmp[0] = '\0'; // 3 letter extension plus dot

	trimTrailingParens(out_name);
}
void getPortName(const char* in_name, char* out_name) { // a shortcut's, without .port or .notfound, longer than the extensions getDisplayName() removes
	const char* name = strrchr(in_name, '/');
	strcpy(out_name, name ? name+1 : in_name);
	char* tmp = strrchr(out_name, '.');
	if (tmp) tmp[0] = '\0';
	trimTrailingParens(out_name);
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
		memmove(out_name, tmp, strlen(tmp) + 1); // the name of a folder without parenths too, eg. Onion's PORTS
		tmp = out_name;
	}

	// finally extract pak name from parenths if present
	tmp = strrchr(tmp, '(');
	if (tmp) {
		tmp += 1;
		strcpy(out_name, tmp);
		tmp = strchr(out_name,')');
		if (tmp) tmp[0] = '\0';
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
		// ends at what was read, files in /sys and /proc don't report their real size
		size_t size = fread(buffer, sizeof(char), buffer_size-1, file);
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
void putFileAtomic(char* path, char* contents) { // for files on the card: a power cut leaves the old file or the new one, never an empty one
	char tmp_path[256];
	snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", path);
	int fd = open(tmp_path, O_CREAT|O_WRONLY|O_TRUNC, 0644);
	if (fd<0) return;
	size_t size = strlen(contents);
	int written = write(fd, contents, size)==(ssize_t)size && fsync(fd)==0;
	close(fd);
	if (written) rename(tmp_path, path);
	else unlink(tmp_path);
}
void putIntAtomic(char* path, int value) {
	char buffer[8];
	snprintf(buffer, sizeof(buffer), "%d", value);
	putFileAtomic(path, buffer);
}
