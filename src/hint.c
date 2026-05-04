/*
 * warpd - A modal keyboard-driven pointing system.
 *
 * © 2019 Raheman Vaiya (see: LICENSE).
 */

#include "warpd.h"

struct hint *hints;
struct hint matched[MAX_HINTS];

static size_t nr_hints;
static size_t nr_matched;

char last_selected_hint[32];

/* First-pass cell dimensions, used to constrain sift grid. */
static int saved_cell_w, saved_cell_h;

static int parse_layout(const char *str, int *out_rows, int *out_cols,
			char *out_chars)
{
	char buf[512];
	char *tok;
	int rows = 0;
	int cols = 0;
	int n = 0;

	snprintf(buf, sizeof buf, "%s", str);

	for (tok = strtok(buf, " "); tok; tok = strtok(NULL, " ")) {
		int len = strlen(tok);

		if (cols == 0)
			cols = len;
		else if (len != cols) {
			fprintf(stderr,
				"ERROR: layout rows must have equal length\n");
			return -1;
		}

		memcpy(out_chars + n, tok, len);
		n += len;
		rows++;
	}

	*out_rows = rows;
	*out_cols = cols;
	return 0;
}

static void filter(screen_t scr, const char *s)
{
	size_t i;

	nr_matched = 0;
	for (i = 0; i < nr_hints; i++) {
		int match = (strstr(hints[i].label, s) == hints[i].label);

		hints[i].dimmed = !match;
		if (match)
			matched[nr_matched++] = hints[i];
	}

	platform->screen_clear(scr);
	platform->hint_draw(scr, hints, nr_hints);
	platform->commit();
}

static void get_hint_size(screen_t scr, int *w, int *h)
{
	int sw, sh;

	platform->screen_get_dimensions(scr, &sw, &sh);

	if (sw < sh) {
		int tmp = sw;
		sw = sh;
		sh = tmp;
	}

	*w = (sw * config_get_int("hint_size")) / 1000;
	*h = (sh * config_get_int("hint_size")) / 1000;
}

static size_t generate_fullscreen_hints(screen_t scr, struct hint *hints)
{
	int sw, sh;
	int w, h, tw, th;
	int macro_row, macro_col, micro_row, micro_col;
	int mrows, mcols, srows, scols;
	int total_rows, total_cols;
	char mchars[MAX_HINTS], schars[MAX_HINTS];
	size_t n = 0;
	int colgap, rowgap;
	int x_offset, y_offset;

	if (parse_layout(config_get("hint_layout"), &mrows, &mcols, mchars))
		return 0;
	if (parse_layout(config_get("hint_sub_layout"), &srows, &scols, schars))
		return 0;

	total_rows = mrows * srows;
	total_cols = mcols * scols;

	platform->screen_get_dimensions(scr, &sw, &sh);

	get_hint_size(scr, &tw, &th);
	colgap = 1;
	rowgap = 1;
	w = sw / total_cols - colgap;
	h = sh / total_rows - rowgap;

	x_offset = (sw - total_cols * w - (total_cols - 1) * colgap) / 2;
	y_offset = (sh - total_rows * h - (total_rows - 1) * rowgap) / 2;

	saved_cell_w = w;
	saved_cell_h = h;

	for (macro_row = 0; macro_row < mrows; macro_row++) {
		for (micro_row = 0; micro_row < srows; micro_row++) {
			for (macro_col = 0; macro_col < mcols; macro_col++) {
				for (micro_col = 0; micro_col < scols; micro_col++) {
					int orow = macro_row * srows + micro_row;
					int ocol = macro_col * scols + micro_col;
					struct hint *hint = &hints[n++];

					hint->x = x_offset + ocol * (w + colgap);
					hint->y = y_offset + orow * (h + rowgap);
					hint->w = w;
					hint->h = h;
					hint->tw = tw;
					hint->th = th;
					hint->label[0] = mchars[macro_row * mcols + macro_col];
					hint->label[1] = schars[micro_row * scols + micro_col];
					hint->label[2] = 0;
				}
			}
		}
	}

	return n;
}

