/* See LICENSE for license details. */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <gtk/gtk.h>

typedef struct {
	char *bg;
	char *fg;
	char *border;
	char *st_bg;
	char *st_fg;
	char *accent;
	char *on_accent;
} Palette;

typedef struct {
	char **paths;
	GFile **gfiles;
	int nfiles;
	gboolean keep;
	int dropped_count;
	GtkWindow *win;
	GtkButton *copy_btn;
} AppState;

typedef struct {
	AppState *app;
	GtkWidget *widget;
	GtkLabel *grip;
	gboolean is_all;
	gboolean cancelled;
	gboolean dropped;
} DragCtx;

static const char *const IMAGE_EXTS[] = {
	".png", ".jpg", ".jpeg", ".webp", ".gif", ".bmp", ".ico", ".tiff", ".tif", NULL
};

static char *
xstrdup_or(const char *s, const char *fallback)
{
	return g_strdup(s && *s ? s : fallback);
}

static void
parse_theme_var(const char *line, const char *key, char **dst)
{
	size_t klen = strlen(key);
	const char *p = line;

	while ((p = strstr(p, key)) != NULL) {
		if ((p == line || p[-1] == ' ' || p[-1] == '\t') && p[klen] == '=') {
			char q = p[klen + 1];
			if (q == '\'' || q == '"') {
				const char *start = p + klen + 2;
				const char *end = strchr(start, q);
				if (end && end > start) {
					g_free(*dst);
					*dst = g_strndup(start, (gsize)(end - start));
				}
			}
		}
		p += klen;
	}
}

static Palette
load_palette(void)
{
	Palette pal = {
		.bg = xstrdup_or(getenv("DWM_BG"), "#192039"),
		.fg = xstrdup_or(getenv("DWM_FG"), "#d8d5df"),
		.border = xstrdup_or(getenv("DWM_BORDER"), "#393444"),
		.st_bg = xstrdup_or(getenv("DWM_ST_BG"), "#151b30"),
		.st_fg = xstrdup_or(getenv("DWM_ST_FG"), "#e4e0e9"),
		.accent = xstrdup_or(getenv("DWM_ACCENT"), "#9badff"),
		.on_accent = xstrdup_or(getenv("DWM_ON_ACCENT"), "#11182e"),
	};

	const char *cache_home = getenv("XDG_CACHE_HOME");
	char *cache_path = cache_home && *cache_home
		? g_build_filename(cache_home, "dwm-wallpaper", NULL)
		: g_build_filename(g_get_home_dir(), ".cache", "dwm-wallpaper", NULL);

	char *theme_raw = NULL;
	if (!g_file_get_contents(cache_path, &theme_raw, NULL, NULL)) {
		g_free(cache_path);
		return pal;
	}
	g_free(cache_path);

	g_strstrip(theme_raw);
	if (!*theme_raw || strchr(theme_raw, '/')) {
		g_free(theme_raw);
		return pal;
	}

	char *fname = g_strdup_printf("%s.theme", theme_raw);
	char *theme_path = g_build_filename(g_get_home_dir(), ".local", "share", "backgrounds", fname, NULL);
	g_free(fname);
	g_free(theme_raw);

	char *content = NULL;
	if (g_file_get_contents(theme_path, &content, NULL, NULL)) {
		char **lines = g_strsplit(content, "\n", -1);
		for (int i = 0; lines[i]; i++) {
			parse_theme_var(lines[i], "DWM_BG", &pal.bg);
			parse_theme_var(lines[i], "DWM_FG", &pal.fg);
			parse_theme_var(lines[i], "DWM_BORDER", &pal.border);
			parse_theme_var(lines[i], "DWM_ST_BG", &pal.st_bg);
			parse_theme_var(lines[i], "DWM_ST_FG", &pal.st_fg);
			parse_theme_var(lines[i], "DWM_ACCENT", &pal.accent);
			parse_theme_var(lines[i], "DWM_ON_ACCENT", &pal.on_accent);
		}
		g_strfreev(lines);
		g_free(content);
	}
	g_free(theme_path);
	return pal;
}

