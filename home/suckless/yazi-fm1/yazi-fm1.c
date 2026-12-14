/* See LICENSE for license details. */
#include <stdio.h>
#include <string.h>

#include <gio/gio.h>

static const char INTROSPECTION_XML[] =
	"<node>"
	"  <interface name='org.freedesktop.FileManager1'>"
	"    <method name='ShowFolders'>"
	"      <arg type='as' name='URIs' direction='in'/>"
	"      <arg type='s' name='StartupId' direction='in'/>"
	"    </method>"
	"    <method name='ShowItems'>"
	"      <arg type='as' name='URIs' direction='in'/>"
	"      <arg type='s' name='StartupId' direction='in'/>"
	"    </method>"
	"    <method name='ShowItemProperties'>"
	"      <arg type='as' name='URIs' direction='in'/>"
	"      <arg type='s' name='StartupId' direction='in'/>"
	"    </method>"
	"  </interface>"
	"</node>";

static GMainLoop *main_loop = NULL;
static guint idle_timer_id = 0;
static GDBusNodeInfo *introspection_data = NULL;

static gboolean
on_idle_timeout(gpointer user_data)
{
	idle_timer_id = 0;
	if (main_loop)
		g_main_loop_quit(main_loop);
	return G_SOURCE_REMOVE;
}

static void
reset_idle_timer(void)
{
	if (idle_timer_id != 0)
		g_source_remove(idle_timer_id);
	idle_timer_id = g_timeout_add_seconds(3, on_idle_timeout, NULL);
}

static char *
resolve_bin(const char *name)
{
	char *local = g_build_filename(g_get_home_dir(), ".local", "bin", name, NULL);
	if (g_file_test(local, G_FILE_TEST_IS_EXECUTABLE))
		return local;
	g_free(local);
	return g_strdup(name);
}

static char **
build_child_env(void)
{
	char **envp = g_get_environ();
	const char *old_path = g_environ_getenv(envp, "PATH");
	char *local_bin = g_build_filename(g_get_home_dir(), ".local", "bin", NULL);
	char *new_path = old_path && *old_path
		? g_strdup_printf("%s:%s", local_bin, old_path)
		: g_strdup(local_bin);
	envp = g_environ_setenv(envp, "PATH", new_path, TRUE);
	g_free(new_path);
	g_free(local_bin);
	return envp;
}

static gboolean
launch_yazi(GVariant *uris, GError **error)
{
	GPtrArray *argv = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(argv, resolve_bin("st"));
	g_ptr_array_add(argv, g_strdup("-e"));
	g_ptr_array_add(argv, resolve_bin("yazi"));

	GVariantIter iter;
	const char *uri = NULL;
	g_variant_iter_init(&iter, uris);
	while (g_variant_iter_next(&iter, "&s", &uri)) {
		if (!uri || !*uri)
			continue;
		if (strstr(uri, "://")) {
			GFile *gf = g_file_new_for_uri(uri);
			char *path = g_file_get_path(gf);
			g_object_unref(gf);
			if (path)
				g_ptr_array_add(argv, path);
		} else {
			g_ptr_array_add(argv, g_strdup(uri));
		}
	}
	g_ptr_array_add(argv, NULL);

	char **envp = build_child_env();
	gboolean ok = g_spawn_async(
		NULL,
		(char **)argv->pdata,
		envp,
		G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
		NULL,
		NULL,
		NULL,
		error
	);
	g_strfreev(envp);
	g_ptr_array_free(argv, TRUE);
	return ok;
}

static void
handle_method_call(
	GDBusConnection *connection,
	const gchar *sender,
	const gchar *object_path,
	const gchar *interface_name,
	const gchar *method_name,
	GVariant *parameters,
	GDBusMethodInvocation *invocation,
	gpointer user_data)
{
	reset_idle_timer();

	if (strcmp(method_name, "ShowItems") == 0 ||
	    strcmp(method_name, "ShowFolders") == 0 ||
	    strcmp(method_name, "ShowItemProperties") == 0) {
		GVariant *uris = g_variant_get_child_value(parameters, 0);
		GError *err = NULL;
		gboolean ok = launch_yazi(uris, &err);
		g_variant_unref(uris);
		if (!ok) {
			g_dbus_method_invocation_return_gerror(invocation, err);
			g_error_free(err);
			return;
		}
		g_dbus_method_invocation_return_value(invocation, NULL);
		return;
	}

	g_dbus_method_invocation_return_error(
		invocation,
		G_DBUS_ERROR,
		G_DBUS_ERROR_UNKNOWN_METHOD,
		"Unknown method %s",
		method_name
	);
}

static const GDBusInterfaceVTable interface_vtable = {
	.method_call = handle_method_call,
};

static void
on_bus_acquired(GDBusConnection *connection, const gchar *name, gpointer user_data)
{
	GError *err = NULL;
	guint reg_id = g_dbus_connection_register_object(
		connection,
		"/org/freedesktop/FileManager1",
		introspection_data->interfaces[0],
		&interface_vtable,
		NULL,
		NULL,
		&err
	);
	if (reg_id == 0) {
		fprintf(stderr, "yazi-fm1: failed to register object: %s\n", err ? err->message : "unknown");
		if (err)
			g_error_free(err);
		if (main_loop)
			g_main_loop_quit(main_loop);
		return;
	}
	reset_idle_timer();
}

static void
on_name_lost(GDBusConnection *connection, const gchar *name, gpointer user_data)
{
	if (main_loop)
		g_main_loop_quit(main_loop);
}

int
main(int argc, char *argv[])
{
	GError *err = NULL;
	introspection_data = g_dbus_node_info_new_for_xml(INTROSPECTION_XML, &err);
	if (!introspection_data) {
		fprintf(stderr, "yazi-fm1: invalid introspection XML: %s\n", err ? err->message : "unknown");
		if (err)
			g_error_free(err);
		return 1;
	}

	main_loop = g_main_loop_new(NULL, FALSE);
	guint owner_id = g_bus_own_name(
		G_BUS_TYPE_SESSION,
		"org.freedesktop.FileManager1",
		G_BUS_NAME_OWNER_FLAGS_NONE,
		on_bus_acquired,
		NULL,
		on_name_lost,
		NULL,
		NULL
	);

	reset_idle_timer();
	g_main_loop_run(main_loop);

	if (idle_timer_id != 0)
		g_source_remove(idle_timer_id);
	g_bus_unown_name(owner_id);
	g_main_loop_unref(main_loop);
	g_dbus_node_info_unref(introspection_data);
	return 0;
}