static int hint_selection(screen_t scr, struct hint *_hints, size_t _nr_hints)
{
	hints = _hints;
	nr_hints = _nr_hints;

	filter(scr, "");

	int rc = 0;
	char buf[32] = {0};
	platform->input_grab_keyboard();

	const char *keys[] = {
		"buttons",
		"hint_exit",
		"hint_undo_all",
		"hint_undo",
	};

	config_input_whitelist(keys, sizeof keys / sizeof keys[0]);

	while (1) {
		struct input_event *ev;
		ssize_t len;

		ev = platform->input_next_event(0);

		if (!ev->pressed)
			continue;

		len = strlen(buf);

		if (config_input_match(ev, "hint_exit")) {
			rc = -1;
			break;
		} else if ((rc = config_input_match(ev, "buttons"))) {
			break;
		} else if (config_input_match(ev, "hint_undo_all")) {
			buf[0] = 0;
		} else if (config_input_match(ev, "hint_undo")) {
			if (len)
				buf[len - 1] = 0;
		} else {
			const char *name = platform->input_lookup_name(ev->code, 0);

			if (!name || name[1])
				continue;

			buf[len++] = name[0];
		}

		filter(scr, buf);

		if (nr_matched > 1) {
			size_t i;
			int min_x, max_x, min_y, max_y;

			min_x = matched[0].x;
			max_x = matched[0].x + matched[0].w;
			min_y = matched[0].y;
			max_y = matched[0].y + matched[0].h;

			for (i = 1; i < nr_matched; i++) {
				if (matched[i].x < min_x)
					min_x = matched[i].x;
				if (matched[i].x + matched[i].w > max_x)
					max_x = matched[i].x + matched[i].w;
				if (matched[i].y < min_y)
					min_y = matched[i].y;
				if (matched[i].y + matched[i].h > max_y)
					max_y = matched[i].y + matched[i].h;
			}

			platform->mouse_move(scr,
					     (min_x + max_x) / 2,
					     (min_y + max_y) / 2);
		} else if (nr_matched == 1) {
			int nx, ny;
			struct hint *h = &matched[0];

			platform->screen_clear(scr);

			nx = h->x + h->w / 2;
			ny = h->y + h->h / 2;

			/*
			 * Wiggle the cursor a single pixel to accommodate
			 * text selection widgets which don't like spontaneous
			 * cursor warping.
			 */
			platform->mouse_move(scr, nx+1, ny+1);

			platform->mouse_move(scr, nx, ny);
			strcpy(last_selected_hint, buf);

			/* Shift held → nudge mode (no auto-click) */
			if (ev->mods & PLATFORM_MOD_SHIFT)
				rc = -2;
			break;
		} else if (nr_matched == 0) {
			break;
		}
	}

	platform->input_ungrab_keyboard();
	platform->screen_clear(scr);

	platform->commit();
	return rc;
}

static int sift()
{
	int gap;
	int w, h;
	int rows, cols;
	char chars[MAX_HINTS];
	int x, y;
	int sh, sw;
	int row, col;
	size_t n = 0;
	screen_t scr;
	struct hint hints[MAX_HINTS];

	if (parse_layout(config_get("hint2_layout"), &rows, &cols, chars))
		return -1;

	platform->mouse_get_position(&scr, &x, &y);
	platform->screen_get_dimensions(scr, &sw, &sh);

	gap = 1;
	w = (saved_cell_w - (cols - 1) * gap) / cols;
	h = (saved_cell_h - (rows - 1) * gap) / rows;

	x -= ((w + gap) * cols) / 2;
	y -= ((h + gap) * rows) / 2;

	for (row = 0; row < rows; row++) {
		for (col = 0; col < cols; col++) {
			hints[n].x = x + (w + gap) * col;
			hints[n].y = y + (h + gap) * row;
			hints[n].w = w;
			hints[n].h = h;
			hints[n].tw = w;
			hints[n].th = h;
			hints[n].label[0] = chars[row * cols + col];
			hints[n].label[1] = 0;
			n++;
		}
	}

	return hint_selection(scr, hints, n);
}

void init_hints()
{
	platform->init_hint(config_get("hint_bgcolor"),
			    config_get("hint_fgcolor"),
			    config_get_int("hint_border_radius"),
			    config_get("hint_font"));
}

int hintspec_mode()
{
	screen_t scr;
	int sw, sh;
	int w, h;

	int n = 0;
	struct hint hints[MAX_HINTS];

	platform->mouse_get_position(&scr, NULL, NULL);
	platform->screen_get_dimensions(scr, &sw, &sh);

	get_hint_size(scr, &w, &h);

	while (scanf("%15s %d %d",
		hints[n].label,
		&hints[n].x,
		&hints[n].y) == 3) {

		hints[n].w = w;
		hints[n].h = h;
		hints[n].tw = w;
		hints[n].th = h;
		hints[n].x -= w/2;
		hints[n].y -= h/2;

		n++;
	}

	return hint_selection(scr, hints, n);
}

int full_hint_mode(int second_pass)
{
	int mx, my;
	int rc;
	screen_t scr;
	struct hint hints[MAX_HINTS];

	platform->mouse_get_position(&scr, &mx, &my);
	hist_add(mx, my);

	nr_hints = generate_fullscreen_hints(scr, hints);

	rc = hint_selection(scr, hints, nr_hints);
	if (rc)
		return rc;

	if (second_pass)
		return sift();

	return 0;
}

int history_hint_mode()
{
	struct hint hints[MAX_HINTS];
	struct histfile_ent *ents;
	screen_t scr;
	int w, h;
	int sw, sh;
	size_t n, i;

	platform->mouse_get_position(&scr, NULL, NULL);
	platform->screen_get_dimensions(scr, &sw, &sh);

	n = histfile_read(&ents);

	get_hint_size(scr, &w, &h);

	for (i = 0; i < n; i++) {
		hints[i].w = w;
		hints[i].h = h;
		hints[i].tw = w;
		hints[i].th = h;

		hints[i].x = ents[i].x - w/2;
		hints[i].y = ents[i].y - h/2;

		hints[i].label[0] = 'a'+i;
		hints[i].label[1] = 0;
	}

	return hint_selection(scr, hints, n);
}
