/*
 * UniCore OS Native Wayland Desktop Icons Surface (/usr/libexec/unicore-desktop-icons)
 * Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>
 *
 * Uses GTK3 + gtk-layer-shell strictly on GTK_LAYER_SHELL_LAYER_BOTTOM so desktop
 * shortcuts always stay beneath application windows over the swaybg wallpaper.
 * Supports:
 *   - Strict RMB-only context menu (LMB never triggers context menu)
 *   - Multi-select (single click, Ctrl+click toggle, Shift+click range, Ctrl+A, LMB marquee drag)
 *   - Working Cut, Copy, Paste (interoperable with Computer Explorer via Wayland clipboard),
 *     Copy Path, Rename (F2), Move to Trash (Delete), New Folder, New Text Document
 *   - Multi-root + Flatpak + Papirus + UniCore-Icons resolution with zero missing icons
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <gtk/gtk.h>
#include <gtk-layer-shell/gtk-layer-shell.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    GtkWidget *window;
    GtkWidget *overlay;
    GtkWidget *marquee_area;
    GtkWidget *bg_ev;
    GtkWidget *flowbox;
    char *desktop_dir;
    GFileMonitor *monitor;
    guint reload_timer_id;
    gboolean dragging;
    gboolean marquee_active;
    gboolean drag_ctrl;
    double drag_start_x;
    double drag_start_y;
    double drag_cur_x;
    double drag_cur_y;
    int last_clicked_idx;
    int icon_px;
    int sort_mode; /* 0: default/type, 1: name, 2: mtime */
    GPtrArray *clip_paths;
    gboolean clip_is_cut;
} DesktopApp;

static void reload_desktop_icons(DesktopApp *app);

static char *strip_exec_field_codes(const char *exec_raw) {
    if (!exec_raw) return g_strdup("");
    GString *out = g_string_new("");
    for (const char *p = exec_raw; *p; ++p) {
        if (*p == '%' && p[1]) {
            if (p[1] == '%') {
                g_string_append_c(out, '%');
            }
            ++p;
            continue;
        }
        g_string_append_c(out, *p);
    }
    return g_string_free(out, FALSE);
}

static gboolean ends_with_ci(const char *s, const char *suf) {
    if (!s || !suf) return FALSE;
    size_t sl = strlen(s), sufl = strlen(suf);
    if (sl < sufl) return FALSE;
    return g_ascii_strcasecmp(s + sl - sufl, suf) == 0;
}

static void run_shell_async(const char *cmd) {
    if (!cmd || !cmd[0]) return;
    gchar *argv[] = {"/bin/sh", "-c", (gchar *)cmd, NULL};
    g_spawn_async(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL);
}

static void run_wl_copy_bytes(const char *mime_type, const char *data, gssize len) {
    if (!data) return;
    gchar *argv_mime[] = {"wl-copy", "--type", (gchar *)mime_type, NULL};
    gchar *argv_txt[] = {"wl-copy", NULL};
    gchar **argv = (mime_type && mime_type[0]) ? argv_mime : argv_txt;
    gint in_fd = -1;
    if (g_spawn_async_with_pipes(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, &in_fd, NULL, NULL, NULL)) {
        if (in_fd >= 0) {
            size_t total = (len < 0) ? strlen(data) : (size_t)len;
            size_t off = 0;
            while (off < total) {
                ssize_t w = write(in_fd, data + off, total - off);
                if (w <= 0) break;
                off += (size_t)w;
            }
            close(in_fd);
        }
    }
}

static void open_desktop_path(const char *full_path) {
    if (!full_path || !full_path[0]) return;

    if (ends_with_ci(full_path, ".desktop")) {
        GKeyFile *kf = g_key_file_new();
        if (g_key_file_load_from_file(kf, full_path, G_KEY_FILE_NONE, NULL)) {
            gchar *exec_raw = g_key_file_get_string(kf, "Desktop Entry", "Exec", NULL);
            if (exec_raw && exec_raw[0]) {
                char *clean = strip_exec_field_codes(exec_raw);
                run_shell_async(clean);
                g_free(clean);
            }
            g_free(exec_raw);
        }
        g_key_file_unref(kf);
        return;
    }

    gchar *quoted = g_shell_quote(full_path);
    if (g_file_test(full_path, G_FILE_TEST_IS_DIR)) {
        gchar *cmd = g_strdup_printf("pcmanfm %s", quoted);
        run_shell_async(cmd);
        g_free(cmd);
    } else if (ends_with_ci(full_path, ".iso") || ends_with_ci(full_path, ".cue") ||
               ends_with_ci(full_path, ".bin") || ends_with_ci(full_path, ".mds") ||
               ends_with_ci(full_path, ".mdf") || ends_with_ci(full_path, ".nrg") ||
               ends_with_ci(full_path, ".ccd")) {
        gchar *cmd = g_strdup_printf("/usr/libexec/unicore-cdemu load-open %s", quoted);
        run_shell_async(cmd);
        g_free(cmd);
    } else if (ends_with_ci(full_path, ".exe") || ends_with_ci(full_path, ".msi") ||
               ends_with_ci(full_path, ".apk") || ends_with_ci(full_path, ".com") ||
               ends_with_ci(full_path, ".bat")) {
        gchar *cmd = g_strdup_printf("/usr/bin/unicore-center --open %s", quoted);
        run_shell_async(cmd);
        g_free(cmd);
    } else {
        gchar *cmd = g_strdup_printf("xdg-open %s", quoted);
        run_shell_async(cmd);
        g_free(cmd);
    }
    g_free(quoted);
}

static const char *path_from_flow_child(GtkFlowBoxChild *child) {
    if (!child) return NULL;
    GtkWidget *inner = gtk_bin_get_child(GTK_BIN(child));
    if (!inner) return NULL;
    return (const char *)g_object_get_data(G_OBJECT(inner), "unicore-path");
}

static GPtrArray *collect_selected_paths(DesktopApp *app) {
    GPtrArray *arr = g_ptr_array_new_with_free_func(g_free);
    GList *sel = gtk_flow_box_get_selected_children(GTK_FLOW_BOX(app->flowbox));
    for (GList *l = sel; l; l = l->next) {
        const char *p = path_from_flow_child(GTK_FLOW_BOX_CHILD(l->data));
        if (p && p[0]) {
            g_ptr_array_add(arr, g_strdup(p));
        }
    }
    g_list_free(sel);
    return arr;
}

static int find_child_index(DesktopApp *app, GtkFlowBoxChild *target) {
    GList *all = gtk_container_get_children(GTK_CONTAINER(app->flowbox));
    int idx = 0, found = -1;
    for (GList *l = all; l; l = l->next, ++idx) {
        if (l->data == target) {
            found = idx;
            break;
        }
    }
    g_list_free(all);
    return found;
}

static void select_index_range(DesktopApp *app, int a, int b) {
    int lo = a < b ? a : b;
    int hi = a > b ? a : b;
    GList *all = gtk_container_get_children(GTK_CONTAINER(app->flowbox));
    int idx = 0;
    for (GList *l = all; l; l = l->next, ++idx) {
        if (idx >= lo && idx <= hi && GTK_IS_FLOW_BOX_CHILD(l->data)) {
            gtk_flow_box_select_child(GTK_FLOW_BOX(app->flowbox), GTK_FLOW_BOX_CHILD(l->data));
        }
    }
    g_list_free(all);
}

