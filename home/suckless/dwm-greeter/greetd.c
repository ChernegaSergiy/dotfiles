/* See LICENSE file for copyright and license details. */
#include <errno.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/uio.h>
#include <unistd.h>

#include "greetd.h"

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

/* value of a hex digit, or -1 */
static int
hexval(int c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

/* Read the four hex digits of a \uXXXX escape at *pp and store the UTF-8
 * encoding of the code point at *o; surrogate pairs are combined and a lone
 * surrogate becomes U+FFFD. Returns -1 on a malformed escape. */
static int
json_read_unicode(const char **pp, char *out, size_t cap, size_t *o)
{
	const char *p = *pp;
	unsigned char u[4];
	unsigned cp = 0;
	int i, d, n = 0;

	for (i = 0; i < 4; i++) {
		if ((d = hexval(p[i])) < 0)
			return -1;
		cp = cp * 16 + (unsigned)d;
	}
	p += 4;
	if (cp >= 0xD800 && cp <= 0xDBFF && p[0] == '\\' && p[1] == 'u') {
		unsigned lo = 0;

		for (i = 0; i < 4; i++) {
			if ((d = hexval(p[2 + i])) < 0)
				break;
			lo = lo * 16 + (unsigned)d;
		}
		if (lo >= 0xDC00 && lo <= 0xDFFF) {
			cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
			p += 6;
		}
	}
	if (cp >= 0xD800 && cp <= 0xDFFF)
		cp = 0xFFFD;
	if (cp < 0x80) {
		u[n++] = cp;
	} else if (cp < 0x800) {
		u[n++] = 0xC0 | (cp >> 6);
		u[n++] = 0x80 | (cp & 0x3F);
	} else if (cp < 0x10000) {
		u[n++] = 0xE0 | (cp >> 12);
		u[n++] = 0x80 | ((cp >> 6) & 0x3F);
		u[n++] = 0x80 | (cp & 0x3F);
	} else {
		u[n++] = 0xF0 | (cp >> 18);
		u[n++] = 0x80 | ((cp >> 12) & 0x3F);
		u[n++] = 0x80 | ((cp >> 6) & 0x3F);
		u[n++] = 0x80 | (cp & 0x3F);
	}
	for (i = 0; i < n; i++)
		if (out && *o + 1 < cap)
			out[(*o)++] = u[i];
	*pp = p;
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
			case 'b':  ch = '\b'; break;
			case 'f':  ch = '\f'; break;
			case 'n':  ch = '\n'; break;
			case 'r':  ch = '\r'; break;
			case 't':  ch = '\t'; break;
			case 'u':
				if (json_read_unicode(&p, out, cap, &o) < 0)
					return -1;
				continue;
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
		ssize_t w = send(fd, p + off, len - off, MSG_NOSIGNAL);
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
greetd_connect(int flags)
{
	const char *sock_path = getenv("GREETD_SOCK");
	struct sockaddr_un sa;
	int fd;

	if (!sock_path || strlen(sock_path) >= sizeof sa.sun_path)
		return -1;
	if ((fd = socket(AF_UNIX, SOCK_STREAM | flags, 0)) < 0)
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
	char req[] = "{\"type\":\"cancel_session\"}";
	uint32_t len = sizeof req - 1;
	struct iovec frame[] = {{&len, sizeof len}, {req, len}};
	struct msghdr msg = {.msg_iov = frame, .msg_iovlen = 2};
	struct pollfd reply = {.fd = fd, .events = POLLIN};

	/* Best effort. The caller closes fd even if the frame is incomplete. */
	if (sendmsg(fd, &msg, MSG_DONTWAIT | MSG_NOSIGNAL) ==
	    (ssize_t)(sizeof len + len)) {
		/* Once greetd starts replying it has processed the cancellation. */
		(void)poll(&reply, 1, 250);
	}
}

/* A failed RPC can leave a partial frame on the original stream. */
static void
greetd_cancel_after_ipc_error(int fd)
{
	int cleanup_fd;

	shutdown(fd, SHUT_RDWR);
	cleanup_fd = greetd_connect(SOCK_NONBLOCK);
	if (cleanup_fd >= 0) {
		greetd_cancel(cleanup_fd);
		close(cleanup_fd);
	}
}

int
greetd_start_request(const char *const *argv, const char *const *env,
	char *out, size_t cap)
{
	size_t pos = 0;
	int i;

	if (!argv || !argv[0])
		return -1;
	if (json_append_raw(out, cap, &pos, "{\"type\":\"start_session\",\"cmd\":[") < 0)
		return -1;
	for (i = 0; argv[i]; i++) {
		if (i > 0 && json_append_raw(out, cap, &pos, ",") < 0)
			return -1;
		if (json_append_str(out, cap, &pos, argv[i]) < 0)
			return -1;
	}
	if (json_append_raw(out, cap, &pos, "],\"env\":[") < 0)
		return -1;
	for (i = 0; env && env[i]; i++) {
		if (i > 0 && json_append_raw(out, cap, &pos, ",") < 0)
			return -1;
		if (json_append_str(out, cap, &pos, env[i]) < 0)
			return -1;
	}
	return json_append_raw(out, cap, &pos, "]}");
}

/* Answer authentication prompts until greetd accepts or refuses the user. */
static int
greetd_authenticate(int fd, const char *user, const char *password,
	GreetdNotify notify, char *err, size_t errcap)
{
	char req[4096], resp[4096], rtype[64], mtype[64], msg[256], desc[256];
	size_t pos = 0;
	int used_password = 0, rc;

	if (json_append_raw(req, sizeof req, &pos, "{\"type\":\"create_session\",\"username\":") < 0 ||
	    json_append_str(req, sizeof req, &pos, user) < 0 ||
	    json_append_raw(req, sizeof req, &pos, "}") < 0) {
		snprintf(err, errcap, "greetd IPC error");
		return -1;
	}

	if (greetd_rpc(fd, req, resp, sizeof resp) < 0) {
		snprintf(err, errcap, "greetd IPC error");
		greetd_cancel_after_ipc_error(fd);
		return -1;
	}

	for (;;) {
		if (json_get_str(resp, "type", rtype, sizeof rtype) != 0) {
			snprintf(err, errcap, "invalid greetd reply");
			break;
		}
		if (strcmp(rtype, "success") == 0)
			return 0;
		if (strcmp(rtype, "error") == 0) {
			if (json_get_str(resp, "description", desc, sizeof desc) == 0 && desc[0])
				snprintf(err, errcap, "Auth failed: %.240s", desc);
			else
				snprintf(err, errcap, "Auth failed");
			break;
		}
		if (strcmp(rtype, "auth_message") != 0) {
			snprintf(err, errcap, "unknown greetd state");
			break;
		}

		mtype[0] = '\0';
		msg[0] = '\0';
		json_get_str(resp, "auth_message_type", mtype, sizeof mtype);
		json_get_str(resp, "auth_message", msg, sizeof msg);

		pos = 0;
		if (strcmp(mtype, "secret") == 0) {
			if (used_password) {
				snprintf(err, errcap, "%.255s",
					msg[0] ? msg : "Unexpected auth prompt");
				break;
			}
			used_password = 1;
			json_append_raw(req, sizeof req, &pos,
				"{\"type\":\"post_auth_message_response\",\"response\":");
			json_append_str(req, sizeof req, &pos, password);
			json_append_raw(req, sizeof req, &pos, "}");
		} else if (strcmp(mtype, "visible") == 0) {
			snprintf(err, errcap, "%.255s", msg[0] ? msg : "Unsupported prompt");
			break;
		} else {
			if (msg[0] && notify)
				notify(msg);
			snprintf(req, sizeof req, "{\"type\":\"post_auth_message_response\"}");
		}

		rc = greetd_rpc(fd, req, resp, sizeof resp);
		explicit_bzero(req, sizeof req);
		if (rc < 0) {
			snprintf(err, errcap, "greetd IPC error");
			greetd_cancel_after_ipc_error(fd);
			return -1;
		}
	}

	greetd_cancel(fd);
	return -1;
}

int
greetd_login(const char *user, const char *password,
	const char *const *argv, const char *const *env,
	GreetdNotify notify, char *err, size_t errcap)
{
	char req[4096], resp[4096], rtype[64], desc[256];
	int fd, ret = -1;

	if ((fd = greetd_connect(0)) < 0) {
		snprintf(err, errcap, "greetd socket unavailable");
		return -1;
	}
	if (greetd_authenticate(fd, user, password, notify, err, errcap) < 0)
		goto out;

	if (greetd_start_request(argv, env, req, sizeof req) < 0) {
		snprintf(err, errcap, "failed to start session");
		greetd_cancel(fd);
		goto out;
	}
	if (greetd_rpc(fd, req, resp, sizeof resp) < 0) {
		snprintf(err, errcap, "failed to start session");
		greetd_cancel_after_ipc_error(fd);
		goto out;
	}
	if (json_get_str(resp, "type", rtype, sizeof rtype) != 0 ||
	    strcmp(rtype, "success") != 0) {
		if (json_get_str(resp, "description", desc, sizeof desc) == 0 && desc[0])
			snprintf(err, errcap, "Start failed: %.239s", desc);
		else
			snprintf(err, errcap, "Start failed");
		greetd_cancel(fd);
		goto out;
	}
	ret = 0;
out:
	close(fd);
	return ret;
}