static void
free_palette(Palette *pal)
{
	g_free(pal->bg);
	g_free(pal->fg);
	g_free(pal->border);
	g_free(pal->st_bg);
	g_free(pal->st_fg);
	g_free(pal->accent);
	g_free(pal->on_accent);
}

static gboolean
is_image_path(const char *path)
{
	const char *dot = strrchr(path, '.');
	if (!dot)
		return FALSE;
	for (int i = 0; IMAGE_EXTS[i]; i++) {
		if (strcasecmp(dot, IMAGE_EXTS[i]) == 0)
			return TRUE;
	}
	return FALSE;
}

static char *
format_size(const char *path)
{
	if (g_file_test(path, G_FILE_TEST_IS_DIR))
		return g_strdup("Folder");

	const char *base = strrchr(path, '/');
	base = base ? base + 1 : path;
	const char *dot = strrchr(base, '.');
	char *ext = (dot && dot != base && dot[1]) ? g_ascii_strup(dot + 1, -1) : NULL;

	struct stat st;
	if (stat(path, &st) != 0)
		return ext ? ext : g_strdup("File");

	double size = (double)st.st_size;
	const char *units[] = { "B", "KB", "MB", "GB", "TB" };
	int u = 0;
	while (size >= 1024.0 && u < 4) {
		size /= 1024.0;
		u++;
	}

	char num[32];
	if (u == 0) {
		snprintf(num, sizeof(num), "%lld", (long long)st.st_size);
	} else {
		snprintf(num, sizeof(num), "%.1f", size);
		size_t len = strlen(num);
		if (len >= 2 && num[len - 2] == '.' && num[len - 1] == '0')
			num[len - 2] = '\0';
	}

	char *res = ext
		? g_strdup_printf("%s %s · %s", num, units[u], ext)
		: g_strdup_printf("%s %s", num, units[u]);
	g_free(ext);
	return res;
}

static char *
build_uri_list(GFile *const *gfiles, int count, gsize *out_len)
{
	GString *buf = g_string_new(NULL);
	for (int i = 0; i < count; i++) {
		char *uri = g_file_get_uri(gfiles[i]);
		g_string_append(buf, uri);
		g_string_append(buf, "\r\n");
		g_free(uri);
	}
	if (out_len)
		*out_len = buf->len;
	return g_string_free(buf, FALSE);
}

static gboolean
write_all_fd(int fd, const char *data, size_t len)
{
	size_t off = 0;
	while (off < len) {
		ssize_t n = write(fd, data + off, len - off);
		if (n < 0) {
			if (errno == EINTR)
				continue;
			return FALSE;
		}
		off += (size_t)n;
	}
	return TRUE;
}

static gboolean
copy_uris_to_clipboard(GFile *const *gfiles, int count)
{
	gsize len = 0;
	char *uris = build_uri_list(gfiles, count, &len);
	int pfd[2];
	if (pipe(pfd) != 0) {
		perror("dwm-drag: pipe");
		g_free(uris);
		return FALSE;
	}

	pid_t pid = fork();
	if (pid < 0) {
		perror("dwm-drag: fork");
		close(pfd[0]);
		close(pfd[1]);
		g_free(uris);
		return FALSE;
	}

	if (pid == 0) {
		close(pfd[1]);
		if (dup2(pfd[0], STDIN_FILENO) < 0)
			_exit(127);
		close(pfd[0]);
		char *const argv[] = { "xclip", "-selection", "clipboard", "-t", "text/uri-list", NULL };
		execvp(argv[0], argv);
		_exit(127);
	}

	close(pfd[0]);
	gboolean wrote = write_all_fd(pfd[1], uris, len);
	close(pfd[1]);
	g_free(uris);

	int status = 0;
	while (waitpid(pid, &status, 0) < 0) {
		if (errno != EINTR)
			return FALSE;
	}
	if (!wrote || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
		fprintf(stderr, "dwm-drag: xclip failed\n");
		return FALSE;
	}
	return TRUE;
}