static void open_selected_items(DesktopApp *app) {
    GPtrArray *paths = collect_selected_paths(app);
    for (guint i = 0; i < paths->len; ++i) {
        open_desktop_path((const char *)g_ptr_array_index(paths, i));
    }
    g_ptr_array_free(paths, TRUE);
}

static void copy_or_cut_selected(DesktopApp *app, gboolean is_cut) {
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len == 0) {
        g_ptr_array_free(paths, TRUE);
        return;
    }

    g_ptr_array_set_size(app->clip_paths, 0);
    GString *gnome_clip = g_string_new(is_cut ? "cut" : "copy");
    for (guint i = 0; i < paths->len; ++i) {
        const char *p = (const char *)g_ptr_array_index(paths, i);
        g_ptr_array_add(app->clip_paths, g_strdup(p));
        gchar *uri = g_filename_to_uri(p, NULL, NULL);
        if (uri) {
            g_string_append_c(gnome_clip, '\n');
            g_string_append(gnome_clip, uri);
            g_free(uri);
        }
    }
    g_string_append_c(gnome_clip, '\n');
    app->clip_is_cut = is_cut;

    run_wl_copy_bytes("x-special/gnome-copied-files", gnome_clip->str, (gssize)gnome_clip->len);
    g_string_free(gnome_clip, TRUE);
    g_ptr_array_free(paths, TRUE);
}

static void copy_selected_paths_text(DesktopApp *app) {
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len == 0) {
        g_ptr_array_free(paths, TRUE);
        return;
    }
    GString *joined = g_string_new("");
    for (guint i = 0; i < paths->len; ++i) {
        if (i > 0) g_string_append_c(joined, '\n');
        g_string_append(joined, (const char *)g_ptr_array_index(paths, i));
    }
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_text(cb, joined->str, (gint)joined->len);
    run_wl_copy_bytes(NULL, joined->str, (gssize)joined->len);
    g_string_free(joined, TRUE);
    g_ptr_array_free(paths, TRUE);
}

static void trash_selected_items(DesktopApp *app) {
    GPtrArray *paths = collect_selected_paths(app);
    for (guint i = 0; i < paths->len; ++i) {
        GFile *f = g_file_new_for_path((const char *)g_ptr_array_index(paths, i));
        g_file_trash(f, NULL, NULL);
        g_object_unref(f);
    }
    g_ptr_array_free(paths, TRUE);
    reload_desktop_icons(app);
}

static gchar *unique_dest_path(const char *dir, const char *src_path) {
    gchar *base = g_path_get_basename(src_path);
    gchar *candidate = g_build_filename(dir, base, NULL);
    if (!g_file_test(candidate, G_FILE_TEST_EXISTS)) {
        g_free(base);
        return candidate;
    }
    g_free(candidate);

    gboolean is_dir = g_file_test(src_path, G_FILE_TEST_IS_DIR);
    const char *dot = is_dir ? NULL : strrchr(base, '.');
    gchar *stem = (dot && dot != base) ? g_strndup(base, (gsize)(dot - base)) : g_strdup(base);
    const char *ext = (dot && dot != base) ? dot : "";

    candidate = g_strdup_printf("%s/%s (Copy)%s", dir, stem, ext);
    for (int n = 2; g_file_test(candidate, G_FILE_TEST_EXISTS) && n < 500; ++n) {
        g_free(candidate);
        candidate = g_strdup_printf("%s/%s (Copy %d)%s", dir, stem, n, ext);
    }
    g_free(stem);
    g_free(base);
    return candidate;
}

static gboolean read_wl_paste_files(const char *mime_type, GPtrArray *out_paths, gboolean *out_cut) {
    gchar *argv[] = {"wl-paste", "--no-newline", "--type", (gchar *)mime_type, NULL};
    gchar *stdout_buf = NULL;
    gint exit_st = 1;
    if (!g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL,
                      NULL, NULL, &stdout_buf, NULL, &exit_st, NULL) ||
        exit_st != 0 || !stdout_buf || !stdout_buf[0]) {
        g_free(stdout_buf);
        return FALSE;
    }

    gboolean is_gnome = (strcmp(mime_type, "x-special/gnome-copied-files") == 0);
    gchar **lines = g_strsplit(stdout_buf, "\n", -1);
    for (gchar **lp = lines; lp && *lp; ++lp) {
        g_strstrip(*lp);
        if (!(*lp)[0] || (*lp)[0] == '#') continue;
        if (is_gnome && g_ascii_strcasecmp(*lp, "cut") == 0) {
            *out_cut = TRUE;
            continue;
        }
        if (is_gnome && g_ascii_strcasecmp(*lp, "copy") == 0) {
            *out_cut = FALSE;
            continue;
        }
        if (g_str_has_prefix(*lp, "file://")) {
            gchar *local_path = g_filename_from_uri(*lp, NULL, NULL);
            if (local_path && g_file_test(local_path, G_FILE_TEST_EXISTS)) {
                g_ptr_array_add(out_paths, local_path);
            } else {
                g_free(local_path);
            }
        }
    }
    g_strfreev(lines);
    g_free(stdout_buf);
    return out_paths->len > 0;
}

static gboolean clipboard_has_files(DesktopApp *app) {
    if (app->clip_paths->len > 0) return TRUE;
    GPtrArray *probe = g_ptr_array_new_with_free_func(g_free);
    gboolean dummy_cut = FALSE;
    gboolean ok = read_wl_paste_files("x-special/gnome-copied-files", probe, &dummy_cut) ||
                  read_wl_paste_files("text/uri-list", probe, &dummy_cut);
    g_ptr_array_free(probe, TRUE);
    return ok;
}

static void paste_into_desktop(DesktopApp *app) {
    GPtrArray *sources = g_ptr_array_new_with_free_func(g_free);
    gboolean is_cut = FALSE;

    if (!read_wl_paste_files("x-special/gnome-copied-files", sources, &is_cut) &&
        !read_wl_paste_files("text/uri-list", sources, &is_cut)) {
        for (guint i = 0; i < app->clip_paths->len; ++i) {
            const char *p = (const char *)g_ptr_array_index(app->clip_paths, i);
            if (p && g_file_test(p, G_FILE_TEST_EXISTS)) {
                g_ptr_array_add(sources, g_strdup(p));
            }
        }
        is_cut = app->clip_is_cut;
    }

    if (sources->len == 0) {
        g_ptr_array_free(sources, TRUE);
        return;
    }

    for (guint i = 0; i < sources->len; ++i) {
        const char *src = (const char *)g_ptr_array_index(sources, i);
        gchar *src_dir = g_path_get_dirname(src);
        gboolean same_dir = (strcmp(src_dir, app->desktop_dir) == 0);
        g_free(src_dir);

        if (is_cut && same_dir) continue;

        gchar *dst = unique_dest_path(app->desktop_dir, src);
        gchar *argv_cp[] = {"cp", "-a", "--", (gchar *)src, dst, NULL};
        gchar *argv_mv[] = {"mv", "--", (gchar *)src, dst, NULL};
        gint exit_st = 1;
        g_spawn_sync(NULL, is_cut ? argv_mv : argv_cp, NULL, G_SPAWN_SEARCH_PATH,
                     NULL, NULL, NULL, NULL, &exit_st, NULL);
        g_free(dst);
    }

    if (is_cut) {
        g_ptr_array_set_size(app->clip_paths, 0);
        app->clip_is_cut = FALSE;
    }
    g_ptr_array_free(sources, TRUE);
    reload_desktop_icons(app);
}

