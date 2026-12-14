/* See LICENSE file for copyright and license details. */
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#define BACKGROUNDS_SYS "/usr/local/share/dwm-greeter/backgrounds"
#define STATE_SYS       "/var/lib/greetd/dwm-greeter-state"
#define STATE_PREVIEW   "/tmp/dwm-greeter-state"
#define FONT_SPEC       "JetBrainsMono Nerd Font Mono:size=10"

#define MAX_SESSIONS 32
#define MAX_THEMES   32
#define MAX_USERS    32
#define MAX_ARGV     32

typedef enum { SESS_X11, SESS_WAYLAND, SESS_CUSTOM } SessionType;

typedef struct {
	char id[128];
	char name[128];
	char exec_raw[512];
	SessionType type;
} Session;

typedef struct {
	char name[128];
	char png[512];
	char bg[8];
	char fg[8];
	char border[8];
	char accent[8];
	char on_accent[8];
	char st_bg[8];
	char st_fg[8];
} Theme;

static Session sessions[MAX_SESSIONS];
static int nsessions;

static Theme themes[MAX_THEMES];
static int nthemes;

static char users[MAX_USERS][64];
static int nusers;

static Theme cur_theme = {
	.name = "default",
	.bg = "#192039",
	.fg = "#d8d5df",
	.border = "#393444",
	.accent = "#9badff",
	.on_accent = "#11182e",
	.st_bg = "#151b30",
	.st_fg = "#e4e0e9",
};

static char cur_user[64];
static char last_session_id[128];
static char last_theme_name[128];
static char custom_cmd[512];
static char status_msg[256];

static int preview_mode = 0;
static const char *backgrounds_override = NULL;
static pid_t bar_pid = -1;
static pid_t slstatus_pid = -1;

static void
copy_trunc(char *dst, size_t cap, const char *src)
{
	size_t n;

	if (!cap)
		return;
	n = strlen(src);
	if (n >= cap)
		n = cap - 1;
	memcpy(dst, src, n);
	dst[n] = '\0';
}

static void
strip_newline(char *s)
{
	size_t n = strlen(s);

	while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r'))
		s[--n] = '\0';
}

static const char *
pick_bin(const char *first, const char *second, const char *fallback)
{
	if (first && access(first, X_OK) == 0)
		return first;
	if (second && access(second, X_OK) == 0)
		return second;
	return fallback;
}

static void
stop_children(void)
{
	if (bar_pid > 0) {
		kill(bar_pid, SIGTERM);
		waitpid(bar_pid, NULL, 0);
		bar_pid = -1;
	}
	if (slstatus_pid > 0) {
		kill(slstatus_pid, SIGTERM);
		waitpid(slstatus_pid, NULL, 0);
		slstatus_pid = -1;
	}
}

static pid_t
spawn_bg(char *const argv[])
{
	pid_t pid = fork();

	if (pid < 0)
		return -1;
	if (pid == 0) {
		int devnull = open("/dev/null", O_RDWR);
		if (devnull >= 0) {
			dup2(devnull, STDIN_FILENO);
			dup2(devnull, STDOUT_FILENO);
			dup2(devnull, STDERR_FILENO);
			if (devnull > STDERR_FILENO)
				close(devnull);
		}
		execvp(argv[0], argv);
		_exit(127);
	}
	return pid;
}

