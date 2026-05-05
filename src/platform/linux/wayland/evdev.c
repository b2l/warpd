#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define MAX_KEYBOARDS 8

static int kbd_fds[MAX_KEYBOARDS];
static int nr_keyboards = 0;

static int is_keyboard(int fd)
{
	unsigned long evbits[((EV_MAX + 1) + 31) / 32] = {0};
	unsigned long keybits[((KEY_MAX + 1) + 31) / 32] = {0};
	int i;

	if (ioctl(fd, EVIOCGBIT(0, sizeof(evbits)), evbits) < 0)
		return 0;

	if (!(evbits[EV_KEY / 32] & (1u << (EV_KEY % 32))))
		return 0;

	if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keybits)), keybits) < 0)
		return 0;

	for (i = KEY_A; i <= KEY_Z; i++) {
		if (!(keybits[i / 32] & (1u << (i % 32))))
			return 0;
	}

	return 1;
}

int evdev_grab(void)
{
	struct dirent *ent;
	DIR *dir;
	char path[280];

	nr_keyboards = 0;

	dir = opendir("/dev/input");
	if (!dir) {
		perror("evdev: opendir /dev/input");
		return -1;
	}

	while ((ent = readdir(dir))) {
		int fd;

		if (strncmp(ent->d_name, "event", 5) != 0)
			continue;

		snprintf(path, sizeof(path), "/dev/input/%s", ent->d_name);
		fd = open(path, O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;

		if (is_keyboard(fd)) {
			if (ioctl(fd, EVIOCGRAB, 1) < 0) {
				perror("evdev: EVIOCGRAB");
				close(fd);
				continue;
			}

			kbd_fds[nr_keyboards++] = fd;
			if (nr_keyboards >= MAX_KEYBOARDS)
				break;
		} else {
			close(fd);
		}
	}

	closedir(dir);

	if (nr_keyboards == 0) {
		fprintf(stderr, "evdev: no keyboards found\n");
		return -1;
	}

	return 0;
}

void evdev_ungrab(void)
{
	int i;

	for (i = 0; i < nr_keyboards; i++) {
		ioctl(kbd_fds[i], EVIOCGRAB, 0);
		close(kbd_fds[i]);
	}

	nr_keyboards = 0;
}

int evdev_next_event(int timeout, uint8_t *code, uint8_t *pressed)
{
	struct pollfd pfds[MAX_KEYBOARDS];
	int i;

	while (1) {
		for (i = 0; i < nr_keyboards; i++) {
			pfds[i].fd = kbd_fds[i];
			pfds[i].events = POLLIN;
		}

		if (poll(pfds, nr_keyboards, timeout ? timeout : -1) <= 0)
			return 0;

		for (i = 0; i < nr_keyboards; i++) {
			if (!(pfds[i].revents & POLLIN))
				continue;

			struct input_event ev;

			if (read(kbd_fds[i], &ev, sizeof(ev)) != sizeof(ev))
				continue;

			if (ev.type != EV_KEY)
				continue;

			/* value: 0=release, 1=press, 2=repeat */
			if (ev.value > 1)
				continue;

			*code = ev.code;
			*pressed = ev.value;
			return 1;
		}
	}
}