static void rename_selected_item(DesktopApp *app) {
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len != 1) {
        g_ptr_array_free(paths, TRUE);
        return;
    }
    const char *old_path = (const char *)g_ptr_array_index(paths, 0);
    gboolean is_desktop = ends_with_ci(old_path, ".desktop");

    gchar *initial = NULL;
    if (is_desktop) {
        GKeyFile *kf = g_key_file_new();
        if (g_key_file_load_from_file(kf, old_path, G_KEY_FILE_NONE, NULL)) {
            initial = g_key_file_get_string(kf, "Desktop Entry", "Name", NULL);
        }
        g_key_file_unref(kf);
    }
    if (!initial || !initial[0]) {
        g_free(initial);
        initial = g_path_get_basename(old_path);
    }

    GtkWidget *dlg = gtk_dialog_new_with_buttons(
        "Rename Item",
        GTK_WINDOW(app->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        "_Cancel", GTK_RESPONSE_CANCEL,
        "_Rename", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(dlg), GTK_RESPONSE_ACCEPT);

    GtkWidget *area = gtk_dialog_get_content_area(GTK_DIALOG(dlg));
    gtk_container_set_border_width(GTK_CONTAINER(area), 12);
    GtkWidget *entry = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(entry), initial);
    gtk_entry_set_activates_default(GTK_ENTRY(entry), TRUE);
    gtk_widget_set_size_request(entry, 300, -1);
    gtk_box_pack_start(GTK_BOX(area), entry, FALSE, FALSE, 4);
    gtk_widget_show_all(dlg);

    if (gtk_dialog_run(GTK_DIALOG(dlg)) == GTK_RESPONSE_ACCEPT) {
        const char *raw = gtk_entry_get_text(GTK_ENTRY(entry));
        gchar *clean = g_strstrip(g_strdup(raw ? raw : ""));
        if (clean[0] && strchr(clean, '/') == NULL && strcmp(clean, initial) != 0) {
            if (is_desktop) {
                GKeyFile *kf = g_key_file_new();
                if (g_key_file_load_from_file(kf, old_path, G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS, NULL)) {
                    g_key_file_set_string(kf, "Desktop Entry", "Name", clean);
                    g_key_file_save_to_file(kf, old_path, NULL);
                }
                g_key_file_unref(kf);
            } else {
                gchar *new_path = g_build_filename(app->desktop_dir, clean, NULL);
                if (!g_file_test(new_path, G_FILE_TEST_EXISTS)) {
                    g_rename(old_path, new_path);
                }
                g_free(new_path);
            }
            reload_desktop_icons(app);
        }
        g_free(clean);
    }

    gtk_widget_destroy(dlg);
    g_free(initial);
    g_ptr_array_free(paths, TRUE);
}

static void on_menu_open(GtkMenuItem *item, gpointer data) {
    (void)item;
    open_selected_items((DesktopApp *)data);
}

static void on_menu_cut(GtkMenuItem *item, gpointer data) {
    (void)item;
    copy_or_cut_selected((DesktopApp *)data, TRUE);
}

static void on_menu_copy(GtkMenuItem *item, gpointer data) {
    (void)item;
    copy_or_cut_selected((DesktopApp *)data, FALSE);
}

static void on_menu_copy_path(GtkMenuItem *item, gpointer data) {
    (void)item;
    copy_selected_paths_text((DesktopApp *)data);
}

static void on_menu_paste(GtkMenuItem *item, gpointer data) {
    (void)item;
    paste_into_desktop((DesktopApp *)data);
}

static void on_menu_rename(GtkMenuItem *item, gpointer data) {
    (void)item;
    rename_selected_item((DesktopApp *)data);
}

static void on_menu_trash(GtkMenuItem *item, gpointer data) {
    (void)item;
    trash_selected_items((DesktopApp *)data);
}

static void on_menu_select_all(GtkMenuItem *item, gpointer data) {
    (void)item;
    DesktopApp *app = (DesktopApp *)data;
    gtk_flow_box_select_all(GTK_FLOW_BOX(app->flowbox));
}

static void on_menu_cmd(GtkMenuItem *item, gpointer data) {
    (void)item;
    const char *cmd = (const char *)data;
    if (cmd) run_shell_async(cmd);
}

static GtkWidget *add_menu_item(GtkWidget *menu, const char *label, GCallback cb, gpointer data, gboolean sensitive) {
    GtkWidget *mi = gtk_menu_item_new_with_label(label);
    gtk_widget_set_sensitive(mi, sensitive);
    g_signal_connect(mi, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static void add_separator(GtkWidget *menu) {
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
}

static void on_menu_open_location(GtkMenuItem *item, gpointer data) {
    (void)item;
    DesktopApp *app = (DesktopApp *)data;
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len > 0) {
        const char *p = (const char *)g_ptr_array_index(paths, 0);
        gchar *dir = g_path_get_dirname(p);
        gchar *q = g_shell_quote(dir);
        gchar *cmd = g_strdup_printf("pcmanfm %s", q);
        run_shell_async(cmd);
        g_free(cmd);
        g_free(q);
        g_free(dir);
    }
    g_ptr_array_free(paths, TRUE);
}

static void on_menu_edit_text(GtkMenuItem *item, gpointer data) {
    (void)item;
    DesktopApp *app = (DesktopApp *)data;
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len > 0) {
        const char *p = (const char *)g_ptr_array_index(paths, 0);
        gchar *q = g_shell_quote(p);
        gchar *cmd = g_strdup_printf("mousepad %s", q);
        run_shell_async(cmd);
        g_free(cmd);
        g_free(q);
    }
    g_ptr_array_free(paths, TRUE);
}

static void on_menu_create_shortcut(GtkMenuItem *item, gpointer data) {
    (void)item;
    DesktopApp *app = (DesktopApp *)data;
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len > 0) {
        const char *src = (const char *)g_ptr_array_index(paths, 0);
        gchar *dst = unique_dest_path(app->desktop_dir, src);
        gchar *argv[] = {"cp", "-a", "--", (gchar *)src, dst, NULL};
        gint st = 1;
        g_spawn_sync(NULL, argv, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL, &st, NULL);
        g_free(dst);
        reload_desktop_icons(app);
    }
    g_ptr_array_free(paths, TRUE);
}

