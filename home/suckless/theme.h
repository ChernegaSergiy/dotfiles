/* See LICENSE file for copyright and license details.
 *
 * theme.h - read the colors of the current wallpaper theme.
 *
 * The file ~/.local/share/backgrounds/NAME.theme is the only place where the
 * colors of a theme are written down. The name of the current theme is in
 * ~/.cache/dwm-wallpaper (see dwm-wallpaper). Programs in this directory
 * include this header and read that file themselves, so they need neither
 * environment variables nor a copy of the palette.
 *
 * Header-only, C99. Include it as "../theme.h".
 */
#ifndef THEME_H
#define THEME_H

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Defaults for missing or invalid colors. */
#define THEME_FALLBACK_BG        "#192039"
#define THEME_FALLBACK_FG        "#d8d5df"
#define THEME_FALLBACK_BORDER    "#393444"
#define THEME_FALLBACK_ACCENT    "#9badff"
#define THEME_FALLBACK_ON_ACCENT "#11182e"
#define THEME_FALLBACK_ST_BG     "#151b30"
#define THEME_FALLBACK_ST_FG     "#e4e0e9"

/* ANSI colors 0-15 followed by text, background and cursor. */
static inline void
theme_st_fallback(char pal[19][8])
{
	static const char defaults[19][8] = {
		"#151b30", "#f38ba8", "#a6e3a1", "#f9e2af",
		"#89b4fa", "#cba6f7", "#94e2d5", "#bac2de",
		"#737994", "#ffabc1", "#c0f5bb", "#ffedc5",
		"#aacbff", "#dfc2ff", "#b2f5eb", "#ffffff",
		THEME_FALLBACK_ST_FG, THEME_FALLBACK_ST_BG, THEME_FALLBACK_ACCENT,
	};
	memcpy(pal, defaults, sizeof defaults);
}

/* The colors that dwm, dmenu, dwm-calendar and the greeter share. */
enum { ThemeBg, ThemeFg, ThemeBorder, ThemeAccent, ThemeOnAccent,
       ThemeStBg, ThemeStFg, ThemeLast };

typedef struct {
	char c[ThemeLast][8]; /* "#rrggbb" */
} ThemeColors;

/* Called for every KEY='#rrggbb' pair of a theme file. */
typedef void (*ThemeFn)(const char *key, const char *val, void *arg);

static inline int
theme_ishex(const char *s)
{
	return s[0] == '#' && strlen(s) == 7
		&& strspn(s + 1, "0123456789abcdefABCDEF") == 6;
}

/* Write the path of the current theme file to path. Returns 0 on success
 * and -1 if there is no current theme or its name is not a plain name. */
static inline int
theme_current_path(char *path, size_t len)
{
	const char *home = getenv("HOME"), *cache = getenv("XDG_CACHE_HOME");
	char file[1024], name[128], *nl;
	FILE *f;
	size_t i;

	if (!home || !home[0])
		return -1;
	if (cache && cache[0])
		snprintf(file, sizeof file, "%s/dwm-wallpaper", cache);
	else
		snprintf(file, sizeof file, "%s/.cache/dwm-wallpaper", home);
	if (!(f = fopen(file, "r")))
		return -1;
	if (!fgets(name, sizeof name, f)) {
		fclose(f);
		return -1;
	}
	fclose(f);
	if ((nl = strchr(name, '\n')))
		*nl = '\0';
	if (!name[0])
		return -1;
	for (i = 0; name[i]; i++)
		if (!isalnum((unsigned char)name[i]) && name[i] != '-'
		&& name[i] != '_' && name[i] != '.')
			return -1;
	snprintf(path, len, "%s/.local/share/backgrounds/%s.theme", home, name);
	return 0;
}

static inline int
theme_issep(unsigned char c)
{
	return isspace(c) || c == ';';
}

/* Call fn for every KEY=VALUE pair of the theme file at path whose value is
 * a #rrggbb color. A theme file is a shell fragment, so values may be quoted
 * and several pairs may share a line. Returns 0 if the file was read and -1
 * on an open or read error. */
static inline int
theme_read(const char *path, ThemeFn fn, void *arg)
{
	char line[1024], key[32], val[16], *p;
	size_t klen, vlen;
	int failed;
	FILE *f;

	if (!(f = fopen(path, "r")))
		return -1;
	while (fgets(line, sizeof line, f)) {
		p = line;
		for (;;) {
			while (*p && theme_issep(*p))
				p++;
			if (!*p || *p == '#')
				break;
			klen = 0;
			while (*p && *p != '=' && !theme_issep(*p)) {
				if (klen + 1 < sizeof key)
					key[klen++] = *p;
				p++;
			}
			key[klen] = '\0';
			if (*p != '=') {
				while (*p && !theme_issep(*p))
					p++;
				continue;
			}
			p++;
			vlen = 0;
			if (*p == '\'' || *p == '"') {
				char q = *p++;

				for (; *p && *p != q; p++)
					if (vlen + 1 < sizeof val)
						val[vlen++] = *p;
				if (*p == q)
					p++;
			} else {
				for (; *p && !theme_issep(*p); p++)
					if (vlen + 1 < sizeof val)
						val[vlen++] = *p;
			}
			val[vlen] = '\0';
			if (theme_ishex(val))
				fn(key, val, arg);
		}
	}
	failed = ferror(f);
	fclose(f);
	return failed ? -1 : 0;
}

static inline void
theme_collect(const char *key, const char *val, void *arg)
{
	static const char *const keys[ThemeLast] = {
		"DWM_BG", "DWM_FG", "DWM_BORDER", "DWM_ACCENT", "DWM_ON_ACCENT",
		"DWM_ST_BG", "DWM_ST_FG",
	};
	ThemeColors *t = arg;
	int i;

	for (i = 0; i < ThemeLast; i++)
		if (!strcmp(key, keys[i]))
			snprintf(t->c[i], sizeof t->c[i], "%s", val);
}

/* Set every color of t to the fallback. */
static inline void
theme_fallback(ThemeColors *t)
{
	static const char *const fallback[ThemeLast] = {
		THEME_FALLBACK_BG, THEME_FALLBACK_FG, THEME_FALLBACK_BORDER,
		THEME_FALLBACK_ACCENT, THEME_FALLBACK_ON_ACCENT,
		THEME_FALLBACK_ST_BG, THEME_FALLBACK_ST_FG,
	};
	int i;

	for (i = 0; i < ThemeLast; i++)
		snprintf(t->c[i], sizeof t->c[i], "%s", fallback[i]);
}

/* Fill t with the colors of the theme file at path. A color the file does
 * not set keeps the fallback. Returns 0 if the file was read and -1 if not,
 * in which case t holds the fallback. */
static inline int
theme_colors_from(const char *path, ThemeColors *t)
{
	theme_fallback(t);
	if (theme_read(path, theme_collect, t) == 0)
		return 0;
	theme_fallback(t);
	return -1;
}

/* Fill t with the colors of the current theme, or the fallback. Returns 0 on
 * success and -1 if the fallback is in use. */
static inline int
theme_colors(ThemeColors *t)
{
	char path[1100];

	if (theme_current_path(path, sizeof path) < 0) {
		theme_fallback(t);
		return -1;
	}
	return theme_colors_from(path, t);
}

#endif /* THEME_H */