static int
run_wait(char *const argv[])
{
	pid_t pid = spawn_bg(argv);
	int status = 0;

	if (pid < 0)
		return -1;
	if (waitpid(pid, &status, 0) < 0)
		return -1;
	return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void
set_bar_msg(const char *msg)
{
	if (preview_mode || !getenv("DISPLAY"))
		return;
	if (msg && msg[0]) {
		char *argv[] = {
			"xprop", "-root", "-f", "_DWM_GREETER_MSG", "8u",
			"-set", "_DWM_GREETER_MSG", (char *)msg, NULL
		};
		run_wait(argv);
	} else {
		char *argv[] = { "xprop", "-root", "-remove", "_DWM_GREETER_MSG", NULL };
		run_wait(argv);
	}
}

static void
start_bar(void)
{
	const char *bar_bin = pick_bin("/usr/local/bin/dwm-greeter-bar",
		"./dwm-greeter-bar", "dwm-greeter-bar");
	char *argv[] = { (char *)bar_bin, NULL };

	if (!getenv("DISPLAY"))
		return;
	if (bar_pid > 0) {
		kill(bar_pid, SIGTERM);
		waitpid(bar_pid, NULL, 0);
	}
	bar_pid = spawn_bg(argv);
}

static int
is_hex_color(const char *s)
{
	return s && s[0] == '#' && strlen(s) == 7 &&
		strspn(s + 1, "0123456789abcdefABCDEF") == 6;
}

static void
parse_theme_tokens(const char *line, Theme *t)
{
	const char *p = line;

	while (*p) {
		char key[32], val[32];
		size_t klen = 0, vlen = 0;

		while (*p && isspace((unsigned char)*p))
			p++;
		if (!*p || *p == '#')
			break;
		while (*p && *p != '=' && !isspace((unsigned char)*p) && klen + 1 < sizeof key)
			key[klen++] = *p++;
		key[klen] = '\0';
		if (*p != '=') {
			while (*p && !isspace((unsigned char)*p))
				p++;
			continue;
		}
		p++;
		if (*p == '\'' || *p == '"') {
			char q = *p++;
			while (*p && *p != q && vlen + 1 < sizeof val)
				val[vlen++] = *p++;
			if (*p == q)
				p++;
		} else {
			while (*p && !isspace((unsigned char)*p) && vlen + 1 < sizeof val)
				val[vlen++] = *p++;
		}
		val[vlen] = '\0';
		if (!is_hex_color(val))
			continue;
		if (strcmp(key, "DWM_BG") == 0)
			copy_trunc(t->bg, sizeof t->bg, val);
		else if (strcmp(key, "DWM_FG") == 0)
			copy_trunc(t->fg, sizeof t->fg, val);
		else if (strcmp(key, "DWM_BORDER") == 0)
			copy_trunc(t->border, sizeof t->border, val);
		else if (strcmp(key, "DWM_ACCENT") == 0)
			copy_trunc(t->accent, sizeof t->accent, val);
		else if (strcmp(key, "DWM_ON_ACCENT") == 0)
			copy_trunc(t->on_accent, sizeof t->on_accent, val);
		else if (strcmp(key, "DWM_ST_BG") == 0)
			copy_trunc(t->st_bg, sizeof t->st_bg, val);
		else if (strcmp(key, "DWM_ST_FG") == 0)
			copy_trunc(t->st_fg, sizeof t->st_fg, val);
	}
}

static void
load_theme_file(const char *path, Theme *t)
{
	FILE *f = fopen(path, "r");
	char buf[512];

	if (!f)
		return;
	while (fgets(buf, sizeof buf, f))
		parse_theme_tokens(buf, t);
	fclose(f);
}

static void
scan_themes(const char *dir)
{
	DIR *d;
	struct dirent *de;

	if (!dir || !(d = opendir(dir)))
		return;
	while ((de = readdir(d)) != NULL && nthemes < MAX_THEMES) {
		size_t len = strlen(de->d_name);
		char tpath[512], ppath[512];
		Theme t;

		if (len <= 6 || strcmp(de->d_name + len - 6, ".theme") != 0)
			continue;
		t = cur_theme;
		copy_trunc(t.name, sizeof t.name, de->d_name);
		if (len > 6)
			t.name[len - 6 < sizeof t.name ? len - 6 : sizeof t.name - 1] = '\0';
		snprintf(tpath, sizeof tpath, "%.255s/%.250s", dir, de->d_name);
		snprintf(ppath, sizeof ppath, "%.255s/%.250s.png", dir, t.name);
		if (access(tpath, R_OK) != 0 || access(ppath, R_OK) != 0)
			continue;
		snprintf(t.png, sizeof t.png, "%s", ppath);
		load_theme_file(tpath, &t);
		themes[nthemes++] = t;
	}
	closedir(d);
}

static void
apply_theme(const Theme *t)
{
	char pal[128];

	cur_theme = *t;
	setenv("DWM_BG", cur_theme.bg, 1);
	setenv("DWM_FG", cur_theme.fg, 1);
	setenv("DWM_BORDER", cur_theme.border, 1);
	setenv("DWM_ACCENT", cur_theme.accent, 1);
	setenv("DWM_ON_ACCENT", cur_theme.on_accent, 1);
	setenv("DWM_ST_BG", cur_theme.st_bg, 1);
	setenv("DWM_ST_FG", cur_theme.st_fg, 1);

	if (preview_mode) {
		start_bar();
		return;
	}

	if (cur_theme.png[0]) {
		char *feh_argv[] = { "feh", "--no-fehbg", "--bg-fill", cur_theme.png, NULL };
		run_wait(feh_argv);
	}
	snprintf(pal, sizeof pal, "%s %s %s %s %s %s %s",
		cur_theme.bg, cur_theme.fg, cur_theme.border, cur_theme.accent,
		cur_theme.on_accent, cur_theme.st_bg, cur_theme.st_fg);
	if (getenv("DISPLAY")) {
		char *xprop_argv[] = {
			"xprop", "-root", "-f", "_DWM_PALETTE", "8u",
			"-set", "_DWM_PALETTE", pal, NULL
		};
		run_wait(xprop_argv);
	}
}

static int
run_dmenu(const char *prompt, const char *items, int lines, int password_mode,
          char *out, size_t cap)
{
	const char *dmenu_bin = pick_bin("/usr/local/bin/dmenu", "/usr/bin/dmenu", "dmenu");
	char lbuf[16];
	const char *argv[20];
	int i = 0, in_pipe[2], out_pipe[2], status = 0;
	pid_t pid;
	ssize_t n;
	size_t total = 0;

	out[0] = '\0';
	argv[i++] = dmenu_bin;
	argv[i++] = "-b";
	argv[i++] = "-fn";
	argv[i++] = FONT_SPEC;
	argv[i++] = "-nb";
	argv[i++] = cur_theme.bg;
	argv[i++] = "-nf";
	argv[i++] = password_mode ? cur_theme.bg : cur_theme.fg;
	argv[i++] = "-sb";
	argv[i++] = cur_theme.accent;
	argv[i++] = "-sf";
	argv[i++] = cur_theme.on_accent;
	if (lines > 0) {
		snprintf(lbuf, sizeof lbuf, "%d", lines);
		argv[i++] = "-l";
		argv[i++] = lbuf;
	}
	if (prompt && prompt[0]) {
		argv[i++] = "-p";
		argv[i++] = prompt;
	}
	argv[i] = NULL;

	if (pipe(in_pipe) != 0)
		return -1;
	if (pipe(out_pipe) != 0) {
		close(in_pipe[0]);
		close(in_pipe[1]);
		return -1;
	}

	pid = fork();
	if (pid < 0) {
		close(in_pipe[0]);
		close(in_pipe[1]);
		close(out_pipe[0]);
		close(out_pipe[1]);
		return -1;
	}
	if (pid == 0) {
		dup2(in_pipe[0], STDIN_FILENO);
		dup2(out_pipe[1], STDOUT_FILENO);
		close(in_pipe[0]);
		close(in_pipe[1]);
		close(out_pipe[0]);
		close(out_pipe[1]);
		execvp(argv[0], (char *const *)argv);
		_exit(127);
	}

	close(in_pipe[0]);
	close(out_pipe[1]);

	if (items && items[0]) {
		size_t rem = strlen(items);
		const char *p = items;
		while (rem > 0) {
			ssize_t w = write(in_pipe[1], p, rem);
			if (w <= 0)
				break;
			p += w;
			rem -= (size_t)w;
		}
	}
	close(in_pipe[1]);

	while (total + 1 < cap) {
		n = read(out_pipe[0], out + total, cap - 1 - total);
		if (n <= 0)
			break;
		total += (size_t)n;
	}
	close(out_pipe[0]);
	out[total] = '\0';
	strip_newline(out);

	if (waitpid(pid, &status, 0) < 0)
		return -1;
	if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		explicit_bzero(out, cap);
		return -1;
	}
	return 0;
}