static void on_menu_properties(GtkMenuItem *item, gpointer data) {
    (void)item;
    DesktopApp *app = (DesktopApp *)data;
    GPtrArray *paths = collect_selected_paths(app);
    if (paths->len == 0) {
        g_ptr_array_free(paths, TRUE);
        return;
    }
    const char *p = (const char *)g_ptr_array_index(paths, 0);
    gchar *base = g_path_get_basename(p);
    if (strcmp(base, "unicore-files.desktop") == 0) {
        g_free(base);
        g_ptr_array_free(paths, TRUE);
        run_shell_async("/usr/bin/unicore-center --about");
        return;
    }

    GFile *f = g_file_new_for_path(p);
    GFileInfo *fi = g_file_query_info(
        f,
        G_FILE_ATTRIBUTE_STANDARD_SIZE "," G_FILE_ATTRIBUTE_STANDARD_CONTENT_TYPE "," G_FILE_ATTRIBUTE_TIME_MODIFIED,
        G_FILE_QUERY_INFO_NONE, NULL, NULL);
    goffset sz = fi ? g_file_info_get_size(fi) : 0;
    const char *ctype = fi ? g_file_info_get_content_type(fi) : "unknown";
    gchar *dir = g_path_get_dirname(p);
    gchar *msg = g_strdup_printf(
        "Name: %s\nType: %s\nLocation: %s\nSize: %lld bytes",
        base,
        ctype ? ctype : "File",
        dir,
        (long long)sz);

    GtkWidget *dlg = gtk_message_dialog_new(
        GTK_WINDOW(app->window),
        GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT,
        GTK_MESSAGE_INFO,
        GTK_BUTTONS_CLOSE,
        "%s",
        msg);
    gtk_window_set_title(GTK_WINDOW(dlg), "Properties");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    g_free(msg);
    g_free(dir);
    if (fi) g_object_unref(fi);
    g_object_unref(f);
    g_free(base);
    g_ptr_array_free(paths, TRUE);
}

static void on_menu_view_size(GtkMenuItem *item, gpointer data) {
    DesktopApp *app = (DesktopApp *)data;
    int px = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "unicore-px"));
    if (px >= 28 && px <= 72 && app->icon_px != px) {
        app->icon_px = px;
        reload_desktop_icons(app);
    }
}

static void on_menu_sort_mode(GtkMenuItem *item, gpointer data) {
    DesktopApp *app = (DesktopApp *)data;
    int sm = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(item), "unicore-sort"));
    if (sm >= 0 && sm <= 2 && app->sort_mode != sm) {
        app->sort_mode = sm;
        reload_desktop_icons(app);
    }
}

static void show_desktop_context_menu(DesktopApp *app, GdkEventButton *ev, gboolean on_selection) {
    if (!ev || ev->button != 3) return;
    GtkWidget *menu = gtk_menu_new();
    gboolean has_clip = clipboard_has_files(app);

    if (on_selection) {
        GPtrArray *sel = collect_selected_paths(app);
        guint count = sel->len;
        const char *first = (count > 0) ? (const char *)g_ptr_array_index(sel, 0) : "";
        gchar *first_base = (count > 0) ? g_path_get_basename(first) : g_strdup("");
        gboolean is_this_pc = (count == 1 && strcmp(first_base, "unicore-files.desktop") == 0);
        g_free(first_base);
        g_ptr_array_free(sel, TRUE);

        if (is_this_pc) {
            add_menu_item(menu, "Open", G_CALLBACK(on_menu_open), app, TRUE);
            add_menu_item(menu, "Manage", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --devmgr", TRUE);
            add_separator(menu);
            add_menu_item(menu, "Map network drive...", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --tab settings", TRUE);
            add_separator(menu);
            add_menu_item(menu, "Create shortcut", G_CALLBACK(on_menu_create_shortcut), app, TRUE);
            add_menu_item(menu, "Rename", G_CALLBACK(on_menu_rename), app, TRUE);
            add_separator(menu);
            add_menu_item(menu, "Properties", G_CALLBACK(on_menu_properties), app, TRUE);
        } else {
            add_menu_item(menu, "Open", G_CALLBACK(on_menu_open), app, count > 0);
            if (count == 1) {
                add_menu_item(menu, "Open file location", G_CALLBACK(on_menu_open_location), app, TRUE);
                add_menu_item(menu, "Edit in Text Editor", G_CALLBACK(on_menu_edit_text), app, TRUE);
            }
            add_separator(menu);
            add_menu_item(menu, "Copy as path", G_CALLBACK(on_menu_copy_path), app, count > 0);
            add_separator(menu);
            add_menu_item(menu, "Cut", G_CALLBACK(on_menu_cut), app, count > 0);
            add_menu_item(menu, "Copy", G_CALLBACK(on_menu_copy), app, count > 0);
            add_separator(menu);
            if (count == 1) {
                add_menu_item(menu, "Create shortcut", G_CALLBACK(on_menu_create_shortcut), app, TRUE);
            }
            add_menu_item(menu, "Delete", G_CALLBACK(on_menu_trash), app, count > 0);
            if (count == 1) {
                add_menu_item(menu, "Rename", G_CALLBACK(on_menu_rename), app, TRUE);
            }
            add_separator(menu);
            add_menu_item(menu, "Properties", G_CALLBACK(on_menu_properties), app, count == 1);
        }
    } else {
        GtkWidget *view_mi = gtk_menu_item_new_with_label("View");
        GtkWidget *view_sub = gtk_menu_new();
        GtkWidget *v_lg = add_menu_item(view_sub, "Large icons", G_CALLBACK(on_menu_view_size), app, TRUE);
        g_object_set_data(G_OBJECT(v_lg), "unicore-px", GINT_TO_POINTER(60));
        GtkWidget *v_md = add_menu_item(view_sub, "Medium icons", G_CALLBACK(on_menu_view_size), app, TRUE);
        g_object_set_data(G_OBJECT(v_md), "unicore-px", GINT_TO_POINTER(44));
        GtkWidget *v_sm = add_menu_item(view_sub, "Small icons", G_CALLBACK(on_menu_view_size), app, TRUE);
        g_object_set_data(G_OBJECT(v_sm), "unicore-px", GINT_TO_POINTER(32));
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(view_mi), view_sub);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), view_mi);

        GtkWidget *sort_mi = gtk_menu_item_new_with_label("Sort by");
        GtkWidget *sort_sub = gtk_menu_new();
        GtkWidget *s_def = add_menu_item(sort_sub, "Item type (Default)", G_CALLBACK(on_menu_sort_mode), app, TRUE);
        g_object_set_data(G_OBJECT(s_def), "unicore-sort", GINT_TO_POINTER(0));
        GtkWidget *s_nm = add_menu_item(sort_sub, "Name", G_CALLBACK(on_menu_sort_mode), app, TRUE);
        g_object_set_data(G_OBJECT(s_nm), "unicore-sort", GINT_TO_POINTER(1));
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(sort_mi), sort_sub);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), sort_mi);

        add_menu_item(menu, "Refresh", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/libexec/unicore-personalize apply", TRUE);
        add_separator(menu);
        add_menu_item(menu, "Paste", G_CALLBACK(on_menu_paste), app, has_clip);
        add_menu_item(menu, "Open in Terminal", G_CALLBACK(on_menu_cmd), (gpointer)"foot", TRUE);
        add_menu_item(menu, "Select All", G_CALLBACK(on_menu_select_all), app, TRUE);
        add_separator(menu);

        GtkWidget *new_mi = gtk_menu_item_new_with_label("New");
        GtkWidget *new_sub = gtk_menu_new();
        add_menu_item(new_sub, "Folder", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/libexec/unicore-desktop-action new-folder", TRUE);
        add_menu_item(new_sub, "Text Document", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/libexec/unicore-desktop-action new-file", TRUE);
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(new_mi), new_sub);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), new_mi);

        add_separator(menu);
        add_menu_item(menu, "Display settings", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --tab settings:display", TRUE);
        add_menu_item(menu, "Personalize", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --themes", TRUE);

        GtkWidget *more_mi = gtk_menu_item_new_with_label("Show more options");
        GtkWidget *more_sub = gtk_menu_new();
        add_menu_item(more_sub, "Control Panel", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --control-panel", TRUE);
        add_menu_item(more_sub, "UniCore OS Update", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --update", TRUE);
        add_menu_item(more_sub, "About UniCore OS", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --about", TRUE);
        gtk_menu_item_set_submenu(GTK_MENU_ITEM(more_mi), more_sub);
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), more_mi);
    }

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
}

static gboolean on_child_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    DesktopApp *app = (DesktopApp *)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(widget), "unicore-path");
    GtkWidget *parent = gtk_widget_get_parent(widget);
    if (!GTK_IS_FLOW_BOX_CHILD(parent)) return TRUE;

    GtkFlowBoxChild *fc = GTK_FLOW_BOX_CHILD(parent);
    int clicked_idx = find_child_index(app, fc);
    gtk_widget_grab_focus(app->bg_ev);

    if (ev->button == 1 && ev->type == GDK_BUTTON_PRESS) {
        if (ev->state & GDK_CONTROL_MASK) {
            if (gtk_flow_box_child_is_selected(fc)) {
                gtk_flow_box_unselect_child(GTK_FLOW_BOX(app->flowbox), fc);
            } else {
                gtk_flow_box_select_child(GTK_FLOW_BOX(app->flowbox), fc);
            }
        } else if ((ev->state & GDK_SHIFT_MASK) && app->last_clicked_idx >= 0 && clicked_idx >= 0) {
            gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
            select_index_range(app, app->last_clicked_idx, clicked_idx);
        } else {
            gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
            gtk_flow_box_select_child(GTK_FLOW_BOX(app->flowbox), fc);
        }
        if (clicked_idx >= 0) app->last_clicked_idx = clicked_idx;
        return TRUE;
    }

    if (ev->button == 1 && ev->type == GDK_2BUTTON_PRESS && path) {
        open_desktop_path(path);
        return TRUE;
    }

    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        if (!gtk_flow_box_child_is_selected(fc)) {
            gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
            gtk_flow_box_select_child(GTK_FLOW_BOX(app->flowbox), fc);
        }
        if (clicked_idx >= 0) app->last_clicked_idx = clicked_idx;
        show_desktop_context_menu(app, ev, TRUE);
        return TRUE;
    }

    return TRUE;
}

