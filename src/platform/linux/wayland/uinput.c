#include <errno.h>
#include <fcntl.h>
#include <linux/uinput.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int uinput_fd = -1;

static void emit(int type, int code, int val)
{
	struct input_event ev = {0};

	ev.type = type;
	ev.code = code;
	ev.value = val;

	if (write(uinput_fd, &ev, sizeof(ev)) < 0)
		perror("uinput: write");
}

int uinput_init(void)
{
	struct uinput_setup setup = {0};

	uinput_fd = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
	if (uinput_fd < 0) {
		fprintf(stderr, "uinput: open /dev/uinput: %s\n",
			strerror(errno));
		return -1;
	}

	ioctl(uinput_fd, UI_SET_EVBIT, EV_REL);
	ioctl(uinput_fd, UI_SET_EVBIT, EV_KEY);
	ioctl(uinput_fd, UI_SET_RELBIT, REL_X);
	ioctl(uinput_fd, UI_SET_RELBIT, REL_Y);
	ioctl(uinput_fd, UI_SET_RELBIT, REL_WHEEL);
	ioctl(uinput_fd, UI_SET_RELBIT, REL_HWHEEL);
	ioctl(uinput_fd, UI_SET_RELBIT, REL_WHEEL_HI_RES);
	ioctl(uinput_fd, UI_SET_RELBIT, REL_HWHEEL_HI_RES);
	ioctl(uinput_fd, UI_SET_KEYBIT, BTN_LEFT);
	ioctl(uinput_fd, UI_SET_KEYBIT, BTN_RIGHT);
	ioctl(uinput_fd, UI_SET_KEYBIT, BTN_MIDDLE);

	snprintf(setup.name, UINPUT_MAX_NAME_SIZE, "warpd");
	setup.id.bustype = BUS_VIRTUAL;
	setup.id.vendor = 0x1234;
	setup.id.product = 0x5678;

	if (ioctl(uinput_fd, UI_DEV_SETUP, &setup) < 0 ||
	    ioctl(uinput_fd, UI_DEV_CREATE) < 0) {
		perror("uinput: device creation failed");
		close(uinput_fd);
		uinput_fd = -1;
		return -1;
	}

	usleep(200000);

	return 0;
}

void uinput_destroy(void)
{
	if (uinput_fd >= 0) {
		ioctl(uinput_fd, UI_DEV_DESTROY);
		close(uinput_fd);
		uinput_fd = -1;
	}
}

static int normalize_btn(int btn)
{
	switch (btn) {
	case 1: return BTN_LEFT;
	case 2: return BTN_MIDDLE;
	case 3: return BTN_RIGHT;
	default: return BTN_LEFT;
	}
}

void uinput_click(int btn)
{
	int code = normalize_btn(btn);

	emit(EV_KEY, code, 1);
	emit(EV_SYN, SYN_REPORT, 0);
	emit(EV_KEY, code, 0);
	emit(EV_SYN, SYN_REPORT, 0);
}

void uinput_mouse_down(int btn)
{
	emit(EV_KEY, normalize_btn(btn), 1);
	emit(EV_SYN, SYN_REPORT, 0);
}

void uinput_mouse_up(int btn)
{
	emit(EV_KEY, normalize_btn(btn), 0);
	emit(EV_SYN, SYN_REPORT, 0);
}

void uinput_scroll(int direction)
{
	int val = direction == 1 ? -1 : 1;

	emit(EV_REL, REL_WHEEL, val);
	emit(EV_REL, REL_WHEEL_HI_RES, val * 120);
	emit(EV_SYN, SYN_REPORT, 0);
}
