/* See LICENSE file for copyright and license details. */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <string.h>

#include "session.h"
#include "util.h"

/* Parse one .desktop file into s; returns 1 if it describes a session. */
static int
parse_desktop_file(const char *path, const char *filename, SessionType type,
	Session *s)
{
	FILE *f = fopen(path, "r");
	char line[1024];
	int in_entry = 0, hidden = 0;
	size_t fn_len = strlen(filename);

	if (!f)
		return 0;
	memset(s, 0, sizeof *s);
	s->type = type;
	if (fn_len > 8 && strcmp(filename + fn_len - 8, ".desktop") == 0) {
		copy_trunc(s->id, sizeof s->id, filename);
		if (fn_len - 8 < sizeof s->id)
			s->id[fn_len - 8] = '\0';
	} else {
		copy_trunc(s->id, sizeof s->id, filename);
	}

	while (fgets(line, sizeof line, f)) {
		strip_newline(line);
		if (line[0] == '[') {
			if (strcmp(line, "[Desktop Entry]") == 0)
				in_entry = 1;
			else if (in_entry)
				break;
			continue;
		}
		if (!in_entry || line[0] == '#' || !line[0])
			continue;
		if (strncmp(line, "Name=", 5) == 0 && !s->name[0])
			copy_trunc(s->name, sizeof s->name, line + 5);
		else if (strncmp(line, "Exec=", 5) == 0 && !s->exec_raw[0]) {
			if (strlen(line + 5) >= sizeof s->exec_raw) {
				fclose(f);
				return 0;
			}
			copy_trunc(s->exec_raw, sizeof s->exec_raw, line + 5);
		} else if ((strncmp(line, "Hidden=true", 11) == 0) ||
		         (strncmp(line, "NoDisplay=true", 14) == 0))
			hidden = 1;
	}
	fclose(f);

	return !hidden && s->name[0] && s->exec_raw[0];
}

int
session_scan(Session *list, int n, int max, const char *dir, SessionType type)
{
	DIR *d = opendir(dir);
	struct dirent *de;

	if (!d)
		return n;
	while ((de = readdir(d)) != NULL && n < max) {
		size_t len = strlen(de->d_name);
		char path[512];

		if (len <= 8 || strcmp(de->d_name + len - 8, ".desktop") != 0)
			continue;
		snprintf(path, sizeof path, "%.255s/%.250s", dir, de->d_name);
		if (parse_desktop_file(path, de->d_name, type, &list[n]))
			n++;
	}
	closedir(d);
	return n;
}

static int
split_exec(const char *raw, char args[][256], int max_args)
{
	const char *p = raw;
	int n = 0;

	while (*p) {
		char tok[256];
		size_t t = 0;

		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p)
			break;
		while (*p && !isspace((unsigned char)*p)) {
			if (*p == '"' || *p == '\'') {
				char q = *p++;
				while (*p && *p != q) {
					if (*p == '\\' && q == '"' && p[1])
						p++;
					if (t + 1 >= sizeof tok)
						return -1;
					tok[t++] = *p;
					p++;
				}
				if (*p == q)
					p++;
			} else if (*p == '\\' && p[1]) {
				p++;
				if (t + 1 >= sizeof tok)
					return -1;
				tok[t++] = *p;
				p++;
			} else {
				if (t + 1 >= sizeof tok)
					return -1;
				tok[t++] = *p;
				p++;
			}
		}
		tok[t] = '\0';
		/* strip desktop entry field codes */
		if (tok[0] == '%' && tok[1] && !tok[2] && strchr("fFuUickdDnNvm", tok[1]))
			continue;
		if (strcmp(tok, "%%") == 0)
			snprintf(tok, sizeof tok, "%%");
		if (n == max_args)
			return -1;
		snprintf(args[n++], 256, "%s", tok);
	}
	return n;
}

int
session_command(const Session *sess, const char *custom, SessionCommand *cmd)
{
	int nargs, i, n = 0;

	memset(cmd, 0, sizeof *cmd);

	if (sess->type == SESS_CUSTOM) {
		cmd->argv[0] = "/bin/sh";
		cmd->argv[1] = "-c";
		cmd->argv[2] = custom;
		return 0;
	}

	nargs = split_exec(sess->exec_raw, cmd->args, MAX_ARGV);
	if (nargs <= 0)
		return -1;

	if (sess->type == SESS_X11) {
		cmd->argv[n++] = "/usr/local/bin/dwm-xinit";
	} else {
		const char *base = strrchr(cmd->args[0], '/');
		base = base ? base + 1 : cmd->args[0];
		if (strcmp(base, "gnome-session") == 0)
			cmd->argv[n++] = "dbus-run-session";
	}
	for (i = 0; i < nargs; i++)
		cmd->argv[n++] = cmd->args[i];

	snprintf(cmd->desktop_env, sizeof cmd->desktop_env, "XDG_SESSION_DESKTOP=%s", sess->id);
	cmd->env[0] = (sess->type == SESS_X11)
		? "XDG_SESSION_TYPE=x11" : "XDG_SESSION_TYPE=wayland";
	cmd->env[1] = cmd->desktop_env;
	return 0;
}