static gboolean on_bg_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    (void)widget;
    DesktopApp *app = (DesktopApp *)data;
    gtk_widget_grab_focus(app->bg_ev);

    if (ev->button == 1 && ev->type == GDK_BUTTON_PRESS) {
        app->drag_ctrl = (ev->state & GDK_CONTROL_MASK) != 0;
        if (!app->drag_ctrl) {
            gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
        }
        app->dragging = TRUE;
        app->marquee_active = FALSE;
        app->drag_start_x = ev->x;
        app->drag_start_y = ev->y;
        app->drag_cur_x = ev->x;
        app->drag_cur_y = ev->y;
        return TRUE;
    }

    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
        show_desktop_context_menu(app, ev, FALSE);
        return TRUE;
    }

    return TRUE;
}

static gboolean on_bg_motion(GtkWidget *widget, GdkEventMotion *ev, gpointer data) {
    (void)widget;
    DesktopApp *app = (DesktopApp *)data;
    if (!app->dragging) return FALSE;

    app->drag_cur_x = ev->x;
    app->drag_cur_y = ev->y;
    if (!app->marquee_active && hypot(ev->x - app->drag_start_x, ev->y - app->drag_start_y) > 4.0) {
        app->marquee_active = TRUE;
    }
    if (!app->marquee_active) return FALSE;

    double rx1 = fmin(app->drag_start_x, app->drag_cur_x);
    double ry1 = fmin(app->drag_start_y, app->drag_cur_y);
    double rx2 = fmax(app->drag_start_x, app->drag_cur_x);
    double ry2 = fmax(app->drag_start_y, app->drag_cur_y);

    if (!app->drag_ctrl) {
        gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
    }

    GList *children = gtk_container_get_children(GTK_CONTAINER(app->flowbox));
    for (GList *l = children; l; l = l->next) {
        if (!GTK_IS_FLOW_BOX_CHILD(l->data)) continue;
        GtkWidget *ch = GTK_WIDGET(l->data);
        GtkAllocation alloc;
        gtk_widget_get_allocation(ch, &alloc);
        gint tx = 0, ty = 0;
        if (gtk_widget_translate_coordinates(ch, app->bg_ev, 0, 0, &tx, &ty)) {
            double cx1 = (double)tx, cy1 = (double)ty;
            double cx2 = cx1 + (double)alloc.width, cy2 = cy1 + (double)alloc.height;
            if (rx1 < cx2 && rx2 > cx1 && ry1 < cy2 && ry2 > cy1) {
                gtk_flow_box_select_child(GTK_FLOW_BOX(app->flowbox), GTK_FLOW_BOX_CHILD(ch));
            }
        }
    }
    g_list_free(children);
    gtk_widget_queue_draw(app->marquee_area);
    return TRUE;
}

static gboolean on_bg_button_release(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    (void)widget;
    DesktopApp *app = (DesktopApp *)data;
    if (ev->button == 1 && app->dragging) {
        app->dragging = FALSE;
        app->marquee_active = FALSE;
        gtk_widget_queue_draw(app->marquee_area);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_marquee_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)widget;
    DesktopApp *app = (DesktopApp *)data;
    if (!app->dragging || !app->marquee_active) return FALSE;

    double x = fmin(app->drag_start_x, app->drag_cur_x);
    double y = fmin(app->drag_start_y, app->drag_cur_y);
    double w = fabs(app->drag_cur_x - app->drag_start_x);
    double h = fabs(app->drag_cur_y - app->drag_start_y);

    cairo_rectangle(cr, x, y, w, h);
    cairo_set_source_rgba(cr, 0.22, 0.74, 0.97, 0.22);
    cairo_fill_preserve(cr);
    cairo_set_source_rgba(cr, 0.98, 0.75, 0.14, 0.85);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
    return FALSE;
}

static gboolean on_window_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)widget;
    DesktopApp *app = (DesktopApp *)data;
    gboolean ctrl = (ev->state & GDK_CONTROL_MASK) != 0;

    if (ctrl && (ev->keyval == GDK_KEY_a || ev->keyval == GDK_KEY_A)) {
        gtk_flow_box_select_all(GTK_FLOW_BOX(app->flowbox));
        return TRUE;
    }
    if (ctrl && (ev->keyval == GDK_KEY_c || ev->keyval == GDK_KEY_C)) {
        copy_or_cut_selected(app, FALSE);
        return TRUE;
    }
    if (ctrl && (ev->keyval == GDK_KEY_x || ev->keyval == GDK_KEY_X)) {
        copy_or_cut_selected(app, TRUE);
        return TRUE;
    }
    if (ctrl && (ev->keyval == GDK_KEY_v || ev->keyval == GDK_KEY_V)) {
        paste_into_desktop(app);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Delete || ev->keyval == GDK_KEY_KP_Delete) {
        trash_selected_items(app);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_F2) {
        rename_selected_item(app);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) {
        open_selected_items(app);
        return TRUE;
    }
    if (ev->keyval == GDK_KEY_Escape) {
        gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
        return TRUE;
    }
    return FALSE;
}

