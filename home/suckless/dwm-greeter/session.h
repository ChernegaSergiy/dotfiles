/* See LICENSE file for copyright and license details. */

/* Sessions: .desktop discovery, Exec parsing and the command to start. */

#define MAX_ARGV 32

typedef enum { SESS_X11, SESS_WAYLAND, SESS_CUSTOM } SessionType;

/* argument and environment vectors of the program greetd has to start;
 * argv and env point into this struct, so do not copy it after session_command() */
typedef struct {
	char id[128];
	char name[128];
	char exec_raw[512];
	SessionType type;
} Session;

/* argument and environment vectors of the program greetd has to start */
typedef struct {
	char args[MAX_ARGV][256];
	char desktop_env[160];
	const char *argv[MAX_ARGV + 2];
	const char *env[3];
} SessionCommand;

/* Append the sessions in dir to the n entries of list; returns the new count. */
int session_scan(Session *list, int n, int max, const char *dir, SessionType type);

/*
 * Fill cmd for sess; custom is the command line of a SESS_CUSTOM session and
 * must outlive cmd. On failure cmd->argv stays empty and -1 is returned.
 */
int session_command(const Session *sess, const char *custom, SessionCommand *cmd);
