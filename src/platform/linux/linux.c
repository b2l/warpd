#include "../../platform.h"

void wayland_init();

void platform_run(int (*main) (struct platform *platform))
{
	struct platform platform;

	wayland_init(&platform);

	exit(main(&platform));
}