static GdkContentProvider *
make_content_provider(GFile *const *gfiles, int count)
{
	GSList *list = NULL;
	for (int i = count - 1; i >= 0; i--)
		list = g_slist_prepend(list, gfiles[i]);

	GdkFileList *file_list = gdk_file_list_new_from_list(list);
	g_slist_free(list);

	GValue val = G_VALUE_INIT;
	g_value_init(&val, GDK_TYPE_FILE_LIST);
	g_value_take_boxed(&val, file_list);
	GdkContentProvider *cp_files = gdk_content_provider_new_for_value(&val);
	g_value_unset(&val);

	gsize len = 0;
	char *uris = build_uri_list(gfiles, count, &len);
	GBytes *bytes = g_bytes_new_take(uris, len);
	GdkContentProvider *cp_uris = gdk_content_provider_new_for_bytes("text/uri-list", bytes);
	g_bytes_unref(bytes);

	GdkContentProvider *providers[2] = { cp_files, cp_uris };
	return gdk_content_provider_new_union(providers, 2);
}

static GtkWidget *
build_thumbnail(const char *path, GFile *gfile)
{
	GtkWidget *frame = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_widget_add_css_class(frame, "thumb");
	gtk_widget_set_size_request(frame, 40, 40);
	gtk_widget_set_valign(frame, GTK_ALIGN_CENTER);
	gtk_widget_set_overflow(frame, GTK_OVERFLOW_HIDDEN);

	if (is_image_path(path)) {
		GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(path, 80, 80, TRUE, NULL);
		if (pb) {
			GdkTexture *tex = gdk_texture_new_for_pixbuf(pb);
			GtkWidget *pic = gtk_picture_new_for_paintable(GDK_PAINTABLE(tex));
			gtk_picture_set_content_fit(GTK_PICTURE(pic), GTK_CONTENT_FIT_COVER);
			gtk_widget_set_size_request(pic, 40, 40);
			gtk_box_append(GTK_BOX(frame), pic);
			g_object_unref(tex);
			g_object_unref(pb);
			return frame;
		}
	}

	GtkWidget *img = NULL;
	GFileInfo *info = g_file_query_info(gfile, "standard::icon", G_FILE_QUERY_INFO_NONE, NULL, NULL);
	if (info) {
		GIcon *icon = g_file_info_get_icon(info);
		if (icon)
			img = gtk_image_new_from_gicon(icon);
		g_object_unref(info);
	}
	if (!img) {
		const char *fallback = g_file_test(path, G_FILE_TEST_IS_DIR) ? "folder" : "text-x-generic";
		img = gtk_image_new_from_icon_name(fallback);
	}
	gtk_image_set_pixel_size(GTK_IMAGE(img), 24);
	gtk_widget_set_hexpand(img, TRUE);
	gtk_widget_set_vexpand(img, TRUE);
	gtk_widget_set_halign(img, GTK_ALIGN_CENTER);
	gtk_widget_set_valign(img, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(frame), img);
	return frame;
}

static void
on_drag_begin(GtkDragSource *src, GdkDrag *drag, gpointer user_data)
{
	DragCtx *ctx = user_data;
	ctx->cancelled = FALSE;
	gtk_widget_add_css_class(ctx->widget, "dragging");
	GdkPaintable *paintable = gtk_widget_paintable_new(ctx->widget);
	gtk_drag_source_set_icon(src, paintable, 16, 16);
	g_object_unref(paintable);
}

static gboolean
on_drag_cancel(GtkDragSource *src, GdkDrag *drag, GdkDragCancelReason reason, gpointer user_data)
{
	DragCtx *ctx = user_data;
	ctx->cancelled = TRUE;
	return FALSE;
}