static void
parse_desktop_file(const char *path, const char *filename, SessionType type)
{
	FILE *f = fopen(path, "r");
	char line[1024];
	int in_entry = 0, hidden = 0;
	Session s;
	size_t fn_len = strlen(filename);

	if (!f)
		return;
	memset(&s, 0, sizeof s);
	s.type = type;
	if (fn_len > 8 && strcmp(filename + fn_len - 8, ".desktop") == 0) {
		copy_trunc(s.id, sizeof s.id, filename);
		if (fn_len - 8 < sizeof s.id)
			s.id[fn_len - 8] = '\0';
	} else {
		copy_trunc(s.id, sizeof s.id, filename);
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
		if (strncmp(line, "Name=", 5) == 0 && !s.name[0])
			copy_trunc(s.name, sizeof s.name, line + 5);
		else if (strncmp(line, "Exec=", 5) == 0 && !s.exec_raw[0])
			copy_trunc(s.exec_raw, sizeof s.exec_raw, line + 5);
		else if ((strncmp(line, "Hidden=true", 11) == 0) ||
		         (strncmp(line, "NoDisplay=true", 14) == 0))
			hidden = 1;
	}
	fclose(f);

	if (!hidden && s.name[0] && s.exec_raw[0] && nsessions < MAX_SESSIONS)
		sessions[nsessions++] = s;
}

static void
scan_sessions_dir(const char *dir, SessionType type)
{
	DIR *d = opendir(dir);
	struct dirent *de;

	if (!d)
		return;
	while ((de = readdir(d)) != NULL && nsessions < MAX_SESSIONS) {
		size_t len = strlen(de->d_name);
		char path[512];

		if (len <= 8 || strcmp(de->d_name + len - 8, ".desktop") != 0)
			continue;
		snprintf(path, sizeof path, "%.255s/%.250s", dir, de->d_name);
		parse_desktop_file(path, de->d_name, type);
	}
	closedir(d);
}