static GdkPixbuf *try_load_scaled_file(const char *path, int px) {
    if (!path || !g_file_test(path, G_FILE_TEST_IS_REGULAR)) return NULL;
    return gdk_pixbuf_new_from_file_at_scale(path, px, px, TRUE, NULL);
}

static GdkPixbuf *try_load_icon_from_dirs(const char *stem, int px) {
    if (!stem || !stem[0]) return NULL;
    static const char *const kSystemDirs[] = {
        "/usr/share/icons/UniCore-Icons/scalable/apps",
        "/usr/share/icons/UniCore-Icons/scalable/places",
        "/usr/share/icons/UniCore-Icons/scalable/devices",
        "/usr/share/icons/hicolor/scalable/apps",
        "/usr/share/icons/hicolor/128x128/apps",
        "/usr/share/icons/hicolor/64x64/apps",
        "/usr/share/icons/hicolor/48x48/apps",
        "/usr/share/icons/Papirus-Dark/64x64/apps",
        "/usr/share/icons/Papirus-Dark/48x48/apps",
        "/usr/share/icons/Papirus-Dark/64x64/places",
        "/usr/share/icons/Papirus-Dark/64x64/devices",
        "/usr/share/icons/Papirus-Dark/64x64/mimetypes",
        "/usr/share/icons/Papirus-Dark/64x64/categories",
        "/usr/share/icons/Papirus-Light/64x64/apps",
        "/usr/share/icons/Papirus-Light/48x48/apps",
        "/data/flatpak/exports/share/icons/hicolor/scalable/apps",
        "/data/flatpak/exports/share/icons/hicolor/128x128/apps",
        "/data/flatpak/exports/share/icons/hicolor/64x64/apps",
        "/usr/share/pixmaps",
    };
    static const char *const kExts[] = {".svg", ".png", ".xpm"};

    for (size_t i = 0; i < sizeof(kSystemDirs) / sizeof(kSystemDirs[0]); ++i) {
        for (size_t e = 0; e < sizeof(kExts) / sizeof(kExts[0]); ++e) {
            char *p = g_strdup_printf("%s/%s%s", kSystemDirs[i], stem, kExts[e]);
            GdkPixbuf *pb = try_load_scaled_file(p, px);
            g_free(p);
            if (pb) return pb;
        }
    }

    const char *home = getenv("HOME");
    if (home && home[0]) {
        static const char *const kUserSub[] = {
            ".local/share/icons/hicolor/scalable/apps",
            ".local/share/icons/hicolor/128x128/apps",
            ".local/share/icons/hicolor/64x64/apps",
            ".local/share/icons/hicolor/48x48/apps",
        };
        for (size_t i = 0; i < sizeof(kUserSub) / sizeof(kUserSub[0]); ++i) {
            for (size_t e = 0; e < 2; ++e) {
                char *p = g_strdup_printf("%s/%s/%s%s", home, kUserSub[i], stem, kExts[e]);
                GdkPixbuf *pb = try_load_scaled_file(p, px);
                g_free(p);
                if (pb) return pb;
            }
        }
    }
    return NULL;
}

static const char *map_semantic_alias(const char *stem) {
    if (!stem || !stem[0]) return NULL;
    if (g_ascii_strcasecmp(stem, "applications-games") == 0) return "unicore-games";
    if (g_ascii_strcasecmp(stem, "chromium") == 0 ||
        g_ascii_strcasecmp(stem, "google-chrome") == 0 ||
        g_ascii_strcasecmp(stem, "com.google.Chrome") == 0 ||
        g_ascii_strcasecmp(stem, "web-browser") == 0) {
        return "unicore-browser";
    }
    if (g_ascii_strcasecmp(stem, "system-file-manager") == 0 ||
        g_ascii_strcasecmp(stem, "inode-directory") == 0) {
        return "folder";
    }
    if (g_ascii_strcasecmp(stem, "utilities-system-monitor") == 0 ||
        g_ascii_strcasecmp(stem, "preferences-desktop") == 0) {
        return "preferences-system";
    }
    if (g_ascii_strcasecmp(stem, "application-x-executable") == 0 ||
        g_ascii_strcasecmp(stem, "system-run") == 0 ||
        g_ascii_strcasecmp(stem, "package-x-generic") == 0) {
        return "unicore-os";
    }
    if (g_ascii_strcasecmp(stem, "media-optical") == 0) return "drive-harddisk";
    return NULL;
}