static void
on_drag_end(GtkDragSource *src, GdkDrag *drag, gboolean delete_data, gpointer user_data)
{
	DragCtx *ctx = user_data;
	AppState *app = ctx->app;

	gtk_widget_remove_css_class(ctx->widget, "dragging");
	if (ctx->cancelled || app->keep)
		return;

	if (ctx->is_all || app->nfiles == 1) {
		if (app->win)
			gtk_window_close(app->win);
		return;
	}

	if (!ctx->dropped) {
		ctx->dropped = TRUE;
		app->dropped_count++;
		gtk_widget_add_css_class(ctx->widget, "dropped");
		if (ctx->grip)
			gtk_label_set_text(ctx->grip, "✓");
		if (app->dropped_count >= app->nfiles && app->win)
			gtk_window_close(app->win);
	}
}

static void
attach_drag(AppState *app, GtkWidget *widget, GFile *const *gfiles, int count, GtkLabel *grip, gboolean is_all)
{
	GtkDragSource *source = gtk_drag_source_new();
	gtk_drag_source_set_actions(source, GDK_ACTION_COPY);

	GdkContentProvider *cp = make_content_provider(gfiles, count);
	gtk_drag_source_set_content(source, cp);
	g_object_unref(cp);

	DragCtx *ctx = g_new0(DragCtx, 1);
	ctx->app = app;
	ctx->widget = widget;
	ctx->grip = grip;
	ctx->is_all = is_all;

	g_signal_connect(source, "drag-begin", G_CALLBACK(on_drag_begin), ctx);
	g_signal_connect(source, "drag-cancel", G_CALLBACK(on_drag_cancel), ctx);
	g_signal_connect(source, "drag-end", G_CALLBACK(on_drag_end), ctx);
	g_object_set_data_full(G_OBJECT(source), "drag-ctx", ctx, g_free);

	gtk_widget_add_controller(widget, GTK_EVENT_CONTROLLER(source));
	gtk_widget_set_cursor_from_name(widget, "grab");
}

static gboolean
reset_copy_label(gpointer user_data)
{
	AppState *app = user_data;
	if (app->copy_btn)
		gtk_button_set_label(app->copy_btn, "Copy");
	return G_SOURCE_REMOVE;
}

static void
on_copy_clicked(GtkButton *btn, gpointer user_data)
{
	AppState *app = user_data;
	if (!copy_uris_to_clipboard(app->gfiles, app->nfiles))
		return;
	if (app->copy_btn) {
		gtk_button_set_label(app->copy_btn, "Copied");
		g_timeout_add(1200, reset_copy_label, app);
	}
}

static void
on_close_clicked(GtkButton *btn, gpointer user_data)
{
	AppState *app = user_data;
	if (app->win)
		gtk_window_close(app->win);
}

static gboolean
on_key_pressed(GtkEventControllerKey *ctrl, guint keyval, guint keycode, GdkModifierType state, gpointer user_data)
{
	AppState *app = user_data;
	if (keyval == GDK_KEY_Escape || keyval == GDK_KEY_q) {
		if (app->win)
			gtk_window_close(app->win);
		return TRUE;
	}
	if (keyval == GDK_KEY_c) {
		on_copy_clicked(NULL, app);
		return TRUE;
	}
	return FALSE;
}