static void
scan_users(void)
{
	struct passwd *pw;

	setpwent();
	while ((pw = getpwent()) != NULL && nusers < MAX_USERS) {
		size_t slen;
		if (pw->pw_uid < 1000 || pw->pw_uid >= 65534)
			continue;
		if (!pw->pw_shell)
			continue;
		slen = strlen(pw->pw_shell);
		if ((slen >= 7 && strcmp(pw->pw_shell + slen - 7, "nologin") == 0) ||
		    (slen >= 5 && strcmp(pw->pw_shell + slen - 5, "false") == 0))
			continue;
		snprintf(users[nusers++], sizeof users[0], "%s", pw->pw_name);
	}
	endpwent();
	if (nusers > 0)
		snprintf(cur_user, sizeof cur_user, "%s", users[0]);
	else
		snprintf(cur_user, sizeof cur_user, "serhii");
}

static const char *
state_path(void)
{
	return preview_mode ? STATE_PREVIEW : STATE_SYS;
}

static void
load_state(void)
{
	FILE *f = fopen(state_path(), "r");
	char line[256];

	if (!f)
		return;
	while (fgets(line, sizeof line, f)) {
		strip_newline(line);
		if (strncmp(line, "user=", 5) == 0 && line[5])
			copy_trunc(cur_user, sizeof cur_user, line + 5);
		else if (strncmp(line, "session=", 8) == 0 && line[8])
			copy_trunc(last_session_id, sizeof last_session_id, line + 8);
		else if (strncmp(line, "theme=", 6) == 0 && line[6])
			copy_trunc(last_theme_name, sizeof last_theme_name, line + 6);
	}
	fclose(f);
}

static void
save_state(const char *session_id)
{
	FILE *f = fopen(state_path(), "w");

	if (!f)
		return;
	fprintf(f, "user=%s\nsession=%s\ntheme=%s\n",
		cur_user, session_id ? session_id : last_session_id, cur_theme.name);
	fclose(f);
}

static int
split_exec(const char *raw, char args[][256], int max_args)
{
	const char *p = raw;
	int n = 0;

	while (*p && n < max_args) {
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
					if (t + 1 < sizeof tok)
						tok[t++] = *p;
					p++;
				}
				if (*p == q)
					p++;
			} else if (*p == '\\' && p[1]) {
				p++;
				if (t + 1 < sizeof tok)
					tok[t++] = *p;
				p++;
			} else {
				if (t + 1 < sizeof tok)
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
		snprintf(args[n++], 256, "%s", tok);
	}
	return n;
}

static int
json_append_str(char *dst, size_t cap, size_t *pos, const char *s)
{
	const unsigned char *p = (const unsigned char *)s;

	if (*pos + 2 >= cap)
		return -1;
	dst[(*pos)++] = '"';
	while (*p) {
		if (*p == '"' || *p == '\\') {
			if (*pos + 2 >= cap)
				return -1;
			dst[(*pos)++] = '\\';
			dst[(*pos)++] = (char)*p;
		} else if (*p == '\n') {
			if (*pos + 2 >= cap)
				return -1;
			dst[(*pos)++] = '\\';
			dst[(*pos)++] = 'n';
		} else if (*p == '\r') {
			if (*pos + 2 >= cap)
				return -1;
			dst[(*pos)++] = '\\';
			dst[(*pos)++] = 'r';
		} else if (*p == '\t') {
			if (*pos + 2 >= cap)
				return -1;
			dst[(*pos)++] = '\\';
			dst[(*pos)++] = 't';
		} else if (*p < 0x20) {
			if (*pos + 6 >= cap)
				return -1;
			*pos += (size_t)snprintf(dst + *pos, cap - *pos, "\\u%04x", *p);
		} else {
			if (*pos + 1 >= cap)
				return -1;
			dst[(*pos)++] = (char)*p;
		}
		p++;
	}
	if (*pos + 1 >= cap)
		return -1;
	dst[(*pos)++] = '"';
	dst[*pos] = '\0';
	return 0;
}

static int
json_append_raw(char *dst, size_t cap, size_t *pos, const char *s)
{
	size_t n = strlen(s);

	if (*pos + n >= cap)
		return -1;
	memcpy(dst + *pos, s, n);
	*pos += n;
	dst[*pos] = '\0';
	return 0;
}

