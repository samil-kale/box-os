// switches the power saving of the wifi, like `iw dev wlan0 set power_save on|off`, over nl80211 without libnl
// usage: powersave on|off, exits with 1 when the driver refuses or wlan0 is down

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include <net/if.h>
#include <sys/socket.h>
#include <linux/netlink.h>
#include <linux/genetlink.h>
#include <linux/nl80211.h>
#include <unistd.h>

#define kInterface "wlan0"

typedef struct Message {
	struct nlmsghdr header;
	struct genlmsghdr genl;
	char attrs[64];
} Message;

static char reply[16384]; // the family's reply lists all of nl80211's commands

static void Message_init(Message* self, int type, int flags, int cmd) {
	memset(self, 0, sizeof(Message));
	self->header.nlmsg_len = NLMSG_LENGTH(GENL_HDRLEN);
	self->header.nlmsg_type = type;
	self->header.nlmsg_flags = NLM_F_REQUEST | flags;
	self->genl.cmd = cmd;
	self->genl.version = 1;
}
static void Message_add(Message* self, int type, void* data, int length) {
	struct nlattr* attr = (struct nlattr*)((char*)self + NLMSG_ALIGN(self->header.nlmsg_len));
	attr->nla_type = type;
	attr->nla_len = NLA_HDRLEN + length;
	memcpy((char*)attr + NLA_HDRLEN, data, length);
	self->header.nlmsg_len = NLMSG_ALIGN(self->header.nlmsg_len) + NLA_ALIGN(attr->nla_len);
}

static struct nlmsghdr* request(int fd, Message* msg) { // the reply, NULL when it fails
	if (send(fd, msg, msg->header.nlmsg_len, 0)<0) return NULL;
	int length = recv(fd, reply, sizeof(reply), 0);
	struct nlmsghdr* header = (struct nlmsghdr*)reply;
	if (length<(int)sizeof(struct nlmsghdr) || !NLMSG_OK(header, length)) return NULL;
	return header;
}

static int getFamily(int fd) { // of nl80211, -1 without
	Message msg;
	Message_init(&msg, GENL_ID_CTRL, 0, CTRL_CMD_GETFAMILY);
	Message_add(&msg, CTRL_ATTR_FAMILY_NAME, NL80211_GENL_NAME, strlen(NL80211_GENL_NAME)+1);
	struct nlmsghdr* header = request(fd, &msg);
	if (!header || header->nlmsg_type==NLMSG_ERROR) return -1;

	int length = header->nlmsg_len - NLMSG_LENGTH(GENL_HDRLEN);
	struct nlattr* attr = (struct nlattr*)((char*)NLMSG_DATA(header) + GENL_HDRLEN);
	while (length>=NLA_HDRLEN && attr->nla_len>=NLA_HDRLEN && attr->nla_len<=length) {
		if (attr->nla_type==CTRL_ATTR_FAMILY_ID) return *(uint16_t*)((char*)attr + NLA_HDRLEN);
		length -= NLA_ALIGN(attr->nla_len);
		attr = (struct nlattr*)((char*)attr + NLA_ALIGN(attr->nla_len));
	}
	return -1;
}

int main(int argc, char* argv[]) {
	if (argc<2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
		fprintf(stderr, "usage: powersave on|off\n");
		return 1;
	}
	uint32_t state = strcmp(argv[1], "on")==0 ? NL80211_PS_ENABLED : NL80211_PS_DISABLED;
	uint32_t index = if_nametoindex(kInterface);
	if (!index) {
		fprintf(stderr, "powersave: no %s\n", kInterface);
		return 1;
	}

	int fd = socket(AF_NETLINK, SOCK_RAW, NETLINK_GENERIC);
	if (fd<0) {
		perror("powersave: socket");
		return 1;
	}
	struct sockaddr_nl local = {.nl_family=AF_NETLINK};
	int family = bind(fd, (struct sockaddr*)&local, sizeof(local))==0 ? getFamily(fd) : -1;
	if (family<0) {
		fprintf(stderr, "powersave: no nl80211\n");
		close(fd);
		return 1;
	}

	Message msg;
	Message_init(&msg, family, NLM_F_ACK, NL80211_CMD_SET_POWER_SAVE);
	Message_add(&msg, NL80211_ATTR_IFINDEX, &index, sizeof(index));
	Message_add(&msg, NL80211_ATTR_PS_STATE, &state, sizeof(state));
	struct nlmsghdr* header = request(fd, &msg);
	close(fd);

	if (!header || header->nlmsg_type!=NLMSG_ERROR) { // the acknowledgement is an error message too, with error 0
		fprintf(stderr, "powersave: no reply\n");
		return 1;
	}
	int error = ((struct nlmsgerr*)NLMSG_DATA(header))->error;
	if (error) {
		fprintf(stderr, "powersave: %s\n", strerror(-error));
		return 1;
	}
	return 0;
}