static void
apply_css(void)
{
	Palette pal = load_palette();
	char *css = g_strdup_printf(
		"window.dwm-drag-win {\n"
		"  background-color: %s;\n"
		"  color: %s;\n"
		"  border: 1px solid %s;\n"
		"  border-radius: 12px;\n"
		"  font-family: \"JetBrainsMono Nerd Font Mono\", monospace;\n"
		"  font-size: 13px;\n"
		"}\n"
		".root-box { padding: 12px; }\n"
		".header-count { font-weight: 700; font-size: 13px; color: %s; }\n"
		".header-hint { font-size: 11px; color: alpha(%s, 0.65); }\n"
		".hdr-btn {\n"
		"  background-color: %s;\n"
		"  color: %s;\n"
		"  border: 1px solid %s;\n"
		"  border-radius: 7px;\n"
		"  padding: 4px 10px;\n"
		"  min-height: 24px;\n"
		"  font-size: 11px;\n"
		"  font-weight: 600;\n"
		"}\n"
		".hdr-btn:hover { border-color: %s; color: %s; }\n"
		".close-btn { padding: 4px 8px; }\n"
		".drag-all {\n"
		"  background-color: alpha(%s, 0.16);\n"
		"  border: 1px solid %s;\n"
		"  border-radius: 10px;\n"
		"  padding: 9px 12px;\n"
		"}\n"
		".drag-all:hover { background-color: alpha(%s, 0.25); }\n"
		".drag-all-label { color: %s; font-weight: 700; font-size: 12px; }\n"
		".card {\n"
		"  background-color: %s;\n"
		"  border: 1px solid %s;\n"
		"  border-radius: 10px;\n"
		"  padding: 8px 10px;\n"
		"}\n"
		".card:hover { border-color: %s; }\n"
		".card.dragging { opacity: 0.55; border-color: %s; }\n"
		".card.dropped { opacity: 0.45; }\n"
		".thumb { background-color: %s; border-radius: 8px; }\n"
		".file-name { font-weight: 700; font-size: 12px; color: %s; }\n"
		".file-meta { font-size: 11px; color: alpha(%s, 0.65); }\n"
		".grip { color: alpha(%s, 0.5); font-size: 14px; }\n"
		".card.dropped .grip { color: %s; }\n",
		pal.st_bg, pal.st_fg, pal.border,
		pal.st_fg, pal.fg,
		pal.bg, pal.fg, pal.border, pal.accent, pal.accent,
		pal.accent, pal.accent, pal.accent, pal.accent,
		pal.bg, pal.border, pal.accent, pal.accent,
		pal.st_bg, pal.st_fg, pal.fg, pal.fg, pal.accent
	);

	GtkCssProvider *provider = gtk_css_provider_new();
	gtk_css_provider_load_from_string(provider, css);
	gtk_style_context_add_provider_for_display(
		gdk_display_get_default(),
		GTK_STYLE_PROVIDER(provider),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION
	);
	g_object_unref(provider);
	g_free(css);
	free_palette(&pal);
}

static GtkWidget *
build_card(AppState *app, const char *path, GFile *gfile)
{
	GtkWidget *card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	gtk_widget_add_css_class(card, "card");
	gtk_box_append(GTK_BOX(card), build_thumbnail(path, gfile));

	GtkWidget *info_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_hexpand(info_box, TRUE);
	gtk_widget_set_valign(info_box, GTK_ALIGN_CENTER);

	const char *base = strrchr(path, '/');
	base = (base && base[1]) ? base + 1 : path;
	GtkWidget *name_lbl = gtk_label_new(base);
	gtk_widget_add_css_class(name_lbl, "file-name");
	gtk_label_set_xalign(GTK_LABEL(name_lbl), 0.0f);
	gtk_label_set_ellipsize(GTK_LABEL(name_lbl), PANGO_ELLIPSIZE_MIDDLE);
	gtk_label_set_max_width_chars(GTK_LABEL(name_lbl), 28);

	char *meta = format_size(path);
	GtkWidget *meta_lbl = gtk_label_new(meta);
	g_free(meta);
	gtk_widget_add_css_class(meta_lbl, "file-meta");
	gtk_label_set_xalign(GTK_LABEL(meta_lbl), 0.0f);

	gtk_box_append(GTK_BOX(info_box), name_lbl);
	gtk_box_append(GTK_BOX(info_box), meta_lbl);
	gtk_box_append(GTK_BOX(card), info_box);

	GtkWidget *grip = gtk_label_new("⠿");
	gtk_widget_add_css_class(grip, "grip");
	gtk_widget_set_valign(grip, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(card), grip);

	GFile *single[1] = { gfile };
	attach_drag(app, card, single, 1, GTK_LABEL(grip), FALSE);
	return card;
}

