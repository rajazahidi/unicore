/*
 * UniCore OS Native Wayland Desktop Icons Surface (/usr/libexec/unicore-desktop-icons)
 * Developed by Raja Zahidi bin Raja Abdullah <rajazahidi@aol.com>
 *
 * Uses GTK3 + gtk-layer-shell strictly on GTK_LAYER_SHELL_LAYER_BOTTOM so desktop
 * shortcuts always stay beneath application windows over the swaybg wallpaper.
 * Watches ~/Desktop live via GFileMonitor, supports double-click open/launch,
 * single-click frosted emerald-gold selection, and clean consumer right-click context menus.
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <gtk/gtk.h>
#include <gtk-layer-shell/gtk-layer-shell.h>
#include <gio/gio.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    GtkWidget *window;
    GtkWidget *flowbox;
    char *desktop_dir;
    GFileMonitor *monitor;
    guint reload_timer_id;
} DesktopApp;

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

static void on_menu_open(GtkMenuItem *item, gpointer data) {
    (void)item;
    const char *path = (const char *)g_object_get_data(G_OBJECT(item), "unicore-path");
    (void)data;
    if (path) open_desktop_path(path);
}

static void on_menu_copy_path(GtkMenuItem *item, gpointer data) {
    (void)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(item), "unicore-path");
    if (!path) return;
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    gtk_clipboard_set_text(cb, path, -1);
}

static void on_menu_trash(GtkMenuItem *item, gpointer data) {
    (void)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(item), "unicore-path");
    if (!path) return;
    GFile *f = g_file_new_for_path(path);
    g_file_trash(f, NULL, NULL);
    g_object_unref(f);
}

static void on_menu_cmd(GtkMenuItem *item, gpointer data) {
    (void)item;
    const char *cmd = (const char *)data;
    if (cmd) run_shell_async(cmd);
}

static GtkWidget *add_menu_item(GtkWidget *menu, const char *label, GCallback cb, gpointer data, const char *path_tag) {
    GtkWidget *mi = gtk_menu_item_new_with_label(label);
    if (path_tag) {
        g_object_set_data_full(G_OBJECT(mi), "unicore-path", g_strdup(path_tag), g_free);
    }
    g_signal_connect(mi, "activate", cb, data);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    return mi;
}

static void add_separator(GtkWidget *menu) {
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
}

static void show_desktop_context_menu(DesktopApp *app, GdkEventButton *ev, const char *selected_path) {
    (void)app;
    GtkWidget *menu = gtk_menu_new();
    if (selected_path && selected_path[0]) {
        add_menu_item(menu, "Open", G_CALLBACK(on_menu_open), NULL, selected_path);
        add_menu_item(menu, "Copy Path", G_CALLBACK(on_menu_copy_path), NULL, selected_path);
        add_separator(menu);
        add_menu_item(menu, "Move to Trash", G_CALLBACK(on_menu_trash), NULL, selected_path);
        add_separator(menu);
    }
    add_menu_item(menu, "New Folder", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/libexec/unicore-desktop-action new-folder", NULL);
    add_menu_item(menu, "New Text Document", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/libexec/unicore-desktop-action new-file", NULL);
    add_separator(menu);
    add_menu_item(menu, "Wallpapers & Screensavers", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --themes", NULL);
    add_menu_item(menu, "Display Settings", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --tab settings:display", NULL);
    add_menu_item(menu, "Control Panel", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --control-panel", NULL);
    add_menu_item(menu, "UniCore OS Update", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --update", NULL);
    add_menu_item(menu, "About UniCore OS", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/bin/unicore-center --about", NULL);
    add_separator(menu);
    add_menu_item(menu, "Open Terminal", G_CALLBACK(on_menu_cmd), (gpointer)"foot", NULL);
    add_menu_item(menu, "Refresh Desktop", G_CALLBACK(on_menu_cmd), (gpointer)"/usr/libexec/unicore-personalize apply", NULL);

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), (const GdkEvent *)ev);
}

static gboolean on_child_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    DesktopApp *app = (DesktopApp *)data;
    const char *path = (const char *)g_object_get_data(G_OBJECT(widget), "unicore-path");

    GtkWidget *parent = gtk_widget_get_parent(widget);
    if (GTK_IS_FLOW_BOX_CHILD(parent)) {
        gtk_flow_box_select_child(GTK_FLOW_BOX(app->flowbox), GTK_FLOW_BOX_CHILD(parent));
    }

    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        show_desktop_context_menu(app, ev, path);
        return TRUE;
    }
    if (ev->button == 1 && ev->type == GDK_2BUTTON_PRESS && path) {
        open_desktop_path(path);
        return TRUE;
    }
    return FALSE;
}

static gboolean on_bg_button_press(GtkWidget *widget, GdkEventButton *ev, gpointer data) {
    (void)widget;
    DesktopApp *app = (DesktopApp *)data;
    if (ev->button == 1 && ev->type == GDK_BUTTON_PRESS) {
        gtk_flow_box_unselect_all(GTK_FLOW_BOX(app->flowbox));
        return FALSE;
    }
    if (ev->button == 3 && ev->type == GDK_BUTTON_PRESS) {
        show_desktop_context_menu(app, ev, NULL);
        return TRUE;
    }
    return FALSE;
}

static GdkPixbuf *try_load_unicore_svg(const char *icon_name) {
    if (!icon_name || !icon_name[0]) return NULL;
    static const char *const kRoots[] = {
        "/usr/share/icons/UniCore-Icons/scalable/apps",
        "/usr/share/icons/UniCore-Icons/scalable/places",
        "/usr/share/icons/UniCore-Icons/scalable/devices",
        "/usr/share/icons/hicolor/scalable/apps",
    };
    for (size_t i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); ++i) {
        char *svg_path = g_strdup_printf("%s/%s.svg", kRoots[i], icon_name);
        GdkPixbuf *pb = NULL;
        if (g_file_test(svg_path, G_FILE_TEST_IS_REGULAR)) {
            pb = gdk_pixbuf_new_from_file_at_scale(svg_path, 44, 44, TRUE, NULL);
        }
        g_free(svg_path);
        if (pb) return pb;
    }
    return NULL;
}

static GtkWidget *make_icon_image(const char *icon_name, const char *full_path, gboolean is_dir) {
    GtkIconTheme *theme = gtk_icon_theme_get_default();
    GdkPixbuf *pb = NULL;

    if (icon_name && icon_name[0]) {
        if (g_path_is_absolute(icon_name) && g_file_test(icon_name, G_FILE_TEST_IS_REGULAR)) {
            pb = gdk_pixbuf_new_from_file_at_scale(icon_name, 44, 44, TRUE, NULL);
        } else {
            pb = try_load_unicore_svg(icon_name);
            if (!pb) {
                pb = gtk_icon_theme_load_icon(theme, icon_name, 44, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
            }
        }
    }
    if (!pb && is_dir) {
        pb = try_load_unicore_svg("folder");
        if (!pb) {
            pb = gtk_icon_theme_load_icon(theme, "folder", 44, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
        }
    }
    if (!pb && full_path) {
        GFile *f = g_file_new_for_path(full_path);
        GFileInfo *fi = g_file_query_info(f, G_FILE_ATTRIBUTE_STANDARD_ICON, G_FILE_QUERY_INFO_NONE, NULL, NULL);
        if (fi) {
            GIcon *gi = g_file_info_get_icon(fi);
            if (gi) {
                GtkIconInfo *ii = gtk_icon_theme_lookup_by_gicon(theme, gi, 44, GTK_ICON_LOOKUP_FORCE_SIZE);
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
        pb = gtk_icon_theme_load_icon(theme, "application-x-executable", 44, GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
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

    g_ptr_array_sort(items, cmp_entries);

    for (guint i = 0; i < items->len; ++i) {
        DesktopEntryItem *it = (DesktopEntryItem *)g_ptr_array_index(items, i);

        GtkWidget *evbox = gtk_event_box_new();
        gtk_event_box_set_visible_window(GTK_EVENT_BOX(evbox), FALSE);
        gtk_widget_set_size_request(evbox, 88, 82);
        gtk_style_context_add_class(gtk_widget_get_style_context(evbox), "unicore-icon-tile");
        g_object_set_data_full(G_OBJECT(evbox), "unicore-path", g_strdup(it->path), g_free);
        g_signal_connect(evbox, "button-press-event", G_CALLBACK(on_child_button_press), app);

        GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        gtk_widget_set_halign(vbox, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(vbox, GTK_ALIGN_START);
        gtk_container_set_border_width(GTK_CONTAINER(vbox), 4);

        GtkWidget *img = make_icon_image(it->icon, it->path, it->is_dir);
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
    GtkWidget *inner = gtk_bin_get_child(GTK_BIN(child));
    if (!inner) return;
    const char *path = (const char *)g_object_get_data(G_OBJECT(inner), "unicore-path");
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
    const char *home = getenv("HOME");
    if (!home || !home[0]) home = "/home/unicore";
    app.desktop_dir = g_build_filename(home, "Desktop", NULL);
    g_mkdir_with_parents(app.desktop_dir, 0755);

    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "UniCore Desktop");
    gtk_window_set_decorated(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_accept_focus(GTK_WINDOW(app.window), FALSE);
    gtk_window_set_focus_on_map(GTK_WINDOW(app.window), FALSE);
    gtk_widget_set_app_paintable(app.window, TRUE);

    GdkScreen *screen = gtk_widget_get_screen(app.window);
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) {
        gtk_widget_set_visual(app.window, visual);
    }
    g_signal_connect(app.window, "draw", G_CALLBACK(on_window_draw), NULL);

    gtk_layer_init_for_window(GTK_WINDOW(app.window));
    gtk_layer_set_layer(GTK_WINDOW(app.window), GTK_LAYER_SHELL_LAYER_BOTTOM);
    gtk_layer_set_namespace(GTK_WINDOW(app.window), "unicore-desktop");
    gtk_layer_set_exclusive_zone(GTK_WINDOW(app.window), 0);
    gtk_layer_set_keyboard_mode(GTK_WINDOW(app.window), GTK_LAYER_SHELL_KEYBOARD_MODE_NONE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_TOP, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_LEFT, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_TOP, 14);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_LEFT, 14);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_RIGHT, 14);
    gtk_layer_set_margin(GTK_WINDOW(app.window), GTK_LAYER_SHELL_EDGE_BOTTOM, 58);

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

    GtkWidget *bg_ev = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(bg_ev), FALSE);
    gtk_widget_add_events(bg_ev, GDK_BUTTON_PRESS_MASK);
    gtk_widget_set_hexpand(bg_ev, TRUE);
    gtk_widget_set_vexpand(bg_ev, TRUE);
    g_signal_connect(bg_ev, "button-press-event", G_CALLBACK(on_bg_button_press), &app);

    app.flowbox = gtk_flow_box_new();
    gtk_orientable_set_orientation(GTK_ORIENTABLE(app.flowbox), GTK_ORIENTATION_VERTICAL);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(app.flowbox), TRUE);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(app.flowbox), GTK_SELECTION_SINGLE);
    gtk_flow_box_set_activate_on_single_click(GTK_FLOW_BOX(app.flowbox), FALSE);
    gtk_flow_box_set_row_spacing(GTK_FLOW_BOX(app.flowbox), 6);
    gtk_flow_box_set_column_spacing(GTK_FLOW_BOX(app.flowbox), 8);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(app.flowbox), 7);
    gtk_widget_set_halign(app.flowbox, GTK_ALIGN_START);
    gtk_widget_set_valign(app.flowbox, GTK_ALIGN_START);
    g_signal_connect(app.flowbox, "child-activated", G_CALLBACK(on_child_activated), &app);

    gtk_container_add(GTK_CONTAINER(bg_ev), app.flowbox);
    gtk_container_add(GTK_CONTAINER(app.window), bg_ev);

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
    g_free(app.desktop_dir);
    return 0;
}