static int
json_read_string(const char **pp, char *out, size_t cap)
{
	const char *p = *pp;
	size_t o = 0;

	if (*p != '"')
		return -1;
	p++;
	while (*p && *p != '"') {
		unsigned char ch = (unsigned char)*p++;
		if (ch == '\\' && *p) {
			char esc = *p++;
			switch (esc) {
			case '"':  ch = '"'; break;
			case '\\': ch = '\\'; break;
			case '/':  ch = '/'; break;
			case 'n':  ch = '\n'; break;
			case 'r':  ch = '\r'; break;
			case 't':  ch = '\t'; break;
			default:   ch = (unsigned char)esc; break;
			}
		}
		if (out && o + 1 < cap)
			out[o++] = (char)ch;
	}
	if (*p != '"')
		return -1;
	if (out && cap > 0)
		out[o] = '\0';
	*pp = p + 1;
	return 0;
}

static int
json_get_str(const char *json, const char *key, char *out, size_t cap)
{
	const char *p = json;
	char kbuf[128];

	if (out && cap > 0)
		out[0] = '\0';
	while (*p) {
		if (*p != '"') {
			p++;
			continue;
		}
		if (json_read_string(&p, kbuf, sizeof kbuf) != 0)
			return -1;
		while (*p && isspace((unsigned char)*p))
			p++;
		if (*p == ':') {
			p++;
			while (*p && isspace((unsigned char)*p))
				p++;
			if (strcmp(kbuf, key) == 0 && *p == '"')
				return json_read_string(&p, out, cap);
		}
	}
	return -1;
}

static int
write_full(int fd, const void *buf, size_t len)
{
	const unsigned char *p = buf;
	size_t off = 0;

	while (off < len) {
		ssize_t w = write(fd, p + off, len - off);
		if (w < 0) {
			if (errno == EINTR)
				continue;
			return -1;
		}
		off += (size_t)w;
	}
	return 0;
}

static int
read_full(int fd, void *buf, size_t len)
{
	unsigned char *p = buf;
	size_t off = 0;

	while (off < len) {
		ssize_t r = read(fd, p + off, len - off);
		if (r <= 0) {
			if (r < 0 && errno == EINTR)
				continue;
			return -1;
		}
		off += (size_t)r;
	}
	return 0;
}