static void
on_activate(GtkApplication *gtk_app, gpointer user_data)
{
	AppState *app = user_data;
	apply_css();

	GtkWidget *win = gtk_application_window_new(gtk_app);
	app->win = GTK_WINDOW(win);
	gtk_widget_add_css_class(win, "dwm-drag-win");
	gtk_window_set_title(app->win, "dwm-drag");
	gtk_window_set_decorated(app->win, FALSE);
	gtk_window_set_resizable(app->win, FALSE);
	gtk_window_set_default_size(app->win, 360, -1);

	GtkEventController *key_ctrl = gtk_event_controller_key_new();
	g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_key_pressed), app);
	gtk_widget_add_controller(win, key_ctrl);

	GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_add_css_class(root, "root-box");

	GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
	GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
	gtk_widget_set_hexpand(title_box, TRUE);

	char *count_str = app->nfiles == 1
		? g_strdup("1 file")
		: g_strdup_printf("%d files", app->nfiles);
	GtkWidget *count_lbl = gtk_label_new(count_str);
	g_free(count_str);
	gtk_widget_add_css_class(count_lbl, "header-count");
	gtk_label_set_xalign(GTK_LABEL(count_lbl), 0.0f);

	GtkWidget *hint_lbl = gtk_label_new("drag to drop");
	gtk_widget_add_css_class(hint_lbl, "header-hint");
	gtk_label_set_xalign(GTK_LABEL(hint_lbl), 0.0f);

	gtk_box_append(GTK_BOX(title_box), count_lbl);
	gtk_box_append(GTK_BOX(title_box), hint_lbl);
	gtk_box_append(GTK_BOX(header), title_box);

	GtkWidget *copy_btn = gtk_button_new_with_label("Copy");
	app->copy_btn = GTK_BUTTON(copy_btn);
	gtk_widget_add_css_class(copy_btn, "hdr-btn");
	g_signal_connect(copy_btn, "clicked", G_CALLBACK(on_copy_clicked), app);
	gtk_box_append(GTK_BOX(header), copy_btn);

	GtkWidget *close_btn = gtk_button_new_with_label("×");
	gtk_widget_add_css_class(close_btn, "hdr-btn");
	gtk_widget_add_css_class(close_btn, "close-btn");
	g_signal_connect(close_btn, "clicked", G_CALLBACK(on_close_clicked), app);
	gtk_box_append(GTK_BOX(header), close_btn);

	gtk_box_append(GTK_BOX(root), header);

	if (app->nfiles > 1) {
		GtkWidget *all_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gtk_widget_add_css_class(all_box, "drag-all");

		char *all_str = g_strdup_printf("Drag all %d files", app->nfiles);
		GtkWidget *all_lbl = gtk_label_new(all_str);
		g_free(all_str);
		gtk_widget_add_css_class(all_lbl, "drag-all-label");
		gtk_widget_set_hexpand(all_lbl, TRUE);
		gtk_label_set_xalign(GTK_LABEL(all_lbl), 0.0f);

		GtkWidget *all_grip = gtk_label_new("⠿");
		gtk_widget_add_css_class(all_grip, "drag-all-label");

		gtk_box_append(GTK_BOX(all_box), all_lbl);
		gtk_box_append(GTK_BOX(all_box), all_grip);
		attach_drag(app, all_box, app->gfiles, app->nfiles, NULL, TRUE);
		gtk_box_append(GTK_BOX(root), all_box);
	}

	GtkWidget *scrolled = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scrolled), 380);
	gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scrolled), TRUE);

	GtkWidget *list_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	for (int i = 0; i < app->nfiles; i++)
		gtk_box_append(GTK_BOX(list_box), build_card(app, app->paths[i], app->gfiles[i]));

	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), list_box);
	gtk_box_append(GTK_BOX(root), scrolled);

	gtk_window_set_child(app->win, root);
	gtk_window_present(app->win);
}

