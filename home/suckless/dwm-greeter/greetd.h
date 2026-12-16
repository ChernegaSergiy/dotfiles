/* See LICENSE file for copyright and license details. */

/* Client of the greetd IPC protocol. */

/* receives informational messages sent during authentication */
typedef void (*GreetdNotify)(const char *msg);

/* argv and env are NULL-terminated; an empty argv is an error */
int greetd_start_request(const char *const *argv, const char *const *env,
	char *out, size_t cap);

/*
 * Authenticate user with password and start argv with env. Returns 0 on
 * success. On failure returns -1 and stores a message for the user in err.
 * Cancellation is best effort if communication with greetd fails.
 */
int greetd_login(const char *user, const char *password,
	const char *const *argv, const char *const *env,
	GreetdNotify notify, char *err, size_t errcap);