static GtkWidget *make_icon_image(const char *icon_name, const char *full_path, gboolean is_dir, int px) {
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    GdkPixbuf *pb = NULL;

    if (icon_name && icon_name[0]) {
        gchar *trimmed = g_strstrip(g_strdup(icon_name));
        if (g_path_is_absolute(trimmed)) {
            pb = try_load_scaled_file(trimmed, px);
        }
        gchar *stem = g_path_is_absolute(trimmed) ? g_path_get_basename(trimmed) : g_strdup(trimmed);
        if (ends_with_ci(stem, ".svg") || ends_with_ci(stem, ".png") || ends_with_ci(stem, ".xpm")) {
            char *dot = strrchr(stem, '.');
            if (dot) *dot = '\0';
        }
        if (!pb && stem[0]) {
            pb = try_load_icon_from_dirs(stem, px);
        }
        if (!pb && stem[0]) {
            pb = gtk_icon_theme_load_icon(theme, stem, px, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
        }
        if (!pb) {
            const char *alias = map_semantic_alias(stem);
            if (alias) {
                pb = try_load_icon_from_dirs(alias, px);
            }
        }
        g_free(stem);
        g_free(trimmed);
    }

    if (!pb && is_dir) {
        pb = try_load_icon_from_dirs("folder", px);
        if (!pb) {
            pb = gtk_icon_theme_load_icon(theme, "folder", px, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
        }
    }

    if (!pb && full_path) {
        GFile *f = g_file_new_for_path(full_path);
        GFileInfo *fi = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_ICON, G_FILE_QUERY_INFO_NONE, NULL, NULL);
        if (fi) {
            GIcon *gi = g_file_info_get_icon(fi);
            if (gi) {
                GtkIconInfo *ii = gtk_icon_theme_lookup_by_gicon(theme, gi, px, GTK_ICON_LOOKUP_FORCE_SIZE);
                if (ii) {
                    pb = gtk_icon_info_load_icon(ii, NULL);
                    g_object_unref(ii);
                }
            }
            g_object_unref(fi);
        }
        g_object_unref(f);
    }

    if (!pb) {
        const char *fallback = is_dir ? "folder" : (ends_with_ci(full_path, ".desktop") ? "unicore-os" : "folder-documents");
        pb = try_load_icon_from_dirs(fallback, px);
    }
    if (!pb) {
        pb = try_load_icon_from_dirs("unicore-os", px);
    }

    if (pb) {
        GtkWidget *img = gtk_image_new_from_pixbuf(pb);
        g_object_unref(pb);
        return img;
    }
    return gtk_image_new_from_icon_name(is_dir ? "folder" : "text-x-generic", GTK_ICON_SIZE_DIALOG);
}

typedef struct {
    char *name;
    char *label;
    char *icon;
    char *path;
    gboolean is_dir;
    int sort_rank;
} DesktopEntryItem;

static int cmp_entries(gconstpointer a, gconstpointer b) {
    const DesktopEntryItem *ea = *(const DesktopEntryItem *const *)a;
    const DesktopEntryItem *eb = *(const DesktopEntryItem *const *)b;
    if (ea->sort_rank != eb->sort_rank) return ea->sort_rank - eb->sort_rank;
    return g_ascii_strcasecmp(ea->label, eb->label);
}

static int cmp_entries_name_only(gconstpointer a, gconstpointer b) {
    const DesktopEntryItem *ea = *(const DesktopEntryItem *const *)a;
    const DesktopEntryItem *eb = *(const DesktopEntryItem *const *)b;
    return g_ascii_strcasecmp(ea->label, eb->label);
}

static int desktop_sort_rank(const char *fname, gboolean is_dir) {
    if (strcmp(fname, "unicore-files.desktop") == 0) return 1;
    if (strcmp(fname, "unicore-browser.desktop") == 0) return 2;
    if (strcmp(fname, "unicore-store.desktop") == 0) return 3;
    if (strcmp(fname, "unicore-games.desktop") == 0) return 4;
    if (strcmp(fname, "unicore-center.desktop") == 0) return 5;
    if (strcmp(fname, "unicore-install.desktop") == 0) return 6;
    if (strcmp(fname, "unicore-trash.desktop") == 0) return 99;
    return is_dir ? 20 : 40;
}

static void free_entry(gpointer p) {
    DesktopEntryItem *it = (DesktopEntryItem *)p;
    g_free(it->name);
    g_free(it->label);
    g_free(it->icon);
    g_free(it->path);
    g_free(it);
}

static void reload_desktop_icons(DesktopApp *app) {
    GList *children = gtk_container_get_children(GTK_CONTAINER(app->flowbox));
    for (GList *l = children; l; l = l->next) {
        gtk_widget_destroy(GTK_WIDGET(l->data));
    }
    g_list_free(children);
    app->last_clicked_idx = -1;

    int px = (app->icon_px >= 28 && app->icon_px <= 72) ? app->icon_px : 44;
    int tile_w = px + 44;
    int tile_h = px + 38;

    GDir *dir = g_dir_open(app->desktop_dir, 0, NULL);
    if (!dir) return;

    GPtrArray *items = g_ptr_array_new_with_free_func(free_entry);
    const char *fname;
    while ((fname = g_dir_read_name(dir)) != NULL) {
        if (fname[0] == '.') continue;
        char *full = g_build_filename(app->desktop_dir, fname, NULL);
        gboolean is_dir = g_file_test(full, G_FILE_TEST_IS_DIR);
        char *label = NULL;
        char *icon = NULL;

        if (ends_with_ci(fname, ".desktop")) {
            GKeyFile *kf = g_key_file_new();
            if (g_key_file_load_from_file(kf, full, G_KEY_FILE_NONE, NULL)) {
                label = g_key_file_get_string(kf, "Desktop Entry", "Name", NULL);
                icon = g_key_file_get_string(kf, "Desktop Entry", "Icon", NULL);
            }
            g_key_file_unref(kf);
        }
        if (!label || !label[0]) {
            g_free(label);
            label = g_strdup(fname);
        }

        DesktopEntryItem *it = g_new0(DesktopEntryItem, 1);
        it->name = g_strdup(fname);
        it->label = label;
        it->icon = icon;
        it->path = full;
        it->is_dir = is_dir;
        it->sort_rank = desktop_sort_rank(fname, is_dir);
        g_ptr_array_add(items, it);
    }
    g_dir_close(dir);

    g_ptr_array_sort(items, app->sort_mode == 1 ? cmp_entries_name_only : cmp_entries);

    for (guint i = 0; i < items->len; ++i) {
        DesktopEntryItem *it = (DesktopEntryItem *)g_ptr_array_index(items, i);

        GtkWidget *evbox = gtk_event_box_new();
        gtk_event_box_set_visible_window(GTK_EVENT_BOX(evbox), FALSE);
        gtk_widget_set_size_request(evbox, tile_w, tile_h);
        gtk_style_context_add_class(gtk_widget_get_style_context(evbox), "unicore-icon-tile");
        g_object_set_data_full(G_OBJECT(evbox), "unicore-path", g_strdup(it->path), g_free);
        g_signal_connect(evbox, "button-press-event", G_CALLBACK(on_child_button_press), app);

        GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_widget_set_halign(vbox, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(vbox, GTK_ALIGN_START);
        gtk_container_set_border_width(GTK_CONTAINER(vbox), 4);

        GtkWidget *img = make_icon_image(it->icon, it->path, it->is_dir, px);
        gtk_widget_set_halign(img, GTK_ALIGN_CENTER);

        GtkWidget *lbl = gtk_label_new(it->label);
        gtk_label_set_justify(GTK_LABEL(lbl), GTK_JUSTIFY_CENTER);
        gtk_label_set_line_wrap(GTK_LABEL(lbl), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(lbl), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_lines(GTK_LABEL(lbl), 2);
        gtk_label_set_ellipsize(GTK_LABEL(lbl), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(lbl), 13);
        gtk_widget_set_halign(lbl, GTK_ALIGN_CENTER);
        gtk_style_context_add_class(gtk_widget_get_style_context(lbl), "unicore-icon-label");

        gtk_box_pack_start(GTK_BOX(vbox), img, FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(vbox), lbl, FALSE, FALSE, 0);
        gtk_container_add(GTK_CONTAINER(evbox), vbox);
        gtk_container_add(GTK_CONTAINER(app->flowbox), evbox);
    }

    g_ptr_array_free(items, TRUE);
    gtk_widget_show_all(app->flowbox);
    gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
}

static gboolean debounced_reload(gpointer data) {
    DesktopApp *app = (DesktopApp *)data;
    app->reload_timer_id = 0;
    reload_desktop_icons(app);
    return G_SOURCE_REMOVE;
}

static void on_dir_changed(GFileMonitor *m, GFile *f, GFile *other, GFileMonitorEvent ev, gpointer data) {
    (void)m; (void)f; (void)other; (void)ev;
    DesktopApp *app = (DesktopApp *)data;
    if (app->reload_timer_id) {
        g_source_remove(app->reload_timer_id);
    }
    app->reload_timer_id = g_timeout_add(250, debounced_reload, app);
}

static gboolean on_window_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)widget; (void)data;
    cairo_save(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.0);
    cairo_paint(cr);
    cairo_restore(cr);
    return FALSE;
}

static void on_child_activated(GtkFlowBox *box, GtkFlowBoxChild *child, gpointer data) {
    (void)box; (void)data;
    const char *path = path_from_flow_child(child);
    if (path) open_desktop_path(path);
}

static gboolean clear_initial_selection(gpointer data) {
    DesktopApp *app = (DesktopApp *)data;
    if (app && app->flowbox) {
        gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
    }
    return G_SOURCE_REMOVE;
}

static void enforce_single_instance(void) {
    const char *rt = getenv("XDG_RUNTIME_DIR");
    if (!rt || !rt[0]) rt = "/tmp";
    char *pid_path = g_build_filename(rt, "unicore-desktop-icons.pid", NULL);
    FILE *rf = fopen(pid_path, "r");
    if (rf) {
        long old_pid = 0;
        if (fscanf(rf, "%ld", &old_pid) == 1 && old_pid > 1 && old_pid != (long)getpid()) {
            kill((pid_t)old_pid, SIGTERM);
            struct timespec ts = {0, 150000000L};
            nanosleep(&ts, NULL);
        }
        fclose(rf);
    }
    FILE *wf = fopen(pid_path, "w");
    if (wf) {
        fprintf(wf, "%ld\n", (long)getpid());
        fclose(wf);
    }
    g_free(pid_path);
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--check") == 0) {
            printf("{\"desktop_icons\":\"ok\",\"os\":\"UniCore OS\",\"layer_shell\":\"%u.%u.%u\"}\n",
                   gtk_layer_get_major_version(),
                   gtk_layer_get_minor_version(),
                   gtk_layer_get_micro_version());
            return 0;
        }
    }

    setenv("GDK_BACKEND", "wayland", 0);
    enforce_single_instance();

    gtk_init(&argc, &argv);

    if (!gtk_layer_is_supported()) {
        fprintf(stderr, "unicore-desktop-icons: wlr-layer-shell not available, exiting cleanly.\n");
        return 0;
    }

    DesktopApp app = {0};
    app.last_clicked_idx = -1;
    app.icon_px = 44;
    app.sort_mode = 0;
    app.clip_paths = g_ptr_array_new_with_free_func(g_free);
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/home/unicore";
    app.desktop_dir = g_build_filename(home, "Desktop", NULL);
    g_mkdir_with_parents(app.desktop_dir, 0755);

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "UniCore Desktop");
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_accept_focus(GTK_WINDOW(app.window), TRUE);
    gtk_window_set_focus_on_map(GTK_WINDOW(app.window), FALSE);
    gtk_widget_set_app_paintable(app.window, TRUE);
    gtk_widget_add_events(app.window,
                          GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK |
                          GDK_POINTER_MOTION_MASK | GDK_KEY_PRESS_MASK);

    GdkScreen *screen = gtk_widget_get_screen(app.window);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) {
        gtk_widget_set_visual(app.window, visual);
    }
    g_signal_connect(app.window, "draw", G_CALLBACK(on_window_draw), NULL);
    g_signal_connect(app.window, "key-press-event", G_CALLBACK(on_window_key_press), &app);

    gtk_layer_init_for_window(GTK_WINDOW(app.window));
    gtk_layer_set_layer(GTK_WINDOW(app.window), GTK_LAYER_SHELL_LAYER_BOTTOM);
    gtk_layer_set_namespace(GTK_WINDOW(app.window), "unicore-desktop");
    gtk_layer_set_exclusive_zone(GTK_WINDOW(app.window), 0);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(app.window), GTK_LAYER_SHELL_KEYBOARD_MODE_ON_DEMAND);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_TOP, 0);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_LEFT, 0);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_RIGHT, 0);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_BOTTOM, 48);

    static const char *kCss =
        "window, window.background { background-color: transparent; background-image: none; }\n"
        "flowbox { background: transparent; }\n"
        "flowboxchild { border-radius: 10px; padding: 2px; background: transparent; transition: background 120ms ease; }\n"
        "flowboxchild:hover { background: rgba(255, 255, 255, 0.14); }\n"
        "flowboxchild:selected { background: rgba(16, 185, 129, 0.28); border: 1px solid rgba(251, 191, 36, 0.72); }\n"
        ".unicore-icon-label { color: #ffffff; font-family: \"Carlito\", \"Liberation Sans\", sans-serif; font-size: 11.5px; font-weight: 600; text-shadow: 0 1px 3px rgba(0,0,0,0.95), 0 0 6px rgba(0,0,0,0.72); }\n";

    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, kCss, -1, NULL);
    gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);

    app.bg_ev = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(app.bg_ev), FALSE);
    gtk_widget_set_can_focus(app.bg_ev, TRUE);
    gtk_widget_add_events(app.bg_ev, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    gtk_widget_set_hexpand(app.bg_ev, TRUE);
    gtk_widget_set_vexpand(app.bg_ev, TRUE);
    gtk_container_set_border_width(GTK_CONTAINER(app.bg_ev), 14);
    g_signal_connect(app.bg_ev, "button-press-event", G_CALLBACK(on_bg_button_press), &app);
    g_signal_connect(app.bg_ev, "motion-notify-event", G_CALLBACK(on_bg_motion), &app);
    g_signal_connect(app.bg_ev, "button-release-event", G_CALLBACK(on_bg_button_release), &app);

    app.flowbox = gtk_flow_box_new();
    gtk_orientable_set_orientation(GTK_ORIENTABLE(app.flowbox), GTK_ORIENTATION_VERTICAL);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app.flowbox), TRUE);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app.flowbox), GTK_SELECTION_MULTIPLE);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(app.flowbox), FALSE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app.flowbox), 6);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app.flowbox), 8);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app.flowbox), 7);
    gtk_widget_set_halign(app.flowbox, GTK_ALIGN_START);
    gtk_widget_set_valign(app.flowbox, GTK_ALIGN_START);
    g_signal_connect(app.flowbox, "child-activated", G_CALLBACK(on_child_activated), &app);

    gtk_container_add(GTK_CONTAINER(app.bg_ev), app.flowbox);

    app.overlay = gtk_overlay_new();
    gtk_container_add(GTK_CONTAINER(app.overlay), app.bg_ev);

    app.marquee_area = gtk_drawing_area_new();
    gtk_widget_set_hexpand(app.marquee_area, TRUE);
    gtk_widget_set_vexpand(app.marquee_area, TRUE);
    g_signal_connect(app.marquee_area, "draw", G_CALLBACK(on_marquee_draw), &app);
    gtk_overlay_add_overlay(GTK_OVERLAY(app.overlay), app.marquee_area);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(app.overlay), app.marquee_area, TRUE);

    gtk_container_add(GTK_CONTAINER(app.window), app.overlay);

    reload_desktop_icons(&app);

    GFile *dir_file = g_file_new_for_path(app.desktop_dir);
    app.monitor = g_file_monitor_directory(dir_file, G_FILE_MONITOR_NONE, NULL, NULL);
    g_object_unref(dir_file);
    if (app.monitor) {
        g_signal_connect(app.monitor, "changed", G_CALLBACK(on_dir_changed), &app);
    }

    g_signal_connect(app.window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    gtk_widget_show_all(app.window);
    g_idle_add(clear_initial_selection, &app);
    gtk_main();

    if (app.monitor) g_object_unref(app.monitor);
    g_ptr_array_free(app.clip_paths, TRUE);
    g_free(app.desktop_dir);
    return 0;
}