static void
usage(FILE *out)
{
	fprintf(out,
		"usage: dwm-drag [-h] [-k] [-c] FILE [FILE ...]\n\n"
		"Drag-and-drop or copy selected files.\n\n"
		"options:\n"
		"  -h, --help  show this help message and exit\n"
		"  -k, --keep  keep window open after drop\n"
		"  -c, --copy  copy text/uri-list to clipboard and exit\n");
}

int
main(int argc, char *argv[])
{
	gboolean keep = FALSE;
	gboolean copy_only = FALSE;
	gboolean end_opts = FALSE;

	GPtrArray *raw_files = g_ptr_array_new();
	for (int i = 1; i < argc; i++) {
		const char *arg = argv[i];
		if (!end_opts && strcmp(arg, "--") == 0) {
			end_opts = TRUE;
			continue;
		}
		if (!end_opts && arg[0] == '-' && arg[1] != '\0') {
			if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0) {
				g_ptr_array_free(raw_files, TRUE);
				usage(stdout);
				return 0;
			} else if (strcmp(arg, "-k") == 0 || strcmp(arg, "--keep") == 0) {
				keep = TRUE;
			} else if (strcmp(arg, "-c") == 0 || strcmp(arg, "--copy") == 0) {
				copy_only = TRUE;
			} else {
				fprintf(stderr, "dwm-drag: unknown option: %s\n", arg);
				g_ptr_array_free(raw_files, TRUE);
				usage(stderr);
				return 2;
			}
			continue;
		}
		g_ptr_array_add(raw_files, (gpointer)arg);
	}

	if (raw_files->len == 0) {
		g_ptr_array_free(raw_files, TRUE);
		usage(stderr);
		return 2;
	}

	GPtrArray *valid_paths = g_ptr_array_new_with_free_func(g_free);
	for (guint i = 0; i < raw_files->len; i++) {
		const char *raw = g_ptr_array_index(raw_files, i);
		char *canon = g_canonicalize_filename(raw, NULL);
		if (g_file_test(canon, G_FILE_TEST_EXISTS)) {
			g_ptr_array_add(valid_paths, canon);
		} else {
			fprintf(stderr, "dwm-drag: missing path skipped: %s\n", raw);
			g_free(canon);
		}
	}
	g_ptr_array_free(raw_files, TRUE);

	if (valid_paths->len == 0) {
		fprintf(stderr, "dwm-drag: no valid files provided\n");
		g_ptr_array_free(valid_paths, TRUE);
		return 1;
	}

	AppState app = {
		.nfiles = (int)valid_paths->len,
		.paths = (char **)valid_paths->pdata,
		.gfiles = g_new(GFile *, valid_paths->len),
		.keep = keep,
	};
	for (int i = 0; i < app.nfiles; i++)
		app.gfiles[i] = g_file_new_for_path(app.paths[i]);

	int status = 0;
	if (copy_only) {
		status = copy_uris_to_clipboard(app.gfiles, app.nfiles) ? 0 : 1;
	} else {
		g_set_prgname("dwm-drag");
		g_set_application_name("dwm-drag");
		GtkApplication *gtk_app = gtk_application_new(NULL, G_APPLICATION_NON_UNIQUE);
		g_signal_connect(gtk_app, "activate", G_CALLBACK(on_activate), &app);
		status = g_application_run(G_APPLICATION(gtk_app), 0, NULL);
		g_object_unref(gtk_app);
	}

	for (int i = 0; i < app.nfiles; i++)
		g_object_unref(app.gfiles[i]);
	g_free(app.gfiles);
	g_ptr_array_free(valid_paths, TRUE);
	return status;
}
