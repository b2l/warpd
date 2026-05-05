#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define MAX_KEYBOARDS 8

static int kbd_fds[MAX_KEYBOARDS];
static int nr_keyboards = 0;

/*
 * Check if a device has KEY_A..KEY_Z by reading sysfs capabilities.
 * This avoids opening the device fd, which can be slow for some devices.
 */
static int sysfs_is_keyboard(const char *event_name)
{
	char path[280];
	char buf[512];
	unsigned long keys[((KEY_MAX + 1) + 63) / 64] = {0};
	int fd, n, i, word;

	snprintf(path, sizeof(path),
		 "/sys/class/input/%s/device/capabilities/key", event_name);

	fd = open(path, O_RDONLY);
	if (fd < 0)
		return 0;

	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);

	if (n <= 0)
		return 0;

	buf[n] = 0;

	/*
	 * The capabilities file contains space-separated hex words,
	 * most significant first. Parse from right to left.
	 */
	word = 0;
	for (i = n - 1; i >= 0; i--) {
		if (buf[i] == ' ' || buf[i] == '\n') {
			buf[i] = 0;
			continue;
		}

		/* Find start of this hex word */
		int start = i;
		while (start > 0 && buf[start - 1] != ' '
		       && buf[start - 1] != '\n' && buf[start - 1] != 0)
			start--;

		if (word < (int)(sizeof(keys) / sizeof(keys[0])))
			keys[word] = strtoul(&buf[start], NULL, 16);
		word++;
		i = start;
	}

	for (i = KEY_A; i <= KEY_Z; i++) {
		if (!(keys[i / 64] & (1UL << (i % 64))))
			return 0;
	}

	return 1;
}

static char kbd_paths[MAX_KEYBOARDS][280];
static int nr_kbd_paths = 0;

void evdev_scan(void)
{
	struct dirent *ent;
	DIR *dir;

	nr_kbd_paths = 0;

	dir = opendir("/sys/class/input");
	if (!dir) {
		perror("evdev: opendir /sys/class/input");
		return;
	}

	while ((ent = readdir(dir))) {
		if (strncmp(ent->d_name, "event", 5) != 0)
			continue;

		if (sysfs_is_keyboard(ent->d_name)) {
			snprintf(kbd_paths[nr_kbd_paths],
				 sizeof(kbd_paths[0]),
				 "/dev/input/%s", ent->d_name);
			nr_kbd_paths++;

			if (nr_kbd_paths >= MAX_KEYBOARDS)
				break;
		}
	}

	closedir(dir);
}

int evdev_grab(void)
{
	int i;

	nr_keyboards = 0;

	for (i = 0; i < nr_kbd_paths; i++) {
		int fd = open(kbd_paths[i], O_RDONLY | O_NONBLOCK);
		if (fd < 0)
			continue;

		if (ioctl(fd, EVIOCGRAB, 1) < 0) {
			close(fd);
			continue;
		}

		kbd_fds[nr_keyboards++] = fd;
	}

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
