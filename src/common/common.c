#include <stdio.h>
#include <string.h>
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
		.cover = {
			.x		= 380,
			.y		= 96,
			.width	= 240,
			.height	= 240,
			.inset	= 12,
			.ox		= 16,
			.oy		= 12,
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
	return (file_name[0]=='.' || file_name[0]=='_' || suffixMatch(".sbi", file_name) || exactMatch(kCoverDir, file_name));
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