static int
greetd_connect(void)
{
	const char *sock_path = getenv("GREETD_SOCK");
	struct sockaddr_un sa;
	int fd;

	if (!sock_path || strlen(sock_path) >= sizeof sa.sun_path)
		return -1;
	if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0)
		return -1;
	memset(&sa, 0, sizeof sa);
	sa.sun_family = AF_UNIX;
	snprintf(sa.sun_path, sizeof sa.sun_path, "%s", sock_path);
	if (connect(fd, (struct sockaddr *)&sa, sizeof sa) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

static int
greetd_rpc(int fd, const char *req, char *resp, size_t cap)
{
	uint32_t len = (uint32_t)strlen(req);
	uint32_t rlen = 0;

	if (write_full(fd, &len, sizeof len) < 0 || write_full(fd, req, len) < 0)
		return -1;
	if (read_full(fd, &rlen, sizeof rlen) < 0 || rlen == 0 || rlen >= cap)
		return -1;
	if (read_full(fd, resp, rlen) < 0)
		return -1;
	resp[rlen] = '\0';
	return 0;
}

static void
greetd_cancel(int fd)
{
	char resp[4096];

	greetd_rpc(fd, "{\"type\":\"cancel_session\"}", resp, sizeof resp);
}

static int
build_start_payload(const Session *sess, const char *custom, char *out, size_t cap)
{
	char args[MAX_ARGV][256];
	int nargs = 0, i;
	size_t pos = 0;

	if (json_append_raw(out, cap, &pos, "{\"type\":\"start_session\",\"cmd\":[") < 0)
		return -1;

	if (sess->type == SESS_CUSTOM) {
		const char *c_argv[3] = { "/bin/sh", "-c", custom };
		for (i = 0; i < 3; i++) {
			if (i > 0 && json_append_raw(out, cap, &pos, ",") < 0)
				return -1;
			if (json_append_str(out, cap, &pos, c_argv[i]) < 0)
				return -1;
		}
		if (json_append_raw(out, cap, &pos, "],\"env\":[]}") < 0)
			return -1;
		return 0;
	}

	nargs = split_exec(sess->exec_raw, args, MAX_ARGV);
	if (nargs <= 0)
		return -1;

	if (sess->type == SESS_X11) {
		if (json_append_str(out, cap, &pos, "/usr/bin/sh") < 0 ||
		    json_append_raw(out, cap, &pos, ",") < 0 ||
		    json_append_str(out, cap, &pos, "/usr/bin/startx") < 0 ||
		    json_append_raw(out, cap, &pos, ",") < 0 ||
		    json_append_str(out, cap, &pos, "/usr/bin/env") < 0)
			return -1;
		for (i = 0; i < nargs; i++) {
			if (json_append_raw(out, cap, &pos, ",") < 0 ||
			    json_append_str(out, cap, &pos, args[i]) < 0)
				return -1;
		}
	} else {
		int first = 1;
		const char *base = strrchr(args[0], '/');
		base = base ? base + 1 : args[0];
		if (strcmp(base, "gnome-session") == 0) {
			if (json_append_str(out, cap, &pos, "dbus-run-session") < 0)
				return -1;
			first = 0;
		}
		for (i = 0; i < nargs; i++) {
			if (!first && json_append_raw(out, cap, &pos, ",") < 0)
				return -1;
			if (json_append_str(out, cap, &pos, args[i]) < 0)
				return -1;
			first = 0;
		}
	}

	{
		char desktop_env[160];
		const char *type_env = (sess->type == SESS_X11)
			? "XDG_SESSION_TYPE=x11" : "XDG_SESSION_TYPE=wayland";
		snprintf(desktop_env, sizeof desktop_env, "XDG_SESSION_DESKTOP=%s", sess->id);
		if (json_append_raw(out, cap, &pos, "],\"env\":[") < 0 ||
		    json_append_str(out, cap, &pos, type_env) < 0 ||
		    json_append_raw(out, cap, &pos, ",") < 0 ||
		    json_append_str(out, cap, &pos, desktop_env) < 0 ||
		    json_append_raw(out, cap, &pos, "]}") < 0)
			return -1;
	}
	return 0;
}

static int
authenticate_and_start(const Session *sess, const char *custom)
{
	char req[4096], resp[4096], rtype[64], mtype[64], msg[256], desc[256];
	char pass[256], prompt[160];
	size_t pos;
	int fd, used_initial = 0;

	snprintf(prompt, sizeof prompt, "Password (%s):", cur_user);
	if (run_dmenu(prompt, NULL, 0, 1, pass, sizeof pass) != 0)
		return 0; /* cancelled back to menu */

	if (preview_mode) {
		if (build_start_payload(sess, custom, req, sizeof req) == 0) {
			printf("%s\n", req);
			fflush(stdout);
		}
		explicit_bzero(pass, sizeof pass);
		return 1;
	}

	if ((fd = greetd_connect()) < 0) {
		snprintf(status_msg, sizeof status_msg, "greetd socket unavailable");
		set_bar_msg(status_msg);
		explicit_bzero(pass, sizeof pass);
		return -1;
	}

	pos = 0;
	json_append_raw(req, sizeof req, &pos, "{\"type\":\"create_session\",\"username\":");
	json_append_str(req, sizeof req, &pos, cur_user);
	json_append_raw(req, sizeof req, &pos, "}");

	if (greetd_rpc(fd, req, resp, sizeof resp) < 0) {
		snprintf(status_msg, sizeof status_msg, "greetd IPC error");
		set_bar_msg(status_msg);
		close(fd);
		explicit_bzero(pass, sizeof pass);
		return -1;
	}

	for (;;) {
		if (json_get_str(resp, "type", rtype, sizeof rtype) != 0) {
			snprintf(status_msg, sizeof status_msg, "invalid greetd reply");
			greetd_cancel(fd);
			close(fd);
			explicit_bzero(pass, sizeof pass);
			return -1;
		}
		if (strcmp(rtype, "success") == 0)
			break;
		if (strcmp(rtype, "error") == 0) {
			if (json_get_str(resp, "description", desc, sizeof desc) == 0 && desc[0])
				snprintf(status_msg, sizeof status_msg, "Auth failed: %.240s", desc);
			else
				snprintf(status_msg, sizeof status_msg, "Auth failed");
			set_bar_msg(status_msg);
			greetd_cancel(fd);
			close(fd);
			explicit_bzero(pass, sizeof pass);
			return -1;
		}
		if (strcmp(rtype, "auth_message") != 0) {
			snprintf(status_msg, sizeof status_msg, "unknown greetd state");
			greetd_cancel(fd);
			close(fd);
			explicit_bzero(pass, sizeof pass);
			return -1;
		}

		mtype[0] = '\0';
		msg[0] = '\0';
		json_get_str(resp, "auth_message_type", mtype, sizeof mtype);
		json_get_str(resp, "auth_message", msg, sizeof msg);

		pos = 0;
		if (strcmp(mtype, "secret") == 0) {
			if (used_initial) {
				if (run_dmenu(msg[0] ? msg : prompt, NULL, 0, 1, pass, sizeof pass) != 0) {
					greetd_cancel(fd);
					close(fd);
					explicit_bzero(pass, sizeof pass);
					return 0;
				}
			}
			used_initial = 1;
			json_append_raw(req, sizeof req, &pos,
				"{\"type\":\"post_auth_message_response\",\"response\":");
			json_append_str(req, sizeof req, &pos, pass);
			json_append_raw(req, sizeof req, &pos, "}");
			explicit_bzero(pass, sizeof pass);
		} else if (strcmp(mtype, "visible") == 0) {
			char ans[256];
			if (run_dmenu(msg[0] ? msg : "Input:", NULL, 0, 0, ans, sizeof ans) != 0) {
				greetd_cancel(fd);
				close(fd);
				explicit_bzero(pass, sizeof pass);
				return 0;
			}
			json_append_raw(req, sizeof req, &pos,
				"{\"type\":\"post_auth_message_response\",\"response\":");
			json_append_str(req, sizeof req, &pos, ans);
			json_append_raw(req, sizeof req, &pos, "}");
			explicit_bzero(ans, sizeof ans);
		} else {
			if (msg[0]) {
				snprintf(status_msg, sizeof status_msg, "%s", msg);
				set_bar_msg(status_msg);
			}
			snprintf(req, sizeof req, "{\"type\":\"post_auth_message_response\"}");
		}

		if (greetd_rpc(fd, req, resp, sizeof resp) < 0) {
			snprintf(status_msg, sizeof status_msg, "greetd IPC error");
			set_bar_msg(status_msg);
			close(fd);
			explicit_bzero(pass, sizeof pass);
			return -1;
		}
		explicit_bzero(req, sizeof req);
	}

	explicit_bzero(pass, sizeof pass);
	if (build_start_payload(sess, custom, req, sizeof req) < 0 ||
	    greetd_rpc(fd, req, resp, sizeof resp) < 0) {
		snprintf(status_msg, sizeof status_msg, "failed to start session");
		set_bar_msg(status_msg);
		greetd_cancel(fd);
		close(fd);
		return -1;
	}
	if (json_get_str(resp, "type", rtype, sizeof rtype) != 0 ||
	    strcmp(rtype, "success") != 0) {
		if (json_get_str(resp, "description", desc, sizeof desc) == 0 && desc[0])
			snprintf(status_msg, sizeof status_msg, "Start failed: %.239s", desc);
		else
			snprintf(status_msg, sizeof status_msg, "Start failed");
		set_bar_msg(status_msg);
		close(fd);
		return -1;
	}

	close(fd);
	if (sess->type != SESS_CUSTOM)
		save_state(sess->id);
	return 1;
}

static void
pick_user(void)
{
	char items[2048], sel[64];
	size_t pos = 0;
	int i;

	items[0] = '\0';
	for (i = 0; i < nusers; i++)
		pos += (size_t)snprintf(items + pos, sizeof items - pos, "%s\n", users[i]);
	if (run_dmenu("User:", items, nusers > 8 ? 8 : nusers, 0, sel, sizeof sel) == 0 && sel[0]) {
		snprintf(cur_user, sizeof cur_user, "%s", sel);
		status_msg[0] = '\0';
		set_bar_msg("");
	}
}

static void
pick_theme(void)
{
	char items[2048], sel[128];
	size_t pos = 0;
	int i;

	if (nthemes == 0)
		return;
	items[0] = '\0';
	for (i = 0; i < nthemes; i++)
		pos += (size_t)snprintf(items + pos, sizeof items - pos, "%s\n", themes[i].name);
	if (run_dmenu("Theme:", items, nthemes > 8 ? 8 : nthemes, 0, sel, sizeof sel) == 0 && sel[0]) {
		for (i = 0; i < nthemes; i++) {
			if (strcmp(themes[i].name, sel) == 0) {
				apply_theme(&themes[i]);
				break;
			}
		}
	}
}

static const Session *
find_session_by_label(const char *sel)
{
	char label[160];
	int i;

	for (i = 0; i < nsessions; i++) {
		snprintf(label, sizeof label, "[%s] %s",
			sessions[i].type == SESS_X11 ? "X11" : "Wayland", sessions[i].name);
		if (strcmp(label, sel) == 0)
			return &sessions[i];
	}
	return NULL;
}

static int
build_main_menu(char *items, size_t cap)
{
	size_t pos = 0;
	int i, lines = 0;

	items[0] = '\0';
	for (i = 0; i < nsessions; i++) {
		if (last_session_id[0] && strcmp(sessions[i].id, last_session_id) == 0) {
			pos += (size_t)snprintf(items + pos, cap - pos, "[%s] %s\n",
				sessions[i].type == SESS_X11 ? "X11" : "Wayland", sessions[i].name);
			lines++;
		}
	}
	for (i = 0; i < nsessions; i++) {
		if (last_session_id[0] && strcmp(sessions[i].id, last_session_id) == 0)
			continue;
		pos += (size_t)snprintf(items + pos, cap - pos, "[%s] %s\n",
			sessions[i].type == SESS_X11 ? "X11" : "Wayland", sessions[i].name);
		lines++;
	}
	pos += (size_t)snprintf(items + pos, cap - pos, "Custom command...\n");
	pos += (size_t)snprintf(items + pos, cap - pos, "User: %s\n", cur_user);
	if (nthemes > 0) {
		pos += (size_t)snprintf(items + pos, cap - pos, "Theme: %s\n", cur_theme.name);
		lines++;
	}
	pos += (size_t)snprintf(items + pos, cap - pos, "Reboot\nPoweroff\n");
	lines += 4;
	return lines > 8 ? 8 : lines;
}

int
main(int argc, char **argv)
{
	int i;
	const char *bg_dir = BACKGROUNDS_SYS;

	for (i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--preview") == 0)
			preview_mode = 1;
		else if (strcmp(argv[i], "--backgrounds") == 0 && i + 1 < argc)
			backgrounds_override = argv[++i];
	}

	if (backgrounds_override) {
		bg_dir = backgrounds_override;
	} else if (preview_mode || access(BACKGROUNDS_SYS, R_OK | X_OK) != 0) {
		static char home_bg[512];
		const char *home = getenv("HOME");
		if (home) {
			snprintf(home_bg, sizeof home_bg, "%s/.local/share/backgrounds", home);
			if (access(home_bg, R_OK | X_OK) == 0)
				bg_dir = home_bg;
		}
	}

	scan_users();
	scan_sessions_dir("/usr/share/xsessions", SESS_X11);
	scan_sessions_dir("/usr/share/wayland-sessions", SESS_WAYLAND);
	scan_themes(bg_dir);
	load_state();

	if (nthemes > 0) {
		int idx = 0;
		for (i = 0; i < nthemes; i++) {
			if (last_theme_name[0] && strcmp(themes[i].name, last_theme_name) == 0) {
				idx = i;
				break;
			}
		}
		apply_theme(&themes[idx]);
	}

	if (!preview_mode) {
		char *xkb[] = { "setxkbmap", "-layout", "us,ua", "-option", "grp:win_space_toggle", NULL };
		const char *sl_bin = pick_bin("/usr/local/bin/slstatus", "/usr/bin/slstatus", "slstatus");
		char *sl[] = { (char *)sl_bin, NULL };
		run_wait(xkb);
		slstatus_pid = spawn_bg(sl);
		start_bar();
	} else {
		start_bar();
	}

	for (;;) {
		char items[4096], sel[512], prompt[300];
		int lines = build_main_menu(items, sizeof items);
		const Session *chosen;

		if (status_msg[0])
			copy_trunc(prompt, sizeof prompt, status_msg);
		else
			snprintf(prompt, sizeof prompt, "Login (%s):", cur_user);

		if (run_dmenu(prompt, items, lines, 0, sel, sizeof sel) != 0) {
			if (preview_mode)
				break;
			continue;
		}
		if (!sel[0])
			continue;

		status_msg[0] = '\0';
		set_bar_msg("");

		if (strcmp(sel, "Reboot") == 0) {
			if (preview_mode) {
				printf("[preview] systemctl reboot\n");
				break;
			}
			stop_children();
			{
				char *rb[] = { "systemctl", "reboot", NULL };
				run_wait(rb);
			}
		} else if (strcmp(sel, "Poweroff") == 0) {
			if (preview_mode) {
				printf("[preview] systemctl poweroff\n");
				break;
			}
			stop_children();
			{
				char *po[] = { "systemctl", "poweroff", NULL };
				run_wait(po);
			}
		} else if (strncmp(sel, "User: ", 6) == 0) {
			pick_user();
		} else if (strncmp(sel, "Theme: ", 7) == 0) {
			pick_theme();
		} else if (strcmp(sel, "Custom command...") == 0) {
			if (run_dmenu("Command:", NULL, 0, 0, custom_cmd, sizeof custom_cmd) == 0 &&
			    custom_cmd[0]) {
				Session cs;
				memset(&cs, 0, sizeof cs);
				cs.type = SESS_CUSTOM;
				snprintf(cs.id, sizeof cs.id, "custom");
				if (authenticate_and_start(&cs, custom_cmd) == 1)
					break;
			}
		} else if ((chosen = find_session_by_label(sel)) != NULL) {
			if (authenticate_and_start(chosen, NULL) == 1)
				break;
		}
	}

	stop_children();
	return 0;
}
