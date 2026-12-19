#include "app.h"
#include "brand_header.h"
#include "core.h"
#include "db.h"
#include "profile_menu.h"
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <json-glib/json-glib.h>
#include <curl/curl.h>
#include <windows.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIDEBAR_W 260
#define NAV_ICON 32
#define KPI_BADGE 64
#define KPI_ICON 40
#define HERO_ICON 88
#define CARD_RADIUS 14
#define APP_VERSION "1.0.0"

typedef struct {
    GtkWidget *window;
    GtkWidget *stack;
    GtkWidget *household_list;
    GtkWidget *reading_list;
    GtkWidget *bill_list;
    GtkWidget *alert_list;
    GtkWidget *household_search;
    GtkWidget *reading_search;
    GtkWidget *bill_search;
    GtkWidget *dashboard_cards[6];
    GtkWidget *dashboard_chart;
    GtkWidget *dashboard_donut;
    GtkWidget *dashboard_donut_labels[3];
    GtkWidget *dashboard_current_label;
    GtkWidget *analytics_chart;
    GtkWidget *household_combo;
    GtkWidget *bill_household_combo;
    GtkWidget *reading_month;
    GtkWidget *reading_year;
    GtkWidget *reading_current;
    GtkWidget *reading_previous;
    GtkWidget *reading_previous_hint;
    GtkWidget *reading_error;
    GtkWidget *bill_month;
    GtkWidget *bill_year;
    GtkWidget *report_month;
    GtkWidget *report_year;
    GtkWidget *setting_tier1;
    GtkWidget *setting_tier2;
    GtkWidget *setting_tier3;
    GtkWidget *setting_limit1;
    GtkWidget *setting_limit2;
    GtkWidget *setting_threshold;
    GtkWidget *status_label;
    GtkWidget *page_title;
    GtkWidget *top_search;
    GtkWidget *nav_buttons[8];
    GtkWidget *alert_dot;
    GtkWidget *alert_count_label;
    GtkWidget *root_stack;
    GtkWidget *login_username;
    GtkWidget *login_password;
    GtkWidget *login_error;
    GtkWidget *google_error;
    GtkWidget *login_button;
    GtkWidget *login_spinner;
    GtkWidget *login_view_stack;
    GtkWidget *signup_name;
    GtkWidget *signup_email;
    GtkWidget *signup_password;
    GtkWidget *signup_confirm;
    GtkWidget *signup_error;
    GtkWidget *signup_google_error;
    GtkWidget *signup_button;
    GtkWidget *google_button;
    GtkWidget *google_spinner;
    GtkWidget *google_cancel_button;
    GCancellable *google_cancellable;
    guint google_timeout_id;
    gboolean google_timed_out;
    gboolean login_in_progress;
    ProfileMenu *profile_menu;
    User current_user;
    GtkWidget *settings_currency;
    GtkWidget *settings_decimals;
    GtkWidget *settings_date_format;
    GtkWidget *settings_unit;
    GtkWidget *settings_language;
    GtkWidget *account_name;
    GtkWidget *account_email;
    GtkWidget *account_method;
    GtkWidget *settings_stack;
    GtkWidget *account_current_password;
    GtkWidget *account_new_password;
    GtkWidget *account_confirm_password;
    int chart_year;
} AppState;

typedef struct {
    GMainLoop *loop;
    int response;
} DialogRunData;

typedef struct {
    char *client_id;
    char *client_secret;
    char *auth_uri;
    char *token_uri;
} GoogleOAuthConfig;

typedef struct {
    char *google_id;
    char *email;
    char *name;
    char *avatar_url;
    GdkPixbuf *avatar_pixbuf;
} GoogleProfile;

static char *install_dir;
static char *app_data_dir;
static char *database_path;
static char *backups_dir;
static char *exports_dir;
static char *google_oauth_path;

typedef struct {
    AppState *state;
    char *username;
    char *password;
} LoginRequest;

static void refresh_dashboard(AppState *state);
static GtkWidget *make_label(const char *text, const char *css);
static double monthly_value_for(int year, int month);
static void on_nav(GtkButton *button, AppState *state);
static void on_logout(GtkButton *button, AppState *state);

static void on_dialog_button(GtkButton *button, DialogRunData *data) {
    data->response = GPOINTER_TO_INT(
        g_object_get_data(G_OBJECT(button), "dialog-response"));
    g_main_loop_quit(data->loop);
}

static GtkWindow *make_dialog_window(GtkWindow *parent, const char *title,
                                     GtkWidget *content, const char *ok_label,
                                     int ok_response, const char *cancel_label,
                                     int cancel_response,
                                     GtkWidget **ok_button,
                                     GtkWidget **cancel_button) {
    GtkWindow *dialog = GTK_WINDOW(gtk_window_new());
    gtk_window_set_title(dialog, title);
    gtk_window_set_transient_for(dialog, parent);
    gtk_window_set_modal(dialog, TRUE);
    gtk_window_set_resizable(dialog, FALSE);
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_start(root, 20);
    gtk_widget_set_margin_end(root, 20);
    gtk_widget_set_margin_top(root, 20);
    gtk_widget_set_margin_bottom(root, 20);
    gtk_box_append(GTK_BOX(root), content);
    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(actions, GTK_ALIGN_END);
    *ok_button = gtk_button_new_with_label(ok_label);
    g_object_set_data(G_OBJECT(*ok_button), "dialog-response",
                      GINT_TO_POINTER(ok_response));
    gtk_box_append(GTK_BOX(actions), *ok_button);
    if (cancel_label) {
        *cancel_button = gtk_button_new_with_label(cancel_label);
        g_object_set_data(G_OBJECT(*cancel_button), "dialog-response",
                          GINT_TO_POINTER(cancel_response));
        gtk_box_append(GTK_BOX(actions), *cancel_button);
    } else *cancel_button = NULL;
    gtk_box_append(GTK_BOX(root), actions);
    gtk_window_set_child(dialog, root);
    return dialog;
}

static int run_window(GtkWindow *dialog, GtkWidget *ok_button,
                      GtkWidget *cancel_button) {
    DialogRunData data = { g_main_loop_new(NULL, FALSE), GTK_RESPONSE_NONE };
    g_signal_connect(ok_button, "clicked", G_CALLBACK(on_dialog_button), &data);
    if (cancel_button)
        g_signal_connect(cancel_button, "clicked",
                         G_CALLBACK(on_dialog_button), &data);
    gtk_window_present(GTK_WINDOW(dialog));
    g_main_loop_run(data.loop);
    g_main_loop_unref(data.loop);
    return data.response;
}

static GtkWidget *make_quick_action(const char *label, const char *css,
                                    const char *icon_name) {
    GtkWidget *button = gtk_button_new();
    gtk_widget_add_css_class(button, "quick-action");
    if (css) gtk_widget_add_css_class(button, css);
    gtk_widget_set_size_request(button, 140, 40);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(row, GTK_ALIGN_CENTER);
    GtkWidget *icon = gtk_image_new_from_icon_name(icon_name);
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 18);
    gtk_box_append(GTK_BOX(row), icon);
    gtk_box_append(GTK_BOX(row), make_label(label, NULL));
    gtk_button_set_child(GTK_BUTTON(button), row);
    return button;
}

static void show_message(GtkWindow *parent, const char *title,
                         const char *message) {
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(content), make_label(title, "section-title"));
    gtk_box_append(GTK_BOX(content), make_label(message, "page-subtitle"));
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        parent, title, content, "OK", GTK_RESPONSE_OK,
        NULL, GTK_RESPONSE_CANCEL, &ok, &cancel);
    run_window(dialog, ok, cancel);
    gtk_window_destroy(dialog);
}

static void show_error(GtkWindow *parent, const char *prefix) {
    char message[512];
    snprintf(message, sizeof(message), "%s: %s", prefix, db_error());
    show_message(parent, "AquaFlow - Error", message);
}

static GtkWidget *make_label(const char *text, const char *css) {
    GtkWidget *label = gtk_label_new(text);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    if (css) gtk_widget_add_css_class(label, css);
    return label;
}

static const char *currency_symbol(const char *currency) {
    if (g_strcmp0(currency, "USD") == 0) return "$";
    if (g_strcmp0(currency, "EUR") == 0) return "EUR";
    if (g_strcmp0(currency, "GBP") == 0) return "GBP";
    if (g_strcmp0(currency, "AED") == 0) return "AED";
    if (g_strcmp0(currency, "PKR") == 0) return "PKR";
    if (g_strcmp0(currency, "INR") == 0) return "INR";
    return "SAR";
}

static char *format_money(double amount) {
    char currency[16] = "SAR";
    char decimals[8] = "2";
    db_setting_get("currency", currency, sizeof(currency));
    db_setting_get("decimal_places", decimals, sizeof(decimals));
    int places = atoi(decimals);
    if (places < 0 || places > 2) places = 2;
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "%%s %%.%df", places);
    return g_strdup_printf(pattern, currency_symbol(currency), amount);
}

static void recolor_alpha_icon(GdkPixbuf *pixbuf, guint8 red,
                               guint8 green, guint8 blue) {
    int width = gdk_pixbuf_get_width(pixbuf);
    int height = gdk_pixbuf_get_height(pixbuf);
    int rowstride = gdk_pixbuf_get_rowstride(pixbuf);
    int channels = gdk_pixbuf_get_n_channels(pixbuf);
    gboolean has_alpha = gdk_pixbuf_get_has_alpha(pixbuf);
    guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);

    if (!has_alpha || channels < 4) return;
    for (int y = 0; y < height; ++y) {
        guchar *row = pixels + y * rowstride;
        for (int x = 0; x < width; ++x) {
            guchar *pixel = row + x * channels;
            if (pixel[3] == 0) continue;
            pixel[0] = red;
            pixel[1] = green;
            pixel[2] = blue;
        }
    }
}

G_GNUC_UNUSED static void recolor_alpha_icon_to_white(GdkPixbuf *pixbuf) {
    recolor_alpha_icon(pixbuf, 255, 255, 255);
}

static char *get_install_dir(void) {
    gunichar2 exe_path[32768];
    DWORD length = GetModuleFileNameW(NULL, (LPWSTR)exe_path,
                                      G_N_ELEMENTS(exe_path));
    if (length == 0 || length >= G_N_ELEMENTS(exe_path)) return NULL;
    char *exe_utf8 = g_utf16_to_utf8(exe_path, (glong)length,
                                     NULL, NULL, NULL);
    if (!exe_utf8) return NULL;
    char *exe_dir = g_path_get_dirname(exe_utf8);
    g_free(exe_utf8);
    char *exe_dir_name = g_path_get_basename(exe_dir);
    gboolean exe_in_bin =
        g_ascii_strcasecmp(exe_dir_name, "bin") == 0;
    g_free(exe_dir_name);
    if (exe_in_bin) {
        char *root_dir = g_path_get_dirname(exe_dir);
        g_free(exe_dir);
        return root_dir;
    }
    return exe_dir;
}

static char *resolve_install_path(const char *relative_path) {
    if (g_path_is_absolute(relative_path)) {
        return g_strdup(relative_path);
    }
    return install_dir
               ? g_build_filename(install_dir, relative_path, NULL)
               : NULL;
}

static gboolean copy_file_if_missing(const char *source_path,
                                    const char *target_path,
                                    GError **error) {
    if (!g_file_test(source_path, G_FILE_TEST_IS_REGULAR) ||
        g_file_test(target_path, G_FILE_TEST_EXISTS))
        return TRUE;
    GFile *source = g_file_new_for_path(source_path);
    GFile *target = g_file_new_for_path(target_path);
    gboolean copied = g_file_copy(source, target, G_FILE_COPY_NONE,
                                  NULL, NULL, NULL, error);
    g_object_unref(source);
    g_object_unref(target);
    return copied;
}

static gboolean initialize_app_paths(GError **error) {
    install_dir = get_install_dir();
    if (!install_dir) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Could not determine AquaFlow's installation directory.");
        return FALSE;
    }
    const char *user_data = g_getenv("APPDATA");
    if (!user_data || !*user_data) user_data = g_get_user_data_dir();
    if (!user_data || !*user_data) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Could not determine the current user's AppData directory.");
        return FALSE;
    }
    app_data_dir = g_build_filename(user_data, "AquaFlow", NULL);
    char *config_dir = g_build_filename(app_data_dir, "config", NULL);
    database_path = g_build_filename(app_data_dir, "aquaflow.db", NULL);
    backups_dir = g_build_filename(app_data_dir, "backups", NULL);
    exports_dir = g_build_filename(app_data_dir, "exports", NULL);
    google_oauth_path =
        g_build_filename(config_dir, "google_oauth.json", NULL);
    const char *directories[] = {
        app_data_dir, config_dir, backups_dir, exports_dir
    };
    for (gsize i = 0; i < G_N_ELEMENTS(directories); ++i) {
        if (g_mkdir_with_parents(directories[i], 0700) != 0) {
            int saved_errno = errno;
            g_set_error(error, G_FILE_ERROR,
                        g_file_error_from_errno(saved_errno),
                        "Could not create AquaFlow data directory '%s': %s",
                        directories[i], g_strerror(saved_errno));
            g_free(config_dir);
            return FALSE;
        }
    }
    g_free(config_dir);

    char *glib_data_dir =
        g_build_filename(g_get_user_data_dir(), "AquaFlow", NULL);
    char *old_database =
        g_build_filename(glib_data_dir, "aquaflow.db", NULL);
    gboolean copied = copy_file_if_missing(old_database, database_path,
                                            error);
    g_free(old_database);
    char *old_oauth =
        g_build_filename(glib_data_dir, "config", "google_oauth.json", NULL);
    if (copied)
        copied = copy_file_if_missing(old_oauth, google_oauth_path, error);
    g_free(old_oauth);
    g_free(glib_data_dir);
    if (!copied) return FALSE;

    char *legacy_database =
        resolve_install_path("database/aquaflow.db");
    copied = copy_file_if_missing(legacy_database, database_path, error);
    g_free(legacy_database);
    if (!copied) return FALSE;

    char *legacy_oauth = resolve_install_path("config/google_oauth.json");
    copied = copy_file_if_missing(legacy_oauth, google_oauth_path, error);
    g_free(legacy_oauth);
    return copied;
}

static gboolean configure_gtk_runtime(GError **error) {
    if (!g_setenv("GTK_DATA_PREFIX", install_dir, TRUE) ||
        !g_setenv("GTK_EXE_PREFIX", install_dir, TRUE)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Could not configure GTK's installation paths.");
        return FALSE;
    }
    char *schemas_dir = g_build_filename(
        install_dir, "share", "glib-2.0", "schemas", NULL);
    char *share_dir = g_build_filename(install_dir, "share", NULL);
    char *pixbuf_dir = g_build_filename(
        install_dir, "lib", "gdk-pixbuf-2.0", "2.10.0", NULL);
    char *pixbuf_loaders = g_build_filename(pixbuf_dir, "loaders", NULL);
    char *pixbuf_cache = g_build_filename(pixbuf_dir, "loaders.cache", NULL);
    char *gio_modules = g_build_filename(
        install_dir, "lib", "gio", "modules", NULL);
    char *fontconfig_dir = g_build_filename(
        install_dir, "etc", "fonts", NULL);
    char *fontconfig_file = g_build_filename(
        fontconfig_dir, "fonts.conf", NULL);

    gboolean ok =
        g_setenv("GSETTINGS_SCHEMA_DIR", schemas_dir, TRUE) &&
        g_setenv("XDG_DATA_DIRS", share_dir, TRUE);
    if (g_file_test(fontconfig_file, G_FILE_TEST_IS_REGULAR)) {
        ok = ok && g_setenv("FONTCONFIG_PATH", fontconfig_dir, TRUE) &&
             g_setenv("FONTCONFIG_FILE", fontconfig_file, TRUE);
    }
    if (g_file_test(pixbuf_loaders, G_FILE_TEST_IS_DIR) &&
        g_file_test(pixbuf_cache, G_FILE_TEST_IS_REGULAR)) {
        ok = ok && g_setenv("GDK_PIXBUF_MODULEDIR", pixbuf_loaders, TRUE) &&
             g_setenv("GDK_PIXBUF_MODULE_FILE", pixbuf_cache, TRUE);
    }
    if (g_file_test(gio_modules, G_FILE_TEST_IS_DIR))
        ok = ok && g_setenv("GIO_MODULE_DIR", gio_modules, TRUE);
    g_free(schemas_dir);
    g_free(share_dir);
    g_free(pixbuf_dir);
    g_free(pixbuf_loaders);
    g_free(pixbuf_cache);
    g_free(gio_modules);
    g_free(fontconfig_dir);
    g_free(fontconfig_file);
    if (!ok) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Could not configure GTK runtime data directories.");
        return FALSE;
    }
    return TRUE;
}

static void report_startup_error(const char *title, const char *message) {
    if (GetConsoleWindow()) {
        fprintf(stderr, "%s: %s\n", title, message);
    } else {
        MessageBoxA(NULL, message, title, MB_OK | MB_ICONERROR);
    }
}

static GdkPixbuf *load_icon_pixbuf(const char *relative_path, int size) {
    char *icon_path = resolve_install_path(relative_path);

    GError *error = NULL;
    GdkPixbuf *pixbuf =
        gdk_pixbuf_new_from_file_at_scale(icon_path, size, size, TRUE, &error);
    if (pixbuf) {
        if (gdk_pixbuf_get_has_alpha(pixbuf)) {
            int width = gdk_pixbuf_get_width(pixbuf);
            int height = gdk_pixbuf_get_height(pixbuf);
            int rowstride = gdk_pixbuf_get_rowstride(pixbuf);
            int channels = gdk_pixbuf_get_n_channels(pixbuf);
            guchar *pixels = gdk_pixbuf_get_pixels(pixbuf);
            int min_x = width, min_y = height;
            int max_x = -1, max_y = -1;
            for (int y = 0; y < height; ++y) {
                guchar *row = pixels + y * rowstride;
                for (int x = 0; x < width; ++x) {
                    guchar *pixel = row + x * channels;
                    if (pixel[3] == 0) continue;
                    if (x < min_x) min_x = x;
                    if (y < min_y) min_y = y;
                    if (x > max_x) max_x = x;
                    if (y > max_y) max_y = y;
                }
            }
            if (max_x >= min_x && max_y >= min_y &&
                (min_x != 0 || min_y != 0 ||
                 max_x != width - 1 || max_y != height - 1)) {
                GdkPixbuf *cropped = gdk_pixbuf_new_subpixbuf(
                    pixbuf, min_x, min_y,
                    max_x - min_x + 1, max_y - min_y + 1);
                g_object_unref(pixbuf);
                pixbuf = cropped;
            }
        }
        g_printerr("Icon loaded: path='%s' exists=yes alpha=%s\n",
                   icon_path,
                   gdk_pixbuf_get_has_alpha(pixbuf) ? "yes" : "no");
        if (!gdk_pixbuf_get_has_alpha(pixbuf)) {
            g_printerr("Icon warning: path='%s' has no alpha channel\n",
                       icon_path);
        }
    } else {
        g_printerr("Icon failed: path='%s' error='%s'\n",
                   icon_path, error ? error->message : "unknown error");
    }
    if (error) {
        g_clear_error(&error);
    }
    g_free(icon_path);
    return pixbuf;
}

static GdkPixbuf *load_kpi_pixbuf(const char *png_path,
                                  const char *svg_path) {
    GdkPixbuf *pixbuf = load_icon_pixbuf(png_path, 80);
    if (!pixbuf) pixbuf = load_icon_pixbuf(svg_path, 80);
    return pixbuf;
}

static GtkWidget *load_icon(const char *icon_path, int size) {
    GdkPixbuf *pixbuf = load_icon_pixbuf(icon_path, size * 2);
    GtkWidget *icon;
    if (pixbuf) {
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        icon = gtk_image_new_from_pixbuf(pixbuf);
        G_GNUC_END_IGNORE_DEPRECATIONS
        g_object_unref(pixbuf);
    } else {
        icon = gtk_image_new_from_icon_name("image-missing");
    }
    gtk_image_set_pixel_size(GTK_IMAGE(icon), size);
    gtk_widget_set_size_request(icon, size, size);
    gtk_widget_set_hexpand(icon, FALSE);
    gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
    return icon;
}

static GtkWidget *load_kpi_icon(const char *png_path,
                                const char *svg_path) {
    GdkPixbuf *pixbuf = load_kpi_pixbuf(png_path, svg_path);
    GtkWidget *icon;
    if (pixbuf) {
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        icon = gtk_image_new_from_pixbuf(pixbuf);
        G_GNUC_END_IGNORE_DEPRECATIONS
        g_object_unref(pixbuf);
    } else {
        icon = gtk_image_new_from_icon_name("image-missing");
    }
    gtk_image_set_pixel_size(GTK_IMAGE(icon), KPI_ICON);
    gtk_widget_set_size_request(icon, KPI_ICON, KPI_ICON);
    gtk_widget_set_hexpand(icon, FALSE);
    gtk_widget_set_halign(icon, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(icon, GTK_ALIGN_CENTER);
    return icon;
}

static void set_icon(GtkWidget *icon, const char *icon_path, int size) {
    GdkPixbuf *pixbuf = load_icon_pixbuf(icon_path, size * 2);
    if (pixbuf) {
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        gtk_image_set_from_pixbuf(GTK_IMAGE(icon), pixbuf);
        G_GNUC_END_IGNORE_DEPRECATIONS
        g_object_unref(pixbuf);
    } else {
        gtk_image_set_from_icon_name(GTK_IMAGE(icon), "image-missing");
    }
}

static GtkWidget *build_kpi_card(const char *title, const char *value,
                                 const char *css, const char *icon_path,
                                 const char *svg_path, const char *badge_css,
                                 const char *caption) {
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(card, "stat-card");
    gtk_widget_set_hexpand(card, TRUE);
    gtk_widget_set_valign(card, GTK_ALIGN_START);
    gtk_widget_set_vexpand(card, FALSE);
    GtkWidget *badge = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(badge, "kpi-badge");
    if (badge_css) gtk_widget_add_css_class(badge, badge_css);
    gtk_widget_set_size_request(badge, KPI_BADGE, KPI_BADGE);
    gtk_widget_set_hexpand(badge, FALSE);
    gtk_widget_set_halign(badge, GTK_ALIGN_START);
    gtk_widget_set_valign(badge, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(badge, FALSE);
    if (icon_path) {
        GtkWidget *icon = load_kpi_icon(icon_path, svg_path);
        gtk_box_append(GTK_BOX(badge), icon);
    }

    GtkWidget *text_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(text_box, FALSE);
    gtk_widget_set_halign(text_box, GTK_ALIGN_START);
    gtk_widget_set_valign(text_box, GTK_ALIGN_START);
    gtk_widget_set_vexpand(text_box, FALSE);
    GtkWidget *title_label = make_label(title, "stat-title");
    GtkWidget *value_label = make_label(value, "stat-value");
    gtk_widget_add_css_class(value_label, css);
    GtkWidget *caption_label = make_label(caption, "stat-caption");
    gtk_widget_set_valign(title_label, GTK_ALIGN_START);
    gtk_widget_set_vexpand(title_label, FALSE);
    gtk_widget_set_valign(value_label, GTK_ALIGN_START);
    gtk_widget_set_vexpand(value_label, FALSE);
    gtk_widget_set_valign(caption_label, GTK_ALIGN_START);
    gtk_widget_set_vexpand(caption_label, FALSE);
    gtk_widget_set_margin_top(value_label, 0);
    gtk_widget_set_margin_bottom(value_label, 0);
    gtk_box_append(GTK_BOX(text_box), title_label);
    gtk_box_append(GTK_BOX(text_box), value_label);
    gtk_box_append(GTK_BOX(text_box), caption_label);
    gtk_box_append(GTK_BOX(card), badge);
    gtk_box_append(GTK_BOX(card), text_box);
    g_object_set_data(G_OBJECT(card), "aquaflow-card-value", value_label);
    g_object_set_data(G_OBJECT(card), "aquaflow-card-caption", caption_label);
    return card;
}

static GtkWidget *make_page_title(const char *title, const char *subtitle) {
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 3);
    gtk_box_append(GTK_BOX(box), make_label(title, "page-title"));
    gtk_box_append(GTK_BOX(box), make_label(subtitle, "page-subtitle"));
    return box;
}

static GtkWidget *build_hero_banner(void) {
    GtkWidget *hero = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_add_css_class(hero, "hero-banner");
    gtk_widget_set_hexpand(hero, TRUE);
    gtk_widget_set_halign(hero, GTK_ALIGN_FILL);
    gtk_widget_set_valign(hero, GTK_ALIGN_START);
    gtk_widget_set_vexpand(hero, FALSE);
    gtk_widget_set_margin_start(hero, 18);
    gtk_widget_set_margin_end(hero, 18);
    gtk_widget_set_margin_top(hero, 16);
    gtk_widget_set_margin_bottom(hero, 16);

    GtkWidget *meter_icon =
        load_icon("assets/icons/hero_meter.png", HERO_ICON);
    gtk_widget_add_css_class(meter_icon, "hero-logo");
    gtk_widget_set_hexpand(meter_icon, FALSE);
    gtk_widget_set_vexpand(meter_icon, FALSE);
    gtk_widget_set_halign(meter_icon, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(meter_icon, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(hero), meter_icon);

    GtkWidget *text_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(text_box, TRUE);
    gtk_widget_set_halign(text_box, GTK_ALIGN_FILL);
    gtk_widget_set_valign(text_box, GTK_ALIGN_CENTER);
    GtkWidget *title = make_label(
        "Smart Water Consumption Management - Live Operational Overview",
        "hero-title");
    gtk_label_set_wrap(GTK_LABEL(title), TRUE);
    gtk_label_set_xalign(GTK_LABEL(title), 0.0);
    gtk_box_append(GTK_BOX(text_box), title);

    GtkWidget *subtitle = make_label(
        "Usage of sensors and weather data to optimize irrigation schedules, "
        "to reduce water waste",
        "hero-subtitle");
    gtk_label_set_wrap(GTK_LABEL(subtitle), TRUE);
    gtk_label_set_xalign(GTK_LABEL(subtitle), 0.0);
    gtk_box_append(GTK_BOX(text_box), subtitle);
    gtk_box_append(GTK_BOX(hero), text_box);
    return hero;
}

static GtkWidget *make_action_button(const char *label, const char *css) {
    GtkWidget *button = gtk_button_new_with_label(label);
    if (css) gtk_widget_add_css_class(button, css);
    return button;
}

static void set_row_id(GtkWidget *row, const char *id) {
    g_object_set_data_full(G_OBJECT(row), "aquaflow-id",
                           g_strdup(id), g_free);
}

static const char *row_id(GtkWidget *row) {
    return (const char *)g_object_get_data(G_OBJECT(row), "aquaflow-id");
}

static void add_list_row(GtkWidget *list, const char *primary,
                         const char *secondary, const char *id) {
    GtkWidget *row = gtk_list_box_row_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_margin_start(box, 16);
    gtk_widget_set_margin_end(box, 16);
    gtk_widget_set_margin_top(box, 10);
    gtk_widget_set_margin_bottom(box, 10);
    GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_box_append(GTK_BOX(text), make_label(primary, "row-primary"));
    gtk_box_append(GTK_BOX(text), make_label(secondary, "row-secondary"));
    gtk_box_append(GTK_BOX(box), text);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
    set_row_id(row, id);
    gtk_list_box_append(GTK_LIST_BOX(list), row);
}

static void clear_list(GtkWidget *list) {
    GtkWidget *child;
    while ((child = gtk_widget_get_first_child(list)) != NULL)
        gtk_list_box_remove(GTK_LIST_BOX(list), child);
}

static void populate_households(AppState *state) {
    Household rows[500];
    const char *search = gtk_editable_get_text(
        GTK_EDITABLE(state->household_search));
    int count = db_household_list(rows, 500, search);
    clear_list(state->household_list);
    for (int i = 0; i < count; ++i) {
        char secondary[320];
        snprintf(secondary, sizeof(secondary), "%s | %s | %s",
                 rows[i].address, rows[i].registration_date, rows[i].status);
        add_list_row(state->household_list, rows[i].owner, secondary,
                     rows[i].id);
    }
}

static void populate_readings(AppState *state) {
    MeterReading rows[500];
    const char *search = gtk_editable_get_text(
        GTK_EDITABLE(state->reading_search));
    int count = db_reading_list(rows, 500, search);
    clear_list(state->reading_list);
    for (int i = 0; i < count; ++i) {
        char primary[180];
        char secondary[280];
        snprintf(primary, sizeof(primary), "%s - %s",
                 rows[i].household_id, rows[i].owner);
        snprintf(secondary, sizeof(secondary),
                 "%02d/%04d | Previous %.2f | Current %.2f | Consumption %.2f m³",
                 rows[i].month, rows[i].year, rows[i].previous_reading,
                 rows[i].current_reading, rows[i].consumption);
        char id[32];
        snprintf(id, sizeof(id), "%d", rows[i].id);
        add_list_row(state->reading_list, primary, secondary, id);
    }
}

static void populate_bills(AppState *state) {
    Bill rows[500];
    const char *search = gtk_editable_get_text(
        GTK_EDITABLE(state->bill_search));
    int count = db_bill_list(rows, 500, search);
    clear_list(state->bill_list);
    for (int i = 0; i < count; ++i) {
        char primary[180];
        char secondary[300];
        snprintf(primary, sizeof(primary), "%s - %s",
                 rows[i].bill_number, rows[i].owner);
        char *amount = format_money(rows[i].amount);
        char *paid = format_money(rows[i].paid);
        snprintf(secondary, sizeof(secondary),
                 "%02d/%04d | %.2f m³ | %s | Paid %s | %s",
                 rows[i].month, rows[i].year, rows[i].consumption,
                 amount, paid, rows[i].status);
        g_free(amount);
        g_free(paid);
        char id[32];
        snprintf(id, sizeof(id), "%d", rows[i].id);
        add_list_row(state->bill_list, primary, secondary, id);
    }
}

static void populate_alerts(AppState *state) {
    Alert rows[500];
    int count = db_alert_list(rows, 500);
    clear_list(state->alert_list);
    for (int i = 0; i < count; ++i) {
        char primary[180];
        char secondary[260];
        snprintf(primary, sizeof(primary), "%s - %s",
                 rows[i].household_id, rows[i].owner);
        snprintf(secondary, sizeof(secondary),
                 "%02d/%04d | %.2f m³ | Threshold %.2f | %s",
                 rows[i].month, rows[i].year, rows[i].consumption,
                 rows[i].threshold, rows[i].status);
        char id[32];
        snprintf(id, sizeof(id), "%d", rows[i].id);
        add_list_row(state->alert_list, primary, secondary, id);
    }
}

static void refresh_household_combo(GtkWidget *combo) {
    Household rows[500];
    int count = db_household_list(rows, 500, "");
    GtkStringList *list = gtk_string_list_new(NULL);
    for (int i = 0; i < count; ++i)
        gtk_string_list_append(list, rows[i].id);
    gtk_drop_down_set_model(GTK_DROP_DOWN(combo), G_LIST_MODEL(list));
    g_object_unref(list);
}

static void refresh_all(AppState *state) {
    populate_households(state);
    populate_readings(state);
    populate_bills(state);
    populate_alerts(state);
    refresh_household_combo(state->household_combo);
    refresh_household_combo(state->bill_household_combo);
    gtk_widget_queue_draw(state->dashboard_chart);
    gtk_widget_queue_draw(state->dashboard_donut);
    gtk_widget_queue_draw(state->analytics_chart);
    refresh_dashboard(state);
}

static bool household_dialog(AppState *state, const char *existing_id,
                             Household *out) {
    Household current = {0};
    if (existing_id && !db_household_get(existing_id, &current)) {
        show_error(GTK_WINDOW(state->window), "Unable to load household");
        return false;
    }
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 10);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
    gtk_widget_set_margin_start(grid, 20);
    gtk_widget_set_margin_end(grid, 20);
    gtk_widget_set_margin_top(grid, 20);
    gtk_widget_set_margin_bottom(grid, 20);
    GtkWidget *id = gtk_entry_new();
    GtkWidget *owner = gtk_entry_new();
    GtkWidget *address = gtk_entry_new();
    GtkWidget *contact = gtk_entry_new();
    GtkWidget *initial = gtk_entry_new();
    GtkWidget *date = gtk_entry_new();
    GtkWidget *status = gtk_entry_new();
    gtk_grid_attach(GTK_GRID(grid), make_label("Household ID", NULL), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), id, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Owner name", NULL), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), owner, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Address", NULL), 0, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), address, 1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Contact", NULL), 0, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), contact, 1, 3, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Initial reading", NULL), 0, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), initial, 1, 4, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Registration date", NULL), 0, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), date, 1, 5, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Status", NULL), 0, 6, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), status, 1, 6, 1, 1);
    if (existing_id) {
        gtk_editable_set_text(GTK_EDITABLE(id), current.id);
        gtk_editable_set_text(GTK_EDITABLE(owner), current.owner);
        gtk_editable_set_text(GTK_EDITABLE(address), current.address);
        gtk_editable_set_text(GTK_EDITABLE(contact), current.contact);
        char reading[64];
        snprintf(reading, sizeof(reading), "%.2f", current.initial_reading);
        gtk_editable_set_text(GTK_EDITABLE(initial), reading);
        gtk_editable_set_text(GTK_EDITABLE(date), current.registration_date);
        gtk_editable_set_text(GTK_EDITABLE(status), current.status);
        gtk_widget_set_sensitive(id, FALSE);
    } else {
        GDateTime *now = g_date_time_new_now_local();
        char *today = g_date_time_format(now, "%Y-%m-%d");
        gtk_editable_set_text(GTK_EDITABLE(date), today);
        gtk_editable_set_text(GTK_EDITABLE(status), "Active");
        g_free(today);
        g_date_time_unref(now);
    }
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window),
        existing_id ? "Edit Household" : "Register Household",
        grid, "Save", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    bool accepted = false;
    if (response == GTK_RESPONSE_OK) {
        const char *id_text = gtk_editable_get_text(GTK_EDITABLE(id));
        const char *owner_text = gtk_editable_get_text(GTK_EDITABLE(owner));
        const char *address_text = gtk_editable_get_text(GTK_EDITABLE(address));
        const char *contact_text = gtk_editable_get_text(GTK_EDITABLE(contact));
        const char *initial_text = gtk_editable_get_text(GTK_EDITABLE(initial));
        const char *date_text = gtk_editable_get_text(GTK_EDITABLE(date));
        const char *status_text = gtk_editable_get_text(GTK_EDITABLE(status));
        double reading = 0.0;
        if (!core_valid_household_id(id_text) ||
            !core_valid_name(owner_text) ||
            !core_parse_double(initial_text, &reading) ||
            !core_valid_reading(reading) ||
            !*address_text || !*date_text || !*status_text) {
            show_message(GTK_WINDOW(state->window), "Invalid household",
                         "Check the ID, owner, address, date, status and reading.");
        } else {
            snprintf(out->id, sizeof(out->id), "%s", id_text);
            snprintf(out->owner, sizeof(out->owner), "%s", owner_text);
            snprintf(out->address, sizeof(out->address), "%s", address_text);
            snprintf(out->contact, sizeof(out->contact), "%s", contact_text);
            out->initial_reading = reading;
            snprintf(out->registration_date, sizeof(out->registration_date),
                     "%s", date_text);
            snprintf(out->status, sizeof(out->status), "%s", status_text);
            accepted = true;
        }
    }
    gtk_window_destroy(dialog);
    return accepted;
}

static void on_household_add(GtkButton *button, AppState *state) {
    (void)button;
    Household household = {0};
    if (!household_dialog(state, NULL, &household)) return;
    if (!db_household_add(&household))
        show_error(GTK_WINDOW(state->window), "Could not register household");
    refresh_all(state);
}

static void on_household_edit(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->household_list));
    if (!row) {
        show_message(GTK_WINDOW(state->window), "No household selected",
                     "Select a household from the list.");
        return;
    }
    Household household = {0};
    if (!household_dialog(state, row_id(GTK_WIDGET(row)), &household)) return;
    if (!db_household_update(&household))
        show_error(GTK_WINDOW(state->window), "Could not update household");
    refresh_all(state);
}

static void on_household_delete(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->household_list));
    if (!row) return;
    char message[180];
    snprintf(message, sizeof(message),
             "Delete household %s? This permanently removes readings, bills and alerts.",
             row_id(GTK_WIDGET(row)));
    GtkWidget *content = make_label(message, "page-subtitle");
    gtk_label_set_wrap(GTK_LABEL(content), TRUE);
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Confirm deletion", content,
        "Delete", GTK_RESPONSE_YES, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    gtk_window_destroy(dialog);
    if (response == GTK_RESPONSE_YES &&
        !db_household_delete(row_id(GTK_WIDGET(row))))
        show_error(GTK_WINDOW(state->window), "Could not delete household");
    refresh_all(state);
}

static void on_household_search(GtkEditable *editable, AppState *state) {
    (void)editable;
    populate_households(state);
}

static void on_reading_add(GtkButton *button, AppState *state) {
    (void)button;
    GtkStringObject *object = gtk_drop_down_get_selected_item(
        GTK_DROP_DOWN(state->household_combo));
    if (!object) {
        show_message(GTK_WINDOW(state->window), "No household",
                     "Register a household first.");
        return;
    }
    const char *household_id = gtk_string_object_get_string(object);
    int month = 0, year = 0;
    if (!core_parse_int(gtk_editable_get_text(
            GTK_EDITABLE(state->reading_month)), &month) ||
        !core_parse_int(gtk_editable_get_text(
            GTK_EDITABLE(state->reading_year)), &year) ||
        !core_valid_period(month, year)) {
        show_message(GTK_WINDOW(state->window), "Invalid period",
                     "Enter a month from 1 to 12 and a valid year.");
        return;
    }
    double current = 0.0;
    if (!core_parse_double(gtk_editable_get_text(
            GTK_EDITABLE(state->reading_current)), &current) ||
        !core_valid_reading(current)) {
        show_message(GTK_WINDOW(state->window), "Invalid reading",
                     "Enter a non-negative cumulative meter reading.");
        return;
    }
    GDateTime *now = g_date_time_new_now_local();
    char *date = g_date_time_format(now, "%Y-%m-%d");
    gtk_widget_remove_css_class(state->reading_current, "input-error");
    gtk_widget_set_visible(state->reading_error, FALSE);
    if (!db_reading_add(household_id, month, year, current, date)) {
        if (strstr(db_error(),
                   "Current reading cannot be lower than previous reading")) {
            gtk_label_set_text(GTK_LABEL(state->reading_error),
                               "Current reading cannot be lower than previous reading");
            gtk_widget_set_visible(state->reading_error, TRUE);
            gtk_widget_add_css_class(state->reading_current, "input-error");
        } else {
            show_error(GTK_WINDOW(state->window),
                       "Could not save meter reading");
        }
        g_free(date);
        g_date_time_unref(now);
        return;
    }
    g_free(date);
    g_date_time_unref(now);
    refresh_all(state);
}

static void on_reading_edit(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->reading_list));
    if (!row) return;
    int id = atoi(row_id(GTK_WIDGET(row)));
    GtkWidget *entry = gtk_entry_new();
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Correct Meter Reading", entry,
        "Save", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    double current = 0.0;
    bool valid = response == GTK_RESPONSE_OK &&
                 core_parse_double(gtk_editable_get_text(GTK_EDITABLE(entry)),
                                   &current) &&
                 core_valid_reading(current);
    gtk_window_destroy(dialog);
    if (!valid) return;
    GDateTime *now = g_date_time_new_now_local();
    char *date = g_date_time_format(now, "%Y-%m-%d");
    if (!db_reading_update(id, current, date))
        show_error(GTK_WINDOW(state->window), "Could not correct reading");
    g_free(date);
    g_date_time_unref(now);
    refresh_all(state);
}

static void on_reading_delete(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->reading_list));
    if (!row) return;
    if (!db_reading_delete(atoi(row_id(GTK_WIDGET(row)))))
        show_error(GTK_WINDOW(state->window), "Could not delete reading");
    refresh_all(state);
}

static void on_reading_search(GtkEditable *editable, AppState *state) {
    (void)editable;
    populate_readings(state);
}

static void on_reading_period_changed(GtkEditable *editable, AppState *state) {
    (void)editable;
    GtkStringObject *object = gtk_drop_down_get_selected_item(
        GTK_DROP_DOWN(state->household_combo));
    int month = 0, year = 0;
    if (!object ||
        !core_parse_int(gtk_editable_get_text(
            GTK_EDITABLE(state->reading_month)), &month) ||
        !core_parse_int(gtk_editable_get_text(
            GTK_EDITABLE(state->reading_year)), &year)) return;
    double previous = 0.0;
    if (db_reading_previous(gtk_string_object_get_string(object),
                            month, year, &previous)) {
        char text[64];
        snprintf(text, sizeof(text), "%.2f", previous);
        gtk_editable_set_text(GTK_EDITABLE(state->reading_previous), text);
        char hint[96];
        snprintf(hint, sizeof(hint), "Previous: %.2f m³", previous);
        gtk_label_set_text(GTK_LABEL(state->reading_previous_hint), hint);
    } else {
        gtk_editable_set_text(GTK_EDITABLE(state->reading_previous), "");
        gtk_label_set_text(GTK_LABEL(state->reading_previous_hint),
                           "Previous reading unavailable");
    }
}

static void on_household_combo_changed(GtkDropDown *combo,
                                       GParamSpec *pspec,
                                       AppState *state) {
    (void)combo;
    (void)pspec;
    on_reading_period_changed(GTK_EDITABLE(state->reading_month), state);
}

static void on_bill_generate(GtkButton *button, AppState *state) {
    (void)button;
    GtkStringObject *object = gtk_drop_down_get_selected_item(
        GTK_DROP_DOWN(state->bill_household_combo));
    int month = 0, year = 0;
    if (!object ||
        !core_parse_int(gtk_editable_get_text(
            GTK_EDITABLE(state->bill_month)), &month) ||
        !core_parse_int(gtk_editable_get_text(
            GTK_EDITABLE(state->bill_year)), &year) ||
        !core_valid_period(month, year)) {
        show_message(GTK_WINDOW(state->window), "Invalid billing period",
                     "Select a household and enter a valid month/year.");
        return;
    }
    if (!db_bill_generate(gtk_string_object_get_string(object), month, year))
        show_error(GTK_WINDOW(state->window), "Could not generate bill");
    refresh_all(state);
}

static void on_payment(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->bill_list));
    if (!row) return;
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    GtkWidget *amount = gtk_entry_new();
    GtkWidget *method = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(method), "Cash");
    gtk_grid_attach(GTK_GRID(grid), make_label("Amount", NULL), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), amount, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), make_label("Method", NULL), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), method, 1, 1, 1, 1);
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Record Payment", grid,
        "Save", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    double value = 0.0;
    bool valid = response == GTK_RESPONSE_OK &&
                 core_parse_double(gtk_editable_get_text(
                     GTK_EDITABLE(amount)), &value) &&
                 value > 0.0;
    char payment_method[64];
    snprintf(payment_method, sizeof(payment_method), "%s",
             gtk_editable_get_text(GTK_EDITABLE(method)));
    gtk_window_destroy(dialog);
    if (!valid) return;
    if (!db_payment_record(atoi(row_id(GTK_WIDGET(row))), value,
                           payment_method))
        show_error(GTK_WINDOW(state->window), "Could not record payment");
    refresh_all(state);
}

static void on_bill_delete(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->bill_list));
    if (!row) return;
    if (!db_bill_delete(atoi(row_id(GTK_WIDGET(row)))))
        show_error(GTK_WINDOW(state->window), "Could not delete bill");
    refresh_all(state);
}

static void on_bill_search(GtkEditable *editable, AppState *state) {
    (void)editable;
    populate_bills(state);
}

static void on_alert_review(GtkButton *button, AppState *state) {
    (void)button;
    GtkListBoxRow *row = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(state->alert_list));
    if (!row) return;
    if (!db_alert_review(atoi(row_id(GTK_WIDGET(row)))))
        show_error(GTK_WINDOW(state->window), "Could not review alert");
    refresh_all(state);
}

static void on_export(GtkButton *button, AppState *state) {
    (void)button;
    int month = 0, year = 0;
    core_parse_int(gtk_editable_get_text(
        GTK_EDITABLE(state->report_month)), &month);
    core_parse_int(gtk_editable_get_text(
        GTK_EDITABLE(state->report_year)), &year);
    char *path = g_build_filename(exports_dir, "aquaflow_report.csv", NULL);
    if (!db_export_csv(path, month, year))
        show_error(GTK_WINDOW(state->window), "Could not export report");
    else {
        char *message = g_strdup_printf("Saved to %s", path);
        show_message(GTK_WINDOW(state->window), "Report exported",
                     message);
        g_free(message);
    }
    g_free(path);
}

static void print_begin(GtkPrintOperation *operation,
                        GtkPrintContext *context,
                        AppState *state) {
    (void)context;
    (void)state;
    gtk_print_operation_set_n_pages(operation, 1);
}

static void print_draw_page(GtkPrintOperation *operation,
                            GtkPrintContext *context,
                            int page_nr,
                            AppState *state) {
    (void)operation;
    (void)page_nr;
    cairo_t *cr = gtk_print_context_get_cairo_context(context);
    int month = 0, year = 0;
    core_parse_int(gtk_editable_get_text(
        GTK_EDITABLE(state->report_month)), &month);
    core_parse_int(gtk_editable_get_text(
        GTK_EDITABLE(state->report_year)), &year);
    ReportRow rows[1000];
    int count = db_report_rows(rows, 1000, month, year, "");
    double width = gtk_print_context_get_width(context);
    cairo_set_source_rgb(cr, 0.10, 0.14, 0.22);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 16.0);
    cairo_move_to(cr, 24.0, 34.0);
    cairo_show_text(cr, "AquaFlow - Consumption Report");
    cairo_set_font_size(cr, 10.0);
    cairo_move_to(cr, 24.0, 52.0);
    char period[80];
    snprintf(period, sizeof(period), "Period: %s / %d",
             month == 0 ? "All months" : "Selected month", year);
    cairo_show_text(cr, period);
    cairo_set_line_width(cr, 0.6);
    cairo_move_to(cr, 24.0, 64.0);
    cairo_line_to(cr, width - 24.0, 64.0);
    cairo_stroke(cr);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, 9.0);
    double y = 82.0;
    cairo_move_to(cr, 24.0, y);
    cairo_show_text(cr,
                    "Household  Owner  Period  Consumption  Amount  Paid  Status");
    y += 20.0;
    for (int i = 0; i < count && i < 35; ++i) {
        char line[320];
        snprintf(line, sizeof(line),
                 "%s  %s  %02d/%04d  %.2f  %.2f  %.2f  %s",
                 rows[i].household_id, rows[i].owner, rows[i].month,
                 rows[i].year, rows[i].consumption, rows[i].amount,
                 rows[i].paid, rows[i].status);
        cairo_move_to(cr, 24.0, y);
        cairo_show_text(cr, line);
        y += 15.0;
    }
    if (count == 0) {
        cairo_move_to(cr, 24.0, y);
        cairo_show_text(cr, "No report rows for the selected period.");
    }
}

static void on_print(GtkButton *button, AppState *state) {
    (void)button;
    GtkPrintOperation *operation = gtk_print_operation_new();
    gtk_print_operation_set_unit(operation, GTK_UNIT_MM);
    gtk_print_operation_set_job_name(operation, "AquaFlow Report");
    g_signal_connect(operation, "begin-print",
                     G_CALLBACK(print_begin), state);
    g_signal_connect(operation, "draw-page",
                     G_CALLBACK(print_draw_page), state);
    GError *error = NULL;
    gtk_print_operation_run(operation, GTK_PRINT_OPERATION_ACTION_PRINT_DIALOG,
                            GTK_WINDOW(state->window), &error);
    if (error) {
        show_error(GTK_WINDOW(state->window), error->message);
        g_error_free(error);
    }
    g_object_unref(operation);
}

static void on_settings_save(GtkButton *button, AppState *state) {
    (void)button;
    const char *keys[] = {
        "tier1_rate", "tier2_rate", "tier3_rate",
        "tier1_limit", "tier2_limit", "alert_threshold"
    };
    GtkWidget *entries[] = {
        state->setting_tier1, state->setting_tier2, state->setting_tier3,
        state->setting_limit1, state->setting_limit2, state->setting_threshold
    };
    bool valid = true;
    for (int i = 0; i < 6; ++i) {
        double value = 0.0;
        if (!core_parse_double(gtk_editable_get_text(
                GTK_EDITABLE(entries[i])), &value) || value < 0.0) valid = false;
    }
    if (!valid) {
        show_message(GTK_WINDOW(state->window), "Invalid settings",
                     "All tariff and threshold values must be non-negative.");
        return;
    }
    for (int i = 0; i < 6; ++i)
        db_setting_set(keys[i], gtk_editable_get_text(
            GTK_EDITABLE(entries[i])));
    double threshold = 50.0;
    core_parse_double(gtk_editable_get_text(
        GTK_EDITABLE(state->setting_threshold)), &threshold);
    db_alert_refresh(threshold);
    show_message(GTK_WINDOW(state->window), "Settings saved",
                 "Tariffs and alert threshold have been updated.");
    refresh_all(state);
}

static void on_backup(GtkButton *button, AppState *state) {
    (void)button;
    GDateTime *now = g_date_time_new_now_local();
    char *stamp = g_date_time_format(now, "%Y%m%d_%H%M%S");
    char *filename = g_strdup_printf("aquaflow_%s.db", stamp);
    char *path = g_build_filename(backups_dir, filename, NULL);
    if (!db_backup(path))
        show_error(GTK_WINDOW(state->window), "Could not create backup");
    else {
        char *message = g_strdup_printf("Backup saved to %s", path);
        show_message(GTK_WINDOW(state->window), "Backup complete", message);
        g_free(message);
    }
    g_free(path);
    g_free(filename);
    g_free(stamp);
    g_date_time_unref(now);
}

static void chart_draw(GtkDrawingArea *area, cairo_t *cr,
                       int width, int height, gpointer data) {
    AppState *state = data;
    (void)area;
    MonthlyValue values[12] = {0};
    int count = db_monthly_values(values, 12, state->chart_year);
    cairo_set_source_rgb(cr, 0.96, 0.97, 0.98);
    cairo_paint(cr);
    double max = 1.0;
    for (int i = 0; i < count; ++i)
        if (values[i].consumption > max) max = values[i].consumption;
    double left = 44.0, top = 28.0, bottom = 34.0;
    double plot_width = width - left - 18.0;
    double plot_height = height - top - bottom;
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgb(cr, 0.78, 0.82, 0.86);
    for (int i = 0; i <= 4; ++i) {
        double y = top + plot_height * i / 4.0;
        cairo_move_to(cr, left, y);
        cairo_line_to(cr, width - 18.0, y);
        cairo_stroke(cr);
    }

    double slot = plot_width / 12.0;
    for (int i = 0; i < count; ++i) {
        int month = values[i].month - 1;
        double bar_width = slot * 0.52;
        double bar_height = plot_height * values[i].consumption / max;
        double x = left + slot * month + (slot - bar_width) / 2.0;
        double y = top + plot_height - bar_height;
        cairo_set_source_rgb(cr, 0.05, 0.65, 0.65);
        cairo_rectangle(cr, x, y, bar_width, bar_height);
        cairo_fill(cr);
        char label[8];
        snprintf(label, sizeof(label), "%d", values[i].month);
        cairo_set_source_rgb(cr, 0.25, 0.30, 0.36);
        cairo_move_to(cr, x + bar_width / 2.0 - 4.0, height - 12.0);
        cairo_show_text(cr, label);
    }
}

static void usage_chart_draw(GtkDrawingArea *area, cairo_t *cr,
                                 int width, int height, gpointer data) {
        AppState *state = data;
        (void)area;
        MonthlyValue values[12] = {0};
        int count = db_monthly_values(values, 12, state->chart_year);
        double consumption[12] = {0};
        double data_max = 0.0;
        int peak_month = 1;
        for (int i = 0; i < count; ++i) {
            int month = values[i].month;
            if (month >= 1 && month <= 12) {
                consumption[month - 1] = values[i].consumption;
                if (consumption[month - 1] > data_max) {
                    data_max = consumption[month - 1];
                    peak_month = month;
                }
            }
        }

        double rough_step = data_max > 0.0 ? data_max / 4.0 : 1.0;
        double magnitude = pow(10.0, floor(log10(rough_step)));
        double fraction = rough_step / magnitude;
        double nice_fraction =
            fraction <= 1.0 ? 1.0 :
            fraction <= 2.0 ? 2.0 :
            fraction <= 5.0 ? 5.0 : 10.0;
        double step = nice_fraction * magnitude;
        double axis_max = data_max > 0.0
            ? ceil(data_max / step) * step : 5.0;
        int tick_count = (int)(axis_max / step + 0.5);
        if (tick_count < 1) tick_count = 1;

        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_paint(cr);
        double left = 48.0, right = 18.0, top = 24.0, bottom = 36.0;
        double plot_width = width - left - right;
        double plot_height = height - top - bottom;
        cairo_set_line_width(cr, 1.0);
        cairo_set_source_rgba(cr, 0.70, 0.76, 0.86, 0.55);
        for (int i = 0; i <= tick_count; ++i) {
            double tick = step * i;
            double y = top + plot_height -
                plot_height * tick / axis_max;
            cairo_move_to(cr, left, y);
            cairo_line_to(cr, width - right, y);
            cairo_stroke(cr);
            char label[24];
            snprintf(label, sizeof(label),
                     data_max < 5.0 ? "%.1f m³" : "%.0f m³", tick);
            cairo_set_source_rgba(cr, 0.42, 0.48, 0.60, 1.0);
            cairo_move_to(cr, 8.0, y + 4.0);
            cairo_show_text(cr, label);
            cairo_set_source_rgba(cr, 0.70, 0.76, 0.86, 0.55);
        }

        const char *month_names[] = {
            "Jan", "Feb", "Mar", "Apr", "May", "Jun",
            "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
        };
        cairo_set_font_size(cr, 11.0);
        for (int i = 0; i < 12; ++i) {
            double x = left + plot_width * i / 11.0;
            cairo_set_source_rgb(cr, 0.42, 0.48, 0.60);
            cairo_move_to(cr, x - 8.0, height - 12.0);
            cairo_show_text(cr, month_names[i]);
        }

        double points[12][2];
        for (int i = 0; i < 12; ++i) {
            points[i][0] = left + plot_width * i / 11.0;
            points[i][1] = top + plot_height -
                plot_height * consumption[i] / axis_max;
        }

        cairo_move_to(cr, points[0][0], points[0][1]);
        for (int i = 0; i < 11; ++i) {
            double x0 = points[i][0];
            double y0 = points[i][1];
            double x1 = points[i + 1][0];
            double y1 = points[i + 1][1];
            double dx = (x1 - x0) / 3.0;
            cairo_curve_to(cr, x0 + dx, y0, x1 - dx, y1, x1, y1);
        }
        cairo_set_line_width(cr, 3.0);
        cairo_set_source_rgb(cr, 0.145, 0.388, 0.922);
        cairo_stroke_preserve(cr);

        cairo_line_to(cr, points[11][0], top + plot_height);
        cairo_line_to(cr, points[0][0], top + plot_height);
        cairo_close_path(cr);
        cairo_pattern_t *fill = cairo_pattern_create_linear(
            0.0, top, 0.0, top + plot_height);
        cairo_pattern_add_color_stop_rgba(fill, 0.0, 0.145, 0.388, 0.922, 0.25);
        cairo_pattern_add_color_stop_rgba(fill, 1.0, 0.145, 0.388, 0.922, 0.0);
        cairo_set_source(cr, fill);
        cairo_fill(cr);
        cairo_pattern_destroy(fill);

        GDateTime *now = g_date_time_new_now_local();
        int current_month = g_date_time_get_month(now);
        g_date_time_unref(now);
        int highlight_month = current_month;
        if (consumption[highlight_month - 1] <= 0.0)
            highlight_month = peak_month;
        double hx = left + plot_width * (highlight_month - 1) / 11.0;
        double hy = top + plot_height -
            plot_height * consumption[highlight_month - 1] / axis_max;
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_arc(cr, hx, hy, 7.0, 0.0, 2.0 * G_PI);
        cairo_fill(cr);
        cairo_set_source_rgb(cr, 0.145, 0.388, 0.922);
        cairo_arc(cr, hx, hy, 5.0, 0.0, 2.0 * G_PI);
        cairo_fill(cr);
    }

static void donut_draw(GtkDrawingArea *area, cairo_t *cr,
                           int width, int height, gpointer data) {
        (void)area;
        AppState *state = data;
        GDateTime *now = g_date_time_new_now_local();
        int month = g_date_time_get_month(now);
        int year = g_date_time_get_year(now);
        g_date_time_unref(now);
        DashboardStats stats;
        db_dashboard_stats(&stats, month, year);
        double previous = monthly_value_for(
            month == 1 ? year - 1 : year,
            month == 1 ? 12 : month - 1);
        double values[3] = {0.0, 0.0, 0.0};
        if (previous > 0.0)
            values[0] = stats.month_consumption * 100.0 / previous;

        Bill bills[1000];
        int bill_count = db_bill_list(bills, 1000, "");
        int paid_count = 0;
        for (int i = 0; i < bill_count; ++i)
            if (g_ascii_strcasecmp(bills[i].status, "Paid") == 0)
                ++paid_count;
        if (bill_count > 0)
            values[1] = paid_count * 100.0 / bill_count;

        Household households[1000];
        int household_count = db_household_list(households, 1000, "");
        MeterReading readings[1000];
        int reading_count = db_reading_list(readings, 1000, "");
        int read_households = 0;
        for (int i = 0; i < household_count; ++i) {
            gboolean has_reading = FALSE;
            for (int j = 0; j < reading_count; ++j) {
                if (readings[j].month == month &&
                    readings[j].year == year &&
                    g_strcmp0(readings[j].household_id,
                              households[i].id) == 0) {
                    has_reading = TRUE;
                    break;
                }
            }
            if (has_reading) ++read_households;
        }
        if (household_count > 0)
            values[2] = read_households * 100.0 / household_count;

        for (int i = 0; i < 3; ++i)
            values[i] = CLAMP(values[i], 0.0, 100.0);

        char legend_text[3][32];
        const char *legend_names[] = {"Usage", "Paid", "Read"};
        for (int i = 0; i < 3; ++i) {
            snprintf(legend_text[i], sizeof(legend_text[i]), "%s %.0f%%",
                     legend_names[i], values[i]);
            gtk_label_set_text(GTK_LABEL(state->dashboard_donut_labels[i]),
                               legend_text[i]);
        }

        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_paint(cr);
        double cx = width / 2.0;
        double cy = height / 2.0;
        double size = MIN(width, height) - 40.0;
        if (size < 120.0) size = 120.0;
        double outer_radius = size / 2.0;
        const double colors[3][3] = {
            {0.145, 0.388, 0.922},
            {0.055, 0.647, 0.649},
            {0.055, 0.114, 0.239}
        };
        cairo_set_line_width(cr, 16.0);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        for (int i = 0; i < 3; ++i) {
            double radius = outer_radius - i * 24.0;
            cairo_set_source_rgba(cr, 0.90, 0.93, 0.97, 1.0);
            cairo_arc(cr, cx, cy, radius, -G_PI / 2.0, 3.0 * G_PI / 2.0);
            cairo_stroke(cr);
            if (values[i] > 0.0) {
                cairo_set_source_rgb(cr, colors[i][0], colors[i][1],
                                     colors[i][2]);
                cairo_arc(cr, cx, cy, radius, -G_PI / 2.0,
                          -G_PI / 2.0 +
                          2.0 * G_PI * values[i] / 100.0);
                cairo_stroke(cr);
            }
        }

        char total[32];
        snprintf(total, sizeof(total), "%.2f m³", stats.month_consumption);
        double inner_radius = outer_radius - 48.0;
        double font_scale =
            inner_radius < 52.0 ? inner_radius / 52.0 : 1.0;
        if (font_scale < 0.72) font_scale = 0.72;
        cairo_set_source_rgb(cr, 0.42, 0.48, 0.60);
        cairo_set_font_size(cr, 12.0 * font_scale);
        cairo_text_extents_t extents;
        cairo_text_extents(cr, "Total Usage", &extents);
        cairo_move_to(cr, cx - extents.width / 2.0,
                      cy - 24.0 - extents.height / 2.0);
        cairo_show_text(cr, "Total Usage");
        cairo_set_source_rgb(cr, 0.059, 0.114, 0.239);
        cairo_set_font_size(cr, 24.0 * font_scale);
        cairo_text_extents(cr, total, &extents);
        cairo_move_to(cr, cx - extents.width / 2.0,
                      cy + 2.0 - extents.height / 2.0);
        cairo_show_text(cr, total);
        cairo_set_source_rgb(cr, 0.42, 0.48, 0.60);
        cairo_set_font_size(cr, 11.0 * font_scale);
        cairo_text_extents(cr, "Yesterday vs Today", &extents);
        cairo_move_to(cr, cx - extents.width / 2.0,
                          cy + 28.0 - extents.height / 2.0);
        cairo_show_text(cr, "Yesterday vs Today");
    }
static void set_card_value(GtkWidget *card, const char *value) {
    GtkLabel *number = g_object_get_data(G_OBJECT(card),
                                         "aquaflow-card-value");
    if (number) gtk_label_set_text(number, value);
}

static void set_card_caption(GtkWidget *card, const char *caption) {
    GtkLabel *label = g_object_get_data(G_OBJECT(card),
                                        "aquaflow-card-caption");
    if (label) gtk_label_set_text(label, caption);
}

static double monthly_value_for(int year, int month) {
    MonthlyValue values[12] = {0};
    int count = db_monthly_values(values, 12, year);
    for (int i = 0; i < count; ++i)
        if (values[i].month == month) return values[i].consumption;
    return 0.0;
}

static void refresh_dashboard(AppState *state) {
    GDateTime *now = g_date_time_new_now_local();
    int month = g_date_time_get_month(now);
    int year = g_date_time_get_year(now);
    g_date_time_unref(now);
    DashboardStats stats;
    if (!db_dashboard_stats(&stats, month, year)) return;
    char text[64];
    snprintf(text, sizeof(text), "%d", stats.household_count);
    set_card_value(state->dashboard_cards[0], text);
    snprintf(text, sizeof(text), "%.2f m³", stats.month_consumption);
    set_card_value(state->dashboard_cards[1], text);
    char *money = format_money(stats.month_revenue);
    snprintf(text, sizeof(text), "%s", money);
    g_free(money);
    set_card_value(state->dashboard_cards[2], text);
    snprintf(text, sizeof(text), "%.2f m³/day", stats.average_consumption);
    set_card_value(state->dashboard_cards[3], text);
    snprintf(text, sizeof(text), "%d", stats.unpaid_bills);
    set_card_value(state->dashboard_cards[4], text);
    snprintf(text, sizeof(text), "%d", stats.alert_count);
    set_card_value(state->dashboard_cards[5], text);
    snprintf(text, sizeof(text), "Current: %.2f m³",
             stats.month_consumption);
    gtk_label_set_text(GTK_LABEL(state->dashboard_current_label), text);
    set_card_caption(state->dashboard_cards[0], "Active records");

    int previous_month = month == 1 ? 12 : month - 1;
    int previous_year = month == 1 ? year - 1 : year;
    double previous = monthly_value_for(previous_year, previous_month);
    if (previous > 0.0) {
        double change =
            (stats.month_consumption - previous) * 100.0 / previous;
        snprintf(text, sizeof(text), "%+.0f%% vs last month", change);
    } else {
        snprintf(text, sizeof(text), "—");
    }
    set_card_caption(state->dashboard_cards[1], text);

    Bill bills[1000];
    int bill_count = db_bill_list(bills, 1000, "");
    double pending = 0.0;
    for (int i = 0; i < bill_count; ++i) {
        if (strcmp(bills[i].status, "Paid") != 0)
            pending += bills[i].amount - bills[i].paid;
    }
    money = format_money(pending);
    snprintf(text, sizeof(text), "Pending: %s", money);
    g_free(money);
    set_card_caption(state->dashboard_cards[2], text);
    set_card_caption(state->dashboard_cards[3], "Daily average");
    set_card_caption(state->dashboard_cards[4], "Pending payment");
    set_card_caption(state->dashboard_cards[5],
                     stats.alert_count > 0 ? "Needs attention" : "System healthy");
    char alert_count[16];
    snprintf(alert_count, sizeof(alert_count), "%d",
             stats.alert_count > 99 ? 99 : stats.alert_count);
    gtk_label_set_text(GTK_LABEL(state->alert_count_label), alert_count);
    gtk_widget_set_visible(state->alert_dot, stats.alert_count > 0);
}

static int compare_households(const void *left, const void *right) {
    const Household *a = left;
    const Household *b = right;
    return strcmp(b->registration_date, a->registration_date);
}

static GtkWidget *build_household_panel(AppState *state) {
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_widget_add_css_class(frame, "household-panel");
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(box, 18);
    gtk_widget_set_margin_end(box, 18);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    gtk_box_append(GTK_BOX(box),
                   make_label("Active Households & Quick Status",
                              "section-title"));

    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_hexpand(row, TRUE);
    gtk_widget_set_halign(row, GTK_ALIGN_FILL);

    Household households[500];
    int count = db_household_list(households, 500, "");
    if (count > 1)
        qsort(households, count, sizeof(Household), compare_households);
    int display_count = count < 3 ? count : 3;
    for (int i = 0; i < display_count; ++i) {
        GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        gtk_widget_add_css_class(card, "household-mini-card");
        gtk_widget_set_hexpand(card, TRUE);
        gtk_widget_set_halign(card, GTK_ALIGN_FILL);
        gtk_box_append(GTK_BOX(card),
                       make_label(households[i].owner, "household-name"));
        gtk_box_append(GTK_BOX(card),
                       make_label(households[i].address,
                                  "household-address"));
        gtk_box_append(GTK_BOX(card),
                       make_label(households[i].registration_date,
                                  "household-date"));
        GtkWidget *status = make_label(households[i].status,
                                       "household-status");
        gtk_widget_set_halign(status, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(card), status);
        gtk_box_append(GTK_BOX(row), card);
    }

    GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(actions, "household-actions");
    gtk_widget_set_vexpand(actions, FALSE);
    gtk_widget_set_valign(actions, GTK_ALIGN_CENTER);

    GtkWidget *register_button =
        make_quick_action("Register", NULL, "list-add-symbolic");
    g_signal_connect(register_button, "clicked",
                     G_CALLBACK(on_household_add), state);
    gtk_box_append(GTK_BOX(actions), register_button);

    GtkWidget *edit_button =
        make_quick_action("Edit", NULL, "document-edit-symbolic");
    g_object_set_data_full(G_OBJECT(edit_button), "page-name",
                           g_strdup("households"), g_free);
    g_object_set_data_full(G_OBJECT(edit_button), "page-title",
                           g_strdup("Households"), g_free);
    g_signal_connect(edit_button, "clicked", G_CALLBACK(on_nav), state);
    gtk_box_append(GTK_BOX(actions), edit_button);

    GtkWidget *delete_button =
        make_quick_action("Delete", "quick-delete", "user-trash-symbolic");
    g_object_set_data_full(G_OBJECT(delete_button), "page-name",
                           g_strdup("households"), g_free);
    g_object_set_data_full(G_OBJECT(delete_button), "page-title",
                           g_strdup("Households"), g_free);
    g_signal_connect(delete_button, "clicked", G_CALLBACK(on_nav), state);
    gtk_box_append(GTK_BOX(actions), delete_button);
    gtk_box_append(GTK_BOX(row), actions);

    gtk_box_append(GTK_BOX(box), row);
    gtk_frame_set_child(GTK_FRAME(frame), box);
    return frame;
}

static GtkWidget *build_usage_chart(AppState *state) {
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_widget_add_css_class(frame, "chart-card");
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_vexpand(box, TRUE);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(box, 18);
    gtk_widget_set_margin_end(box, 18);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_box_append(GTK_BOX(header),
                   make_label("Monthly Consumption Overview",
                              "section-title"));
    GtkWidget *current = make_label("Current: 0.00 m³", "chart-current");
    state->dashboard_current_label = current;
    gtk_widget_set_hexpand(current, TRUE);
    gtk_widget_set_halign(current, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(header), current);
    gtk_box_append(GTK_BOX(box), header);
    state->dashboard_chart = gtk_drawing_area_new();
    gtk_widget_set_hexpand(state->dashboard_chart, TRUE);
    gtk_widget_set_halign(state->dashboard_chart, GTK_ALIGN_FILL);
    gtk_widget_set_size_request(state->dashboard_chart, 620, 280);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(state->dashboard_chart),
                                   usage_chart_draw, state, NULL);
    gtk_box_append(GTK_BOX(box), state->dashboard_chart);
    gtk_frame_set_child(GTK_FRAME(frame), box);
    return frame;
}

static GtkWidget *build_donut_chart(AppState *state) {
    GtkWidget *frame = gtk_frame_new(NULL);
    gtk_widget_add_css_class(frame, "chart-card");
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_vexpand(box, TRUE);
    gtk_widget_set_valign(box, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(box, 18);
    gtk_widget_set_margin_end(box, 18);
    gtk_widget_set_margin_top(box, 16);
    gtk_widget_set_margin_bottom(box, 16);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_size_request(header, -1, 32);
    gtk_widget_set_valign(header, GTK_ALIGN_CENTER);
    GtkWidget *title =
        make_label("Recent Usage Level", "section-title");
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_widget_set_hexpand(title, TRUE);
    gtk_box_append(GTK_BOX(header), title);
    GtkWidget *subtitle = make_label("Water Usage Level", "chart-current");
    gtk_label_set_ellipsize(GTK_LABEL(subtitle), PANGO_ELLIPSIZE_END);
    gtk_widget_set_halign(subtitle, GTK_ALIGN_END);
    gtk_box_append(GTK_BOX(header), subtitle);
    gtk_box_append(GTK_BOX(box), header);
    state->dashboard_donut = gtk_drawing_area_new();
    gtk_widget_set_size_request(state->dashboard_donut, 220, 220);
    gtk_widget_set_hexpand(state->dashboard_donut, TRUE);
    gtk_widget_set_vexpand(state->dashboard_donut, TRUE);
    gtk_widget_set_halign(state->dashboard_donut, GTK_ALIGN_FILL);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(state->dashboard_donut),
                                   donut_draw, state, NULL);
    gtk_box_append(GTK_BOX(box), state->dashboard_donut);
    GtkWidget *legend = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_set_halign(legend, GTK_ALIGN_CENTER);
    const char *legend_names[] = {"Usage", "Paid", "Read"};
    const char *legend_colors[] = {
        "donut-dot-blue", "donut-dot-teal", "donut-dot-navy"
    };
    for (int i = 0; i < 3; ++i) {
        GtkWidget *item = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
        gtk_widget_add_css_class(dot, legend_colors[i]);
        gtk_widget_set_size_request(dot, 10, 10);
        gtk_widget_set_valign(dot, GTK_ALIGN_CENTER);
        gtk_box_append(GTK_BOX(item), dot);
        state->dashboard_donut_labels[i] =
            make_label(legend_names[i], "donut-legend");
        gtk_box_append(GTK_BOX(item),
                       state->dashboard_donut_labels[i]);
        gtk_box_append(GTK_BOX(legend), item);
    }
    gtk_box_append(GTK_BOX(box), legend);
    gtk_frame_set_child(GTK_FRAME(frame), box);
    return frame;
}

static GtkWidget *create_dashboard_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 24);
    gtk_widget_set_margin_start(page, 32);
    gtk_widget_set_margin_end(page, 32);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 32);
    gtk_box_append(GTK_BOX(page), build_hero_banner());
    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 12);
    gtk_grid_set_column_homogeneous(GTK_GRID(grid), TRUE);
    gtk_widget_set_hexpand(grid, TRUE);
    gtk_widget_set_halign(grid, GTK_ALIGN_FILL);
    const char *titles[] = {
        "Households", "Monthly Consumption", "Monthly Revenue",
        "Average Consumption", "Unpaid Bills", "Active Alerts"
    };
    const char *colors[] = {
        "accent-teal", "accent-blue", "accent-green",
        "accent-purple", "accent-orange", "accent-red"
    };
    const char *icon_paths[] = {
        "assets/icons/kpi_households_white.png",
        "assets/icons/kpi_consumption_white.png",
        "assets/icons/kpi_revenue_white.png",
        "assets/icons/kpi_average_white.png",
        "assets/icons/kpi_bills_white.png",
        "assets/icons/kpi_alerts_white.png"
    };
    const char *svg_paths[] = {
        "assets/icons/kpi_households_white.svg",
        "assets/icons/kpi_consumption_white.svg",
        "assets/icons/kpi_revenue_white.svg",
        "assets/icons/kpi_average_white.svg",
        "assets/icons/kpi_bills_white.svg",
        "assets/icons/kpi_alerts_white.svg"
    };
    const char *badge_css[] = {
        "kpi-households", "kpi-consumption", "kpi-revenue",
        "kpi-average", "kpi-bills", "kpi-alerts"
    };
    const char *captions[] = {
        "Active records", "—", "Pending: 0.00",
        "Daily average", "Pending payment", "System healthy"
    };
    for (int i = 0; i < 6; ++i) {
        state->dashboard_cards[i] =
            build_kpi_card(titles[i], "0", colors[i], icon_paths[i],
                           svg_paths[i], badge_css[i], captions[i]);
        gtk_grid_attach(GTK_GRID(grid), state->dashboard_cards[i],
                        i, 0, 1, 1);
    }
    gtk_box_append(GTK_BOX(page), grid);
    GtkWidget *charts = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_hexpand(charts, TRUE);
    gtk_widget_set_halign(charts, GTK_ALIGN_FILL);
    GtkWidget *usage = build_usage_chart(state);
    gtk_widget_set_hexpand(usage, TRUE);
    gtk_widget_set_halign(usage, GTK_ALIGN_FILL);
    gtk_box_append(GTK_BOX(charts), usage);
    GtkWidget *donut = build_donut_chart(state);
    gtk_widget_set_size_request(donut, 340, -1);
    gtk_widget_set_hexpand(donut, FALSE);
    gtk_box_append(GTK_BOX(charts), donut);
    gtk_box_append(GTK_BOX(page), charts);
    gtk_box_append(GTK_BOX(page), build_household_panel(state));
    refresh_dashboard(state);
    return page;
}

static GtkWidget *create_toolbar(AppState *state, const char *title,
                                 GtkWidget *search, GtkWidget *add,
                                 GtkWidget *edit, GtkWidget *delete_button) {
    (void)state;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_box_append(GTK_BOX(box), make_label(title, "section-title"));
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(box), spacer);
    if (search) gtk_box_append(GTK_BOX(box), search);
    if (add) gtk_box_append(GTK_BOX(box), add);
    if (edit) gtk_box_append(GTK_BOX(box), edit);
    if (delete_button) gtk_box_append(GTK_BOX(box), delete_button);
    return box;
}

static GtkWidget *create_households_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Households", "Register and manage accounts"));
    state->household_search = gtk_search_entry_new();
    gtk_widget_set_size_request(state->household_search, 260, -1);
    g_signal_connect(state->household_search, "search-changed",
                     G_CALLBACK(on_household_search), state);
    GtkWidget *add = make_action_button("Register", "primary-button");
    GtkWidget *edit = make_action_button("Edit", "secondary-button");
    GtkWidget *delete_button = make_action_button("Delete", "danger-button");
    g_signal_connect(add, "clicked", G_CALLBACK(on_household_add), state);
    g_signal_connect(edit, "clicked", G_CALLBACK(on_household_edit), state);
    g_signal_connect(delete_button, "clicked",
                     G_CALLBACK(on_household_delete), state);
    gtk_box_append(GTK_BOX(page),
                   create_toolbar(state, "Household records",
                                  state->household_search, add, edit,
                                  delete_button));
    state->household_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(state->household_list),
                                    GTK_SELECTION_SINGLE);
    gtk_widget_set_hexpand(state->household_list, TRUE);
    gtk_box_append(GTK_BOX(page), state->household_list);
    populate_households(state);
    return page;
}

static GtkWidget *create_readings_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Meter Readings",
                                   "Record cumulative readings and consumption"));
    GtkWidget *form = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(form), 8);
    gtk_grid_set_column_spacing(GTK_GRID(form), 10);
    state->household_combo = gtk_drop_down_new_from_strings(NULL);
    state->reading_month = gtk_entry_new();
    state->reading_year = gtk_entry_new();
    state->reading_previous = gtk_entry_new();
    state->reading_current = gtk_entry_new();
    state->reading_previous_hint =
        make_label("Previous: — m³", "reading-hint");
    state->reading_error =
        make_label("", "input-error-label");
    gtk_widget_set_visible(state->reading_error, FALSE);
    gtk_editable_set_text(GTK_EDITABLE(state->reading_month), "1");
    GDateTime *now = g_date_time_new_now_local();
    char year[12];
    snprintf(year, sizeof(year), "%d", g_date_time_get_year(now));
    gtk_editable_set_text(GTK_EDITABLE(state->reading_year), year);
    g_date_time_unref(now);
    gtk_editable_set_editable(GTK_EDITABLE(state->reading_previous), FALSE);
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(state->reading_previous),
                                      GTK_ENTRY_ICON_PRIMARY,
                                      "system-lock-screen-symbolic");
    gtk_grid_attach(GTK_GRID(form), make_label("Household", NULL), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->household_combo, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Month", NULL), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->reading_month, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Year", NULL), 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->reading_year, 5, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Previous", NULL), 0, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->reading_previous, 1, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Current", NULL), 2, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->reading_current, 3, 1, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->reading_previous_hint,
                    1, 2, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->reading_error,
                    3, 2, 3, 1);
    GtkWidget *add = make_action_button("Save Reading", "primary-button");
    g_signal_connect(add, "clicked", G_CALLBACK(on_reading_add), state);
    gtk_grid_attach(GTK_GRID(form), add, 5, 1, 1, 1);
    g_signal_connect(state->reading_month, "changed",
                     G_CALLBACK(on_reading_period_changed), state);
    g_signal_connect(state->reading_year, "changed",
                     G_CALLBACK(on_reading_period_changed), state);
    g_signal_connect(state->household_combo, "notify::selected",
                     G_CALLBACK(on_household_combo_changed), state);
    gtk_box_append(GTK_BOX(page), form);
    state->reading_search = gtk_search_entry_new();
    gtk_widget_set_size_request(state->reading_search, 260, 42);
    gtk_search_entry_set_placeholder_text(
        GTK_SEARCH_ENTRY(state->reading_search),
        "Search household or month...");
    g_signal_connect(state->reading_search, "search-changed",
                     G_CALLBACK(on_reading_search), state);
    GtkWidget *edit = make_action_button("Correct", "secondary-button");
    GtkWidget *delete_button = make_action_button("Delete", "danger-button");
    gtk_widget_set_size_request(edit, -1, 42);
    gtk_widget_set_size_request(delete_button, -1, 42);
    g_signal_connect(edit, "clicked", G_CALLBACK(on_reading_edit), state);
    g_signal_connect(delete_button, "clicked",
                     G_CALLBACK(on_reading_delete), state);
    gtk_box_append(GTK_BOX(page),
                   create_toolbar(state, "Reading history",
                                  state->reading_search, NULL, edit,
                                  delete_button));
    state->reading_list = gtk_list_box_new();
    gtk_widget_set_hexpand(state->reading_list, TRUE);
    gtk_box_append(GTK_BOX(page), state->reading_list);
    refresh_household_combo(state->household_combo);
    on_reading_period_changed(GTK_EDITABLE(state->reading_month), state);
    populate_readings(state);
    return page;
}

static GtkWidget *create_billing_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Billing & Payments",
                                   "Progressive tariffs and payment tracking"));
    GtkWidget *form = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(form), 10);
    gtk_grid_set_row_spacing(GTK_GRID(form), 8);
    state->bill_household_combo = gtk_drop_down_new_from_strings(NULL);
    state->bill_month = gtk_entry_new();
    state->bill_year = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(state->bill_month), "1");
    GDateTime *now = g_date_time_new_now_local();
    char year[12];
    snprintf(year, sizeof(year), "%d", g_date_time_get_year(now));
    gtk_editable_set_text(GTK_EDITABLE(state->bill_year), year);
    g_date_time_unref(now);
    gtk_grid_attach(GTK_GRID(form), make_label("Household", NULL), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->bill_household_combo, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Month", NULL), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->bill_month, 3, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Year", NULL), 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->bill_year, 5, 0, 1, 1);
    GtkWidget *generate = make_action_button("Generate Bill", "primary-button");
    g_signal_connect(generate, "clicked", G_CALLBACK(on_bill_generate), state);
    gtk_grid_attach(GTK_GRID(form), generate, 6, 0, 1, 1);
    gtk_box_append(GTK_BOX(page), form);
    state->bill_search = gtk_search_entry_new();
    g_signal_connect(state->bill_search, "search-changed",
                     G_CALLBACK(on_bill_search), state);
    GtkWidget *payment = make_action_button("Record Payment", "primary-button");
    GtkWidget *delete_button = make_action_button("Delete", "danger-button");
    g_signal_connect(payment, "clicked", G_CALLBACK(on_payment), state);
    g_signal_connect(delete_button, "clicked",
                     G_CALLBACK(on_bill_delete), state);
    gtk_box_append(GTK_BOX(page),
                   create_toolbar(state, "Bill history",
                                  state->bill_search, payment, NULL,
                                  delete_button));
    state->bill_list = gtk_list_box_new();
    gtk_widget_set_hexpand(state->bill_list, TRUE);
    gtk_box_append(GTK_BOX(page), state->bill_list);
    refresh_household_combo(state->bill_household_combo);
    populate_bills(state);
    return page;
}

static GtkWidget *create_analytics_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Consumption Analytics",
                                   "Monthly and annual real-data trends"));
    GtkWidget *chart_frame = gtk_frame_new(NULL);
    gtk_widget_add_css_class(chart_frame, "chart-frame");
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_start(box, 18);
    gtk_widget_set_margin_end(box, 18);
    gtk_widget_set_margin_top(box, 18);
    gtk_widget_set_margin_bottom(box, 18);
    gtk_box_append(GTK_BOX(box),
                   make_label("Annual Consumption Comparison", "section-title"));
    state->analytics_chart = gtk_drawing_area_new();
    gtk_widget_set_size_request(state->analytics_chart, 700, 360);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(state->analytics_chart),
                                   chart_draw, state, NULL);
    gtk_box_append(GTK_BOX(box), state->analytics_chart);
    gtk_frame_set_child(GTK_FRAME(chart_frame), box);
    gtk_box_append(GTK_BOX(page), chart_frame);
    GtkWidget *note = make_label(
        "Bars show monthly consumption from recorded meter readings.",
        "page-subtitle");
    gtk_box_append(GTK_BOX(page), note);
    return page;
}

static GtkWidget *create_reports_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Reports",
                                   "Filter and export operational reports"));
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(card, "content-card");
    gtk_widget_set_margin_top(card, 12);
    GtkWidget *form = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(form), 12);
    gtk_grid_set_row_spacing(GTK_GRID(form), 10);
    state->report_month = gtk_entry_new();
    state->report_year = gtk_entry_new();
    gtk_editable_set_text(GTK_EDITABLE(state->report_month), "0");
    GDateTime *now = g_date_time_new_now_local();
    char year[12];
    snprintf(year, sizeof(year), "%d", g_date_time_get_year(now));
    gtk_editable_set_text(GTK_EDITABLE(state->report_year), year);
    g_date_time_unref(now);
    gtk_grid_attach(GTK_GRID(form), make_label("Month (0 = all)", NULL), 0, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->report_month, 1, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), make_label("Year", NULL), 2, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), state->report_year, 3, 0, 1, 1);
    GtkWidget *export_button =
        make_action_button("Export CSV", "primary-button");
    GtkWidget *print_button =
        make_action_button("Print Report", "secondary-button");
    g_signal_connect(export_button, "clicked", G_CALLBACK(on_export), state);
    g_signal_connect(print_button, "clicked", G_CALLBACK(on_print), state);
    gtk_grid_attach(GTK_GRID(form), export_button, 4, 0, 1, 1);
    gtk_grid_attach(GTK_GRID(form), print_button, 5, 0, 1, 1);
    gtk_box_append(GTK_BOX(card), form);
    gtk_box_append(GTK_BOX(card),
                   make_label("The CSV includes household, consumption, bill,"
                              " payment and status fields.", "page-subtitle"));
    gtk_box_append(GTK_BOX(page), card);
    return page;
}

static GtkWidget *create_alerts_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Excessive Consumption Alerts",
                                   "Review usage above the configured threshold"));
    GtkWidget *review = make_action_button("Mark Reviewed", "primary-button");
    g_signal_connect(review, "clicked", G_CALLBACK(on_alert_review), state);
    gtk_box_append(GTK_BOX(page),
                   create_toolbar(state, "Alert records", NULL, review,
                                  NULL, NULL));
    state->alert_list = gtk_list_box_new();
    gtk_widget_set_hexpand(state->alert_list, TRUE);
    gtk_box_append(GTK_BOX(page), state->alert_list);
    populate_alerts(state);
    return page;
}

static void on_save_general(GtkButton *button, AppState *state) {
    (void)button;
    const char *currencies[] =
        {"SAR", "USD", "EUR", "GBP", "AED", "PKR", "INR"};
    const char *decimals[] = {"0", "1", "2"};
    const char *date_formats[] =
        {"YYYY-MM-DD", "DD/MM/YYYY", "MM/DD/YYYY"};
    const char *units[] = {"m³", "liters"};
    const char *languages[] = {"English"};
    guint currency = gtk_drop_down_get_selected(
        GTK_DROP_DOWN(state->settings_currency));
    guint decimal = gtk_drop_down_get_selected(
        GTK_DROP_DOWN(state->settings_decimals));
    guint date_format = gtk_drop_down_get_selected(
        GTK_DROP_DOWN(state->settings_date_format));
    guint unit = gtk_drop_down_get_selected(
        GTK_DROP_DOWN(state->settings_unit));
    guint language = gtk_drop_down_get_selected(
        GTK_DROP_DOWN(state->settings_language));
    db_setting_set("currency", currencies[currency]);
    db_setting_set("decimal_places", decimals[decimal]);
    db_setting_set("date_format", date_formats[date_format]);
    db_setting_set("unit_label", units[unit]);
    db_setting_set("language", languages[language]);
    show_message(GTK_WINDOW(state->window), "Saved",
                 "General settings saved.");
}

static void on_settings_nav(GtkButton *button, GtkStack *stack) {
    const char *section =
        g_object_get_data(G_OBJECT(button), "settings-section");
    if (section) gtk_stack_set_visible_child_name(stack, section);
}

static void on_account_save(GtkButton *button, AppState *state) {
    (void)button;
    const char *name = gtk_editable_get_text(GTK_EDITABLE(state->account_name));
    const char *email = gtk_editable_get_text(GTK_EDITABLE(state->account_email));
    char *trimmed_name = g_strdup(name);
    char *trimmed_email = g_strdup(email);
    g_strstrip(trimmed_name);
    g_strstrip(trimmed_email);
    if (!*trimmed_name) {
        show_message(GTK_WINDOW(state->window), "Invalid name",
                     "Name cannot be empty.");
        g_free(trimmed_name);
        g_free(trimmed_email);
        return;
    }
    if (!g_regex_match_simple("^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$", trimmed_email,
                               G_REGEX_DEFAULT, G_REGEX_MATCH_DEFAULT)) {
        show_message(GTK_WINDOW(state->window), "Invalid email",
                     "Enter a valid email address.");
        g_free(trimmed_name);
        g_free(trimmed_email);
        return;
    }
    if (!db_user_update_profile(state->current_user.id, trimmed_name,
                                trimmed_email)) {
        g_printerr("AquaFlow: account save failed: %s\n", db_error());
        show_message(GTK_WINDOW(state->window), "Could not update account",
                     db_error());
        g_free(trimmed_name);
        g_free(trimmed_email);
        return;
    }
    snprintf(state->current_user.name, sizeof(state->current_user.name),
             "%s", trimmed_name);
    snprintf(state->current_user.email, sizeof(state->current_user.email),
             "%s", trimmed_email);
    gtk_editable_set_text(GTK_EDITABLE(state->account_name), trimmed_name);
    gtk_editable_set_text(GTK_EDITABLE(state->account_email), trimmed_email);
    profile_menu_set_user(state->profile_menu, trimmed_name,
                          trimmed_email);
    g_free(trimmed_name);
    g_free(trimmed_email);
    show_message(GTK_WINDOW(state->window), "Saved",
                 "Account name and email updated.");
}

static void on_change_password(GtkButton *button, AppState *state) {
    (void)button;
    const char *current =
        gtk_editable_get_text(GTK_EDITABLE(state->account_current_password));
    const char *new_password =
        gtk_editable_get_text(GTK_EDITABLE(state->account_new_password));
    const char *confirm =
        gtk_editable_get_text(GTK_EDITABLE(state->account_confirm_password));
    if (strlen(new_password) < 8) {
        show_message(GTK_WINDOW(state->window), "Invalid password",
                     "New password must be at least 8 characters.");
        return;
    }
    if (strcmp(new_password, confirm) != 0) {
        show_message(GTK_WINDOW(state->window), "Invalid password",
                     "Passwords do not match.");
        return;
    }
    if (!db_user_change_password(state->current_user.id, current,
                                 new_password)) {
        show_message(GTK_WINDOW(state->window), "Invalid password",
                     "Current password is incorrect.");
        return;
    }
    show_message(GTK_WINDOW(state->window), "Saved",
                 "Password changed.");
}

static void on_delete_account(GtkButton *button, AppState *state) {
    (void)button;
    GtkWidget *confirm = gtk_label_new(
        "Delete this account permanently?");
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Delete account", confirm,
        "Delete", GTK_RESPONSE_YES, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    gtk_window_destroy(dialog);
    if (response == GTK_RESPONSE_YES &&
        db_user_delete(state->current_user.id)) {
        memset(&state->current_user, 0, sizeof(state->current_user));
        profile_menu_set_user(state->profile_menu, "", "");
        gtk_editable_set_text(GTK_EDITABLE(state->login_password), "");
        gtk_stack_set_visible_child_name(GTK_STACK(state->root_stack), "login");
    } else if (response == GTK_RESPONSE_YES) {
        g_printerr("AquaFlow: delete account failed: %s\n", db_error());
        show_message(GTK_WINDOW(state->window), "Could not delete account",
                     db_error());
    }
}

static void on_restore_file_selected(GObject *source,
                                     GAsyncResult *result,
                                     gpointer data) {
    AppState *state = data;
    GError *error = NULL;
    GFile *file =
        gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, &error);
    if (!file) {
        if (error && !g_error_matches(error, G_IO_ERROR,
                                      G_IO_ERROR_CANCELLED))
            show_message(GTK_WINDOW(state->window), "Restore failed",
                         error->message);
        g_clear_error(&error);
        return;
    }
    char *source_path = g_file_get_path(file);
    if (!source_path) {
        show_message(GTK_WINDOW(state->window), "Restore failed",
                     "The selected backup is not a local file.");
        g_object_unref(file);
        return;
    }
    db_close();
    GFile *source_file = g_file_new_for_path(source_path);
    GFile *target = g_file_new_for_path(database_path);
    gboolean copied = g_file_copy(source_file, target, G_FILE_COPY_OVERWRITE,
                                  NULL, NULL, NULL, &error);
    if (!copied) {
        show_message(GTK_WINDOW(state->window), "Restore failed",
                     error ? error->message : "Could not restore backup.");
        g_clear_error(&error);
        if (!db_open(database_path))
            show_message(GTK_WINDOW(state->window), "Database error",
                         db_error());
    } else if (!db_open(database_path) || !db_init()) {
        show_message(GTK_WINDOW(state->window), "Database error",
                     db_error());
    } else {
        show_message(GTK_WINDOW(state->window), "Restore complete",
                     "Database restored.");
    }
    g_object_unref(file);
    g_object_unref(source_file);
    g_object_unref(target);
    g_free(source_path);
}

static void on_restore_backup(GtkButton *button, AppState *state) {
    (void)button;
    GtkFileDialog *dialog = gtk_file_dialog_new();
    gtk_file_dialog_set_title(dialog, "Restore Backup");
    gtk_file_dialog_open(dialog, GTK_WINDOW(state->window), NULL,
                         on_restore_file_selected, state);
    g_object_unref(dialog);
}

static void on_open_backup_folder(GtkButton *button, AppState *state) {
    (void)button;
    (void)state;
    GFile *folder = g_file_new_for_path(backups_dir);
    char *uri = g_file_get_uri(folder);
    g_app_info_launch_default_for_uri(uri, NULL, NULL);
    g_free(uri);
    g_object_unref(folder);
}

static void on_copy_system_info(GtkButton *button, AppState *state) {
    (void)button;
    char text[512];
    snprintf(text, sizeof(text),
             "AquaFlow %s\nBuild: %s %s\nGTK: %d.%d.%d\n"
             "SQLite: %s\nSchema: 1\n",
             APP_VERSION, __DATE__, __TIME__,
             gtk_get_major_version(), gtk_get_minor_version(),
             gtk_get_micro_version(), sqlite3_libversion());
    GdkClipboard *clipboard =
        gdk_display_get_clipboard(gtk_widget_get_display(state->window));
    gdk_clipboard_set_text(clipboard, text);
    show_message(GTK_WINDOW(state->window), "Copied",
                 "System information copied.");
}

static void on_check_updates(GtkButton *button, AppState *state) {
    (void)button;
    show_message(GTK_WINDOW(state->window), "Updates",
                 "You are up to date.");
}

static void refresh_account_fields(AppState *state) {
    if (state->account_name)
        gtk_editable_set_text(GTK_EDITABLE(state->account_name),
                              state->current_user.name);
    if (state->account_email)
        gtk_editable_set_text(GTK_EDITABLE(state->account_email),
                              state->current_user.email);
    if (state->account_email)
        gtk_widget_set_sensitive(
            state->account_email,
            g_strcmp0(state->current_user.auth_provider, "google") != 0);
    if (state->account_method) {
        const char *method =
            g_strcmp0(state->current_user.auth_provider, "google") == 0
                ? "Google"
                : "Email & Password";
        gtk_label_set_text(GTK_LABEL(state->account_method), method);
    }
}

static GtkWidget *create_settings_page(AppState *state) {
    GtkWidget *page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_margin_start(page, 24);
    gtk_widget_set_margin_end(page, 24);
    gtk_widget_set_margin_top(page, 24);
    gtk_widget_set_margin_bottom(page, 24);
    gtk_box_append(GTK_BOX(page),
                   make_page_title("Settings",
                                   "Account, preferences, tariffs and database"));

    GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_set_hexpand(layout, TRUE);
    gtk_widget_set_vexpand(layout, FALSE);
    GtkWidget *nav = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_widget_add_css_class(nav, "settings-nav");
    GtkWidget *content = gtk_stack_new();
    state->settings_stack = content;
    gtk_widget_set_hexpand(content, TRUE);
    gtk_widget_set_vexpand(content, FALSE);

    const char *names[] =
        {"account", "general", "tariffs", "database", "about"};
    const char *labels[] =
        {"Account", "General", "Tariffs & Alerts", "Database", "About"};
    for (int i = 0; i < 5; ++i) {
        GtkWidget *button =
            gtk_button_new_with_label(labels[i]);
        gtk_widget_add_css_class(button, "settings-nav-button");
        g_object_set_data_full(G_OBJECT(button), "settings-section",
                               g_strdup(names[i]), g_free);
        g_signal_connect(button, "clicked",
                         G_CALLBACK(on_settings_nav), content);
        gtk_box_append(GTK_BOX(nav), button);
    }
    gtk_box_append(GTK_BOX(layout), nav);

    gtk_box_append(GTK_BOX(layout), content);
    gtk_box_append(GTK_BOX(page), layout);

    GtkWidget *account = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_add_css_class(account, "settings-card");
    state->account_name = gtk_entry_new();
    state->account_email = gtk_entry_new();
    state->account_method = make_label(
        "Email & Password", "settings-value");
    gtk_box_append(GTK_BOX(account),
                   make_label("Account", "section-title"));
    gtk_box_append(GTK_BOX(account),
                   make_label("Role: Admin", "settings-value"));
    gtk_box_append(GTK_BOX(account), make_label("Name", "settings-label"));
    gtk_box_append(GTK_BOX(account), state->account_name);
    gtk_box_append(GTK_BOX(account), make_label("Email", "settings-label"));
    gtk_box_append(GTK_BOX(account), state->account_email);
    gtk_box_append(GTK_BOX(account),
                   make_label("Login method", "settings-label"));
    gtk_box_append(GTK_BOX(account), state->account_method);
    GtkWidget *save_account =
        make_action_button("Save account", "primary-button");
    g_signal_connect(save_account, "clicked",
                     G_CALLBACK(on_account_save), state);
    gtk_box_append(GTK_BOX(account), save_account);
    if (g_strcmp0(state->current_user.auth_provider, "local") == 0) {
        state->account_current_password = gtk_entry_new();
        state->account_new_password = gtk_entry_new();
        state->account_confirm_password = gtk_entry_new();
        gtk_entry_set_visibility(GTK_ENTRY(state->account_current_password),
                                 FALSE);
        gtk_entry_set_visibility(GTK_ENTRY(state->account_new_password),
                                 FALSE);
        gtk_entry_set_visibility(GTK_ENTRY(state->account_confirm_password),
                                 FALSE);
        gtk_box_append(GTK_BOX(account),
                       make_label("Change password", "section-title"));
        gtk_box_append(GTK_BOX(account), state->account_current_password);
        gtk_box_append(GTK_BOX(account), state->account_new_password);
        gtk_box_append(GTK_BOX(account), state->account_confirm_password);
        GtkWidget *change =
            make_action_button("Change password", "secondary-button");
        g_signal_connect(change, "clicked",
                         G_CALLBACK(on_change_password), state);
        gtk_box_append(GTK_BOX(account), change);
    }
    GtkWidget *switch_account =
        make_action_button("Switch account", "secondary-button");
    g_signal_connect(switch_account, "clicked",
                     G_CALLBACK(on_logout), state);
    GtkWidget *delete_account =
        make_action_button("Delete account", "danger-button");
    g_signal_connect(delete_account, "clicked",
                     G_CALLBACK(on_delete_account), state);
    gtk_box_append(GTK_BOX(account), switch_account);
    gtk_box_append(GTK_BOX(account), delete_account);
    gtk_stack_add_named(GTK_STACK(content), account, "account");

    GtkWidget *general = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(general, "settings-card");
    gtk_box_append(GTK_BOX(general),
                   make_label("General", "section-title"));
    gtk_box_append(GTK_BOX(general),
                   make_label("Currency", "settings-label"));
    state->settings_currency =
        gtk_drop_down_new_from_strings((const char *[]) {
            "SAR", "USD", "EUR", "GBP", "AED", "PKR", "INR", NULL});
    state->settings_decimals =
        gtk_drop_down_new_from_strings((const char *[]) {
            "0", "1", "2", NULL});
    gtk_box_append(GTK_BOX(general),
                   make_label("Decimal places", "settings-label"));
    state->settings_date_format =
        gtk_drop_down_new_from_strings((const char *[]) {
            "YYYY-MM-DD", "DD/MM/YYYY", "MM/DD/YYYY", NULL});
    gtk_box_append(GTK_BOX(general),
                   make_label("Date format", "settings-label"));
    state->settings_unit =
        gtk_drop_down_new_from_strings((const char *[]) {
            "m³", "liters", NULL});
    gtk_box_append(GTK_BOX(general),
                   make_label("Unit label", "settings-label"));
    state->settings_language =
        gtk_drop_down_new_from_strings((const char *[]) {
            "English", NULL});
    gtk_box_append(GTK_BOX(general),
                   make_label("Language", "settings-label"));
    gtk_box_append(GTK_BOX(general), state->settings_currency);
    gtk_box_append(GTK_BOX(general), state->settings_decimals);
    gtk_box_append(GTK_BOX(general), state->settings_date_format);
    gtk_box_append(GTK_BOX(general), state->settings_unit);
    gtk_box_append(GTK_BOX(general), state->settings_language);
    gtk_box_append(GTK_BOX(general),
                   make_label("Changing currency only changes the display "
                              "label, not stored amounts.",
                              "settings-note"));
    GtkWidget *save_general =
        make_action_button("Save General", "primary-button");
    g_signal_connect(save_general, "clicked",
                     G_CALLBACK(on_save_general), state);
    gtk_box_append(GTK_BOX(general), save_general);
    gtk_stack_add_named(GTK_STACK(content), general, "general");

    GtkWidget *tariffs = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(tariffs, "settings-card");
    gtk_box_append(GTK_BOX(tariffs),
                   make_label("Tariffs & Alerts", "section-title"));
    GtkWidget *tariff_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(tariff_grid), 12);
    gtk_grid_set_row_spacing(GTK_GRID(tariff_grid), 10);
    state->setting_tier1 = gtk_entry_new();
    state->setting_tier2 = gtk_entry_new();
    state->setting_tier3 = gtk_entry_new();
    state->setting_limit1 = gtk_entry_new();
    state->setting_limit2 = gtk_entry_new();
    state->setting_threshold = gtk_entry_new();
    const char *keys[] =
        {"tier1_rate", "tier2_rate", "tier3_rate",
         "tier1_limit", "tier2_limit", "alert_threshold"};
    GtkWidget *entries[] =
        {state->setting_tier1, state->setting_tier2, state->setting_tier3,
         state->setting_limit1, state->setting_limit2,
         state->setting_threshold};
    const char *tariff_labels[] =
        {"Tier 1 rate", "Tier 2 rate", "Tier 3 rate",
         "Tier 1 limit", "Tier 2 limit", "Excessive usage threshold"};
    for (int i = 0; i < 6; ++i) {
        char value[64] = "";
        db_setting_get(keys[i], value, sizeof(value));
        gtk_editable_set_text(GTK_EDITABLE(entries[i]), value);
        int column = (i % 2) * 2;
        int row = i / 2;
        gtk_grid_attach(GTK_GRID(tariff_grid),
                        make_label(tariff_labels[i], "settings-label"),
                        column, row, 1, 1);
        gtk_grid_attach(GTK_GRID(tariff_grid), entries[i],
                        column + 1, row, 1, 1);
    }
    gtk_box_append(GTK_BOX(tariffs), tariff_grid);
    GtkWidget *save_tariffs =
        make_action_button("Save Settings", "primary-button");
    g_signal_connect(save_tariffs, "clicked",
                     G_CALLBACK(on_settings_save), state);
    gtk_box_append(GTK_BOX(tariffs), save_tariffs);
    gtk_stack_add_named(GTK_STACK(content), tariffs, "tariffs");

    GtkWidget *database = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(database, "settings-card");
    gtk_box_append(GTK_BOX(database),
                   make_label("Database", "section-title"));
    gtk_box_append(GTK_BOX(database),
                   make_label(database_path, "settings-value"));
    GFile *database_file =
        g_file_new_for_path(database_path);
    GFileInfo *file_info =
        g_file_query_info(database_file, G_FILE_ATTRIBUTE_STANDARD_SIZE,
                          G_FILE_QUERY_INFO_NONE, NULL, NULL);
    char file_size[64] = "Unknown";
    if (file_info) {
        g_snprintf(file_size, sizeof(file_size), "%.2f KB",
                   (double)g_file_info_get_size(file_info) / 1024.0);
        g_object_unref(file_info);
    }
    g_object_unref(database_file);
    char database_details[512];
    Household households[500];
    MeterReading readings[500];
    Bill bills[500];
    snprintf(database_details, sizeof(database_details),
             "File size: %s\nSchema version: 1\nSQLite: %s\n"
             "Households: %d | Readings: %d | Bills: %d",
             file_size, sqlite3_libversion(),
             db_household_list(households, 500, ""),
             db_reading_list(readings, 500, ""),
             db_bill_list(bills, 500, ""));
    gtk_box_append(GTK_BOX(database),
                   make_label(database_details, "settings-value"));
    GtkWidget *backup =
        make_action_button("Create Backup", "secondary-button");
    GtkWidget *restore =
        make_action_button("Restore Backup", "secondary-button");
    GtkWidget *open_folder =
        make_action_button("Open backup folder", "secondary-button");
    g_signal_connect(backup, "clicked", G_CALLBACK(on_backup), state);
    g_signal_connect(restore, "clicked",
                     G_CALLBACK(on_restore_backup), state);
    g_signal_connect(open_folder, "clicked",
                     G_CALLBACK(on_open_backup_folder), state);
    gtk_box_append(GTK_BOX(database), backup);
    gtk_box_append(GTK_BOX(database), restore);
    gtk_box_append(GTK_BOX(database), open_folder);
    gtk_stack_add_named(GTK_STACK(content), database, "database");

    GtkWidget *about = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_add_css_class(about, "settings-card");
    gtk_box_append(GTK_BOX(about), make_label("About", "section-title"));
    gtk_box_append(GTK_BOX(about),
                   make_label("AquaFlow " APP_VERSION, "settings-value"));
    gtk_box_append(GTK_BOX(about),
                   make_label("GTK 4 / SQLite3", "settings-value"));
    gtk_box_append(GTK_BOX(about),
                   make_label("Developer: AquaFlow Team",
                              "settings-value"));
    gtk_box_append(GTK_BOX(about),
                   make_label("AquaFlow manages water consumption, "
                              "billing and alerts.",
                              "settings-value"));
    GtkWidget *check_updates =
        make_action_button("Check for updates", "secondary-button");
    GtkWidget *copy_info =
        make_action_button("Copy system info", "secondary-button");
    g_signal_connect(check_updates, "clicked",
                     G_CALLBACK(on_check_updates), state);
    g_signal_connect(copy_info, "clicked",
                     G_CALLBACK(on_copy_system_info), state);
    gtk_box_append(GTK_BOX(about), check_updates);
    gtk_box_append(GTK_BOX(about), copy_info);
    gtk_stack_add_named(GTK_STACK(content), about, "about");

    gtk_stack_set_visible_child_name(GTK_STACK(content), "account");
    refresh_account_fields(state);
    return page;
}

static void on_top_search(GtkEditable *editable, AppState *state) {
    const char *text = gtk_editable_get_text(editable);
    if (state->household_search) {
        gtk_editable_set_text(GTK_EDITABLE(state->household_search), text);
        gtk_stack_set_visible_child_name(GTK_STACK(state->stack), "households");
        gtk_label_set_text(GTK_LABEL(state->page_title), "Households");
    }
}

static void on_nav(GtkButton *button, AppState *state) {
    const char *name = g_object_get_data(G_OBJECT(button), "page-name");
    const char *title = g_object_get_data(G_OBJECT(button), "page-title");
    if (!name || !title) return;
    for (int i = 0; i < 8; ++i) {
        GtkWidget *nav = state->nav_buttons[i];
        GtkWidget *icon = g_object_get_data(G_OBJECT(nav), "nav-icon");
        const char *icon_path =
            g_object_get_data(G_OBJECT(nav), "nav-icon-path");
        gboolean active = nav == GTK_WIDGET(button);
        if (active) {
            gtk_widget_add_css_class(nav, "nav-button-active");
            set_icon(icon, icon_path, NAV_ICON);
        } else {
            gtk_widget_remove_css_class(nav, "nav-button-active");
            set_icon(icon, icon_path, NAV_ICON);
        }
    }
    gtk_stack_set_visible_child_name(GTK_STACK(state->stack), name);
    gtk_label_set_text(GTK_LABEL(state->page_title), title);
}

static void clear_logged_in_user(AppState *state) {
    memset(&state->current_user, 0, sizeof(state->current_user));
    profile_menu_set_user(state->profile_menu, "", "");
    profile_menu_set_photo(state->profile_menu, NULL);
    if (state->account_name)
        gtk_editable_set_text(GTK_EDITABLE(state->account_name), "");
    if (state->account_email)
        gtk_editable_set_text(GTK_EDITABLE(state->account_email), "");
    gtk_editable_set_text(GTK_EDITABLE(state->login_password), "");
    gtk_editable_set_text(GTK_EDITABLE(state->login_username), "");
    gtk_stack_set_visible_child_name(GTK_STACK(state->root_stack), "login");
}

static void on_logout(GtkButton *button, AppState *state) {
    (void)button;
    GtkWidget *confirm = gtk_label_new("Log out of AquaFlow?");
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Logout", confirm,
        "Logout", GTK_RESPONSE_YES, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    gtk_window_destroy(dialog);
    if (response == GTK_RESPONSE_YES)
        clear_logged_in_user(state);
}

static void open_account_settings(AppState *state) {
    refresh_account_fields(state);
    if (state->settings_stack)
        gtk_stack_set_visible_child_name(GTK_STACK(state->settings_stack),
                                         "account");
    gtk_stack_set_visible_child_name(GTK_STACK(state->stack), "settings");
    gtk_label_set_text(GTK_LABEL(state->page_title), "Settings");
}

static void on_profile_my_profile(GtkButton *button, AppState *state) {
    (void)button;
    open_account_settings(state);
}

static void on_profile_account_settings(GtkButton *button, AppState *state) {
    (void)button;
    open_account_settings(state);
}

static void on_profile_change_password(GtkButton *button, AppState *state) {
    (void)button;
    if (g_strcmp0(state->current_user.auth_provider, "google") == 0) {
        show_message(GTK_WINDOW(state->window), "Google account",
                     "This account uses Google login and has no AquaFlow password.");
        return;
    }
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(content),
                   make_label("Change Password", "section-title"));
    GtkWidget *current = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(current), "Current password");
    gtk_entry_set_visibility(GTK_ENTRY(current), FALSE);
    GtkWidget *new_password = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(new_password), "New password");
    gtk_entry_set_visibility(GTK_ENTRY(new_password), FALSE);
    GtkWidget *confirm_password = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(confirm_password),
                                    "Confirm new password");
    gtk_entry_set_visibility(GTK_ENTRY(confirm_password), FALSE);
    gtk_box_append(GTK_BOX(content),
                   make_label("Current password", "settings-label"));
    gtk_box_append(GTK_BOX(content), current);
    gtk_box_append(GTK_BOX(content),
                   make_label("New password", "settings-label"));
    gtk_box_append(GTK_BOX(content), new_password);
    gtk_box_append(GTK_BOX(content),
                   make_label("Confirm password", "settings-label"));
    gtk_box_append(GTK_BOX(content), confirm_password);
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Change Password", content,
        "Change", GTK_RESPONSE_OK, "Cancel", GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    int response = run_window(dialog, ok, cancel);
    char *current_text =
        g_strdup(gtk_editable_get_text(GTK_EDITABLE(current)));
    char *new_text =
        g_strdup(gtk_editable_get_text(GTK_EDITABLE(new_password)));
    char *confirm_text =
        g_strdup(gtk_editable_get_text(GTK_EDITABLE(confirm_password)));
    gtk_window_destroy(dialog);
    if (response != GTK_RESPONSE_OK) {
        g_free(current_text);
        g_free(new_text);
        g_free(confirm_text);
        return;
    }
    if (strlen(new_text) < 8) {
        show_message(GTK_WINDOW(state->window), "Invalid password",
                     "New password must be at least 8 characters.");
        g_free(current_text);
        g_free(new_text);
        g_free(confirm_text);
        return;
    }
    if (strcmp(new_text, confirm_text) != 0) {
        show_message(GTK_WINDOW(state->window), "Invalid password",
                     "Passwords do not match.");
        g_free(current_text);
        g_free(new_text);
        g_free(confirm_text);
        return;
    }
    if (!db_user_change_password(state->current_user.id, current_text,
                                 new_text)) {
        g_printerr("AquaFlow: password change failed: %s\n", db_error());
        show_message(GTK_WINDOW(state->window), "Could not change password",
                     "Current password is incorrect or the password could not be saved.");
        g_free(current_text);
        g_free(new_text);
        g_free(confirm_text);
        return;
    }
    g_free(current_text);
    g_free(new_text);
    g_free(confirm_text);
    show_message(GTK_WINDOW(state->window), "Saved",
                 "Password changed.");
}

static void on_profile_help(GtkButton *button, AppState *state) {
    (void)button;
    GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_box_append(GTK_BOX(content),
                   make_label("Help & Support", "section-title"));
    gtk_box_append(GTK_BOX(content),
                   make_label("AquaFlow 1.0", "settings-value"));
    gtk_box_append(GTK_BOX(content),
                   make_label("Support: support@aquaflow.example",
                              "page-subtitle"));
    GtkWidget *ok = NULL, *cancel = NULL;
    GtkWindow *dialog = make_dialog_window(
        GTK_WINDOW(state->window), "Help & Support", content,
        "Close", GTK_RESPONSE_OK, NULL, GTK_RESPONSE_CANCEL,
        &ok, &cancel);
    run_window(dialog, ok, cancel);
    gtk_window_destroy(dialog);
}

static void google_config_free(GoogleOAuthConfig *config) {
    if (!config) return;
    g_free(config->client_id);
    g_free(config->client_secret);
    g_free(config->auth_uri);
    g_free(config->token_uri);
    g_free(config);
}

static void google_profile_free(GoogleProfile *profile) {
    if (!profile) return;
    g_free(profile->google_id);
    g_free(profile->email);
    g_free(profile->name);
    g_free(profile->avatar_url);
    if (profile->avatar_pixbuf)
        g_object_unref(profile->avatar_pixbuf);
    g_free(profile);
}

static GtkWidget *current_google_error_label(AppState *state) {
    const char *view = gtk_stack_get_visible_child_name(
        GTK_STACK(state->login_view_stack));
    return g_strcmp0(view, "signup") == 0
               ? state->signup_google_error
               : state->google_error;
}

static void clear_google_errors(AppState *state) {
    gtk_widget_set_visible(state->google_error, FALSE);
    gtk_widget_set_visible(state->signup_google_error, FALSE);
}

static gboolean load_google_config(GoogleOAuthConfig **out, GError **error) {
    char *path = g_strdup(google_oauth_path);
    gboolean exists = g_file_test(path, G_FILE_TEST_EXISTS);
    g_printerr("Google OAuth: config path=%s, found=%s\n",
               path, exists ? "yes" : "no");
    char *contents = NULL;
    gsize length = 0;
    if (!g_file_get_contents(path, &contents, &length, error)) {
        g_free(path);
        if (*error &&
            g_error_matches(*error, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
            g_clear_error(error);
            g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                        "Google login is not configured. "
                        "Add %s.", google_oauth_path);
        }
        return FALSE;
    }
    g_free(path);

    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, contents, (gssize)length, error)) {
        g_free(contents);
        g_object_unref(parser);
        return FALSE;
    }
    g_free(contents);
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "google_oauth.json must contain a JSON object");
        g_object_unref(parser);
        return FALSE;
    }
    JsonObject *root_object = json_node_get_object(root);
    JsonObject *object =
        json_object_has_member(root_object, "installed")
        ? json_object_get_object_member(root_object, "installed")
        : root_object;
    const char *client_id =
        json_object_get_string_member(object, "client_id");
    const char *client_secret =
        json_object_has_member(object, "client_secret")
        ? json_object_get_string_member(object, "client_secret") : "";
    const char *auth_uri =
        json_object_get_string_member(object, "auth_uri");
    const char *token_uri =
        json_object_get_string_member(object, "token_uri");
    if (!client_id || !*client_id || !auth_uri || !*auth_uri ||
        !token_uri || !*token_uri) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "google_oauth.json is missing installed client_id, "
                    "auth_uri or token_uri");
        g_object_unref(parser);
        return FALSE;
    }
    GoogleOAuthConfig *config = g_new0(GoogleOAuthConfig, 1);
    config->client_id = g_strdup(client_id);
    config->client_secret = g_strdup(client_secret ? client_secret : "");
    config->auth_uri = g_strdup(auth_uri);
    config->token_uri = g_strdup(token_uri);
    char *client_id_prefix = g_strndup(client_id, 8);
    g_printerr("Google OAuth: parsed client_id prefix=%s\n",
               client_id_prefix);
    g_free(client_id_prefix);
    *out = config;
    g_object_unref(parser);
    return TRUE;
}

static char *base64_url_encode(const guchar *bytes, gsize length) {
    char *encoded = g_base64_encode(bytes, length);
    for (char *p = encoded; *p; ++p) {
        if (*p == '+') *p = '-';
        if (*p == '/') *p = '_';
    }
    char *padding = strchr(encoded, '=');
    if (padding) *padding = '\0';
    return encoded;
}

static char *make_pkce_verifier(void) {
    char *uuid1 = g_uuid_string_random();
    char *uuid2 = g_uuid_string_random();
    char **parts1 = g_strsplit(uuid1, "-", -1);
    char **parts2 = g_strsplit(uuid2, "-", -1);
    char *part1 = g_strjoinv("", parts1);
    char *part2 = g_strjoinv("", parts2);
    char *verifier = g_strconcat(part1, part2, NULL);
    g_free(uuid1);
    g_free(uuid2);
    g_strfreev(parts1);
    g_strfreev(parts2);
    g_free(part1);
    g_free(part2);
    return verifier;
}

static char *make_pkce_challenge(const char *verifier) {
    GChecksum *checksum = g_checksum_new(G_CHECKSUM_SHA256);
    g_checksum_update(checksum, (const guchar *)verifier,
                      (gssize)strlen(verifier));
    guchar digest[32];
    gsize digest_length = sizeof(digest);
    g_checksum_get_digest(checksum, digest, &digest_length);
    g_checksum_free(checksum);
    return base64_url_encode(digest, digest_length);
}

static char *url_encode(const char *text) {
    return g_uri_escape_string(text, NULL, TRUE);
}

static size_t curl_write_byte_array(char *ptr, size_t size, size_t nmemb,
                                    void *userdata) {
    GByteArray *response = userdata;
    size_t length = size * nmemb;
    g_byte_array_append(response, (const guint8 *)ptr, (guint)length);
    return length;
}

static int curl_cancel_progress(void *userdata,
                                curl_off_t dltotal,
                                curl_off_t dlnow,
                                curl_off_t ultotal,
                                curl_off_t ulnow) {
    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    GCancellable *cancellable = userdata;
    return cancellable && g_cancellable_is_cancelled(cancellable) ? 1 : 0;
}

static GBytes *http_request_bytes(const char *host, const char *method,
                                  const char *path, const char *body,
                                  GCancellable *cancellable,
                                  GError **error) {
    static gsize curl_init_once = 0;
    if (g_once_init_enter(&curl_init_once)) {
        CURLcode init_result = curl_global_init(CURL_GLOBAL_DEFAULT);
        g_once_init_leave(&curl_init_once, init_result == CURLE_OK ? 1 : 2);
    }
    if (curl_init_once != 1) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Secure Google connection could not be initialized");
        return NULL;
    }

    CURL *curl = curl_easy_init();
    if (!curl) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Secure Google connection could not be initialized");
        return NULL;
    }

    char *url = g_strdup_printf("https://%s%s", host, path);
    GByteArray *response = g_byte_array_new();
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "AquaFlow/1.0");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,
                     curl_write_byte_array);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, response);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION,
                     curl_cancel_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, cancellable);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    if (body) {
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                         (long)strlen(body));
    }

    CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    g_free(url);

    if (result != CURLE_OK) {
        g_printerr("Google OAuth: libcurl error=%d message=%s\n",
                   (int)result, curl_easy_strerror(result));
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
                    "Secure Google connection failed");
        g_byte_array_free(response, TRUE);
        return NULL;
    }

    GString *raw_response = g_string_new(NULL);
    g_string_append_printf(raw_response, "HTTP/1.1 %ld OK\r\n\r\n",
                           status);
    g_string_append_len(raw_response,
                        (const char *)response->data, response->len);
    g_byte_array_free(response, TRUE);
    gsize response_length = raw_response->len;
    char *response_data = g_string_free(raw_response, FALSE);
    return g_bytes_new_take(response_data, response_length);
}

static GBytes *http_request_uri_bytes(const char *uri,
                                      const char *method,
                                      const char *body,
                                      GCancellable *cancellable,
                                      GError **error);

static char *http_request_uri(const char *uri, const char *method,
                              const char *body,
                              GCancellable *cancellable,
                              GError **error) {
    GBytes *bytes =
        http_request_uri_bytes(uri, method, body, cancellable, error);
    if (!bytes) return NULL;
    gsize length = 0;
    const guint8 *data = g_bytes_get_data(bytes, &length);
    char *result = g_malloc(length + 1);
    memcpy(result, data, length);
    result[length] = '\0';
    g_bytes_unref(bytes);
    return result;
}

static GBytes *http_request_uri_bytes(const char *uri,
                                      const char *method,
                                      const char *body,
                                      GCancellable *cancellable,
                                      GError **error) {
    GUri *parsed = g_uri_parse(uri, G_URI_FLAGS_NONE, error);
    if (!parsed) return NULL;
    const char *host = g_uri_get_host(parsed);
    const char *path = g_uri_get_path(parsed);
    const char *query = g_uri_get_query(parsed);
    char *request_path =
        query ? g_strdup_printf("%s?%s", path, query) : g_strdup(path);
    GBytes *result =
        http_request_bytes(host, method, request_path, body,
                           cancellable, error);
    g_free(request_path);
    g_uri_unref(parsed);
    return result;
}

static char *http_response_body(const char *response) {
    const char *separator = strstr(response, "\r\n\r\n");
    if (!separator) return NULL;
    return g_strdup(separator + 4);
}

static guint http_response_status(const char *response) {
    if (!response || !g_ascii_strncasecmp(response, "HTTP/", 5)) {
        const char *status = strchr(response ? response : "", ' ');
        if (!status) return 0;
        return (guint)g_ascii_strtoull(status + 1, NULL, 10);
    }
    return 0;
}

static gboolean parse_google_error_response(const char *json,
                                             char **error_code,
                                             char **error_description) {
    if (!json || !*json) return FALSE;
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, NULL)) {
        g_object_unref(parser);
        return FALSE;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_object_unref(parser);
        return FALSE;
    }
    JsonObject *object = json_node_get_object(root);
    if (json_object_has_member(object, "error")) {
        const char *value = json_object_get_string_member(object, "error");
        if (value) *error_code = g_strdup(value);
    }
    if (json_object_has_member(object, "error_description")) {
        const char *value =
            json_object_get_string_member(object, "error_description");
        if (value) *error_description = g_strdup(value);
    }
    g_object_unref(parser);
    return *error_code != NULL;
}

static GBytes *http_response_body_bytes(GBytes *response) {
    gsize length = 0;
    const guint8 *data = g_bytes_get_data(response, &length);
    const char *separator =
        g_strstr_len((const char *)data, (gssize)length, "\r\n\r\n");
    if (!separator) return NULL;
    gsize offset = (gsize)(separator - (const char *)data) + 4;
    return g_bytes_new_from_bytes(response, offset, length - offset);
}

static GdkPixbuf *decode_pixbuf_bytes(GBytes *bytes) {
    GdkPixbufLoader *loader = gdk_pixbuf_loader_new();
    gsize length = 0;
    const guint8 *data = g_bytes_get_data(bytes, &length);
    GError *error = NULL;
    if (!gdk_pixbuf_loader_write(loader, data, length, &error) ||
        !gdk_pixbuf_loader_close(loader, &error)) {
        if (error) g_error_free(error);
        g_object_unref(loader);
        return NULL;
    }
    GdkPixbuf *pixbuf = gdk_pixbuf_loader_get_pixbuf(loader);
    if (pixbuf) g_object_ref(pixbuf);
    g_object_unref(loader);
    return pixbuf;
}

static gboolean parse_json_string(const char *json, const char *member,
                                  char **out, GError **error) {
    JsonParser *parser = json_parser_new();
    if (!json_parser_load_from_data(parser, json, -1, error)) {
        g_object_unref(parser);
        return FALSE;
    }
    JsonNode *root = json_parser_get_root(parser);
    if (!root || !JSON_NODE_HOLDS_OBJECT(root)) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "OAuth response is not a JSON object");
        g_object_unref(parser);
        return FALSE;
    }
    JsonObject *object = json_node_get_object(root);
    const char *value = json_object_get_string_member(object, member);
    if (!value) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "OAuth response missing %s", member);
        g_object_unref(parser);
        return FALSE;
    }
    *out = g_strdup(value);
    g_object_unref(parser);
    return TRUE;
}

static char *url_decode(const char *value) {
    char *plus_fixed = g_strdup(value);
    g_strdelimit(plus_fixed, "+", ' ');
    char *decoded = g_uri_unescape_string(plus_fixed, NULL);
    g_free(plus_fixed);
    return decoded;
}

static char *query_value(const char *request, const char *key) {
    const char *query_start = strchr(request, '?');
    if (!query_start) return NULL;
    const char *query_end = strchr(query_start, ' ');
    if (!query_end) query_end = request + strlen(request);
    char *query = g_strndup(query_start + 1,
                            (gsize)(query_end - query_start - 1));
    char **pairs = g_strsplit(query, "&", -1);
    char *result = NULL;
    for (int i = 0; pairs[i]; ++i) {
        char **parts = g_strsplit(pairs[i], "=", 2);
        if (parts[0] && parts[1] && g_strcmp0(parts[0], key) == 0) {
            result = url_decode(parts[1]);
            g_strfreev(parts);
            break;
        }
        g_strfreev(parts);
    }
    g_strfreev(pairs);
    g_free(query);
    return result;
}

static gboolean listen_for_oauth_code(const char *expected_state,
                                      char **code,
                                      GCancellable *cancellable,
                                      guint *port, const char *client_id,
                                      const char *challenge,
                                      const char *auth_uri,
                                      GError **error) {
    GSocketListener *listener = g_socket_listener_new();
    GInetAddress *address = g_inet_address_new_loopback(
        G_SOCKET_FAMILY_IPV4);
    GSocketAddress *listen_address =
        g_inet_socket_address_new(address, 0);
    GSocketAddress *effective = NULL;
    if (!g_socket_listener_add_address(listener,
                                       listen_address,
                                       G_SOCKET_TYPE_STREAM,
                                       G_SOCKET_PROTOCOL_TCP,
                                       NULL, &effective, error)) {
        g_object_unref(listen_address);
        g_object_unref(address);
        g_socket_listener_close(listener);
        g_object_unref(listener);
        return FALSE;
    }
    *port = (guint)g_inet_socket_address_get_port(
        G_INET_SOCKET_ADDRESS(effective));
    g_printerr("Google OAuth: listener port=%u\n", *port);
    g_object_unref(effective);
    g_object_unref(listen_address);
    g_object_unref(address);

    char *redirect_uri =
        g_strdup_printf("http://127.0.0.1:%u", *port);
    char *auth_url = g_strdup_printf(
        "%s?client_id=%s&redirect_uri=%s&response_type=code&"
        "scope=openid%%20email%%20profile&code_challenge=%s&"
        "code_challenge_method=S256&state=%s",
        auth_uri,
        url_encode(client_id),
        url_encode(redirect_uri),
        url_encode(challenge),
        url_encode(expected_state));
    GAppLaunchContext *launch_context = g_app_launch_context_new();
    gboolean browser_launched =
        g_app_info_launch_default_for_uri(auth_url, launch_context, error);
    g_object_unref(launch_context);
    g_printerr("Google OAuth: browser launch result=%s\n",
               browser_launched ? "yes" : "no");
    if (!browser_launched) {
        g_free(auth_url);
        g_free(redirect_uri);
        g_socket_listener_close(listener);
        g_object_unref(listener);
        return FALSE;
    }
    g_free(auth_url);
    g_free(redirect_uri);

    GSocketConnection *connection =
        g_socket_listener_accept(listener, NULL, cancellable, error);
    if (!connection) {
        g_socket_listener_close(listener);
        g_object_unref(listener);
        return FALSE;
    }
    GInputStream *input =
        g_io_stream_get_input_stream(G_IO_STREAM(connection));
    guchar request_buffer[8192] = {0};
    gssize request_length =
        g_input_stream_read(input, request_buffer,
                            sizeof(request_buffer) - 1,
                            cancellable, error);
    if (request_length < 0) {
        g_object_unref(connection);
        g_socket_listener_close(listener);
        g_object_unref(listener);
        return FALSE;
    }
    char *request = g_strndup((char *)request_buffer,
                              (gsize)request_length);
    char *returned_state = query_value(request, "state");
    char *returned_code = query_value(request, "code");
    char *callback_error = query_value(request, "error");
    gboolean callback_denied = callback_error != NULL;
    gboolean state_match =
        returned_state &&
        g_strcmp0(returned_state, expected_state) == 0;
    g_printerr("Google OAuth: code received=%s, state match=%s\n",
               returned_code ? "yes" : "no",
               state_match ? "yes" : "no");
    if (callback_error) {
        char *callback_description = query_value(request,
                                                 "error_description");
        g_printerr("Google OAuth: callback error=%s, description=%s\n",
                   callback_error,
                   callback_description ? callback_description : "");
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Google login denied: %s",
                    callback_description ? callback_description :
                                            callback_error);
        g_free(callback_description);
        g_free(callback_error);
    }
    gboolean valid = returned_code && returned_state &&
                    g_strcmp0(returned_state, expected_state) == 0;
    if (!valid && !callback_denied) {
        g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "OAuth callback state or code was invalid");
    }

    const char *response =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/html; charset=utf-8\r\n"
        "Connection: close\r\n\r\n"
        "<html><body><h2>Login successful</h2>"
        "<p>You can close this tab and return to AquaFlow.</p>"
        "</body></html>";
    GOutputStream *output =
        g_io_stream_get_output_stream(G_IO_STREAM(connection));
    gsize written = 0;
    g_output_stream_write_all(output, response, strlen(response),
                              &written, cancellable, NULL);
    g_io_stream_close(G_IO_STREAM(connection), cancellable, NULL);
    g_object_unref(connection);
    g_socket_listener_close(listener);
    g_object_unref(listener);
    g_free(request);
    g_free(returned_state);
    if (valid) {
        *code = returned_code;
    } else {
        g_free(returned_code);
    }
    return valid;
}

static void google_oauth_thread(GTask *task, gpointer source_object,
                                gpointer task_data, GCancellable *cancellable) {
    (void)source_object;
    (void)task_data;
    GError *error = NULL;
    GTlsBackend *tls_backend = g_tls_backend_get_default();
    g_printerr("Google OAuth: TLS backend available=%s\n",
               tls_backend && g_tls_backend_supports_tls(tls_backend)
                   ? "yes" : "no");
    if (g_task_return_error_if_cancelled(task)) return;
    GoogleOAuthConfig *config = NULL;
    if (!load_google_config(&config, &error)) {
        g_task_return_error(task, error);
        return;
    }

    char *verifier = make_pkce_verifier();
    char *challenge = make_pkce_challenge(verifier);
    char *state = g_uuid_string_random();
    guint port = 0;
    char *code = NULL;
    if (!listen_for_oauth_code(state, &code, cancellable, &port,
                               config->client_id, challenge,
                               config->auth_uri, &error)) {
        g_task_return_error(task, error);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        return;
    }
    if (g_task_return_error_if_cancelled(task)) {
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        return;
    }

    char *redirect_uri =
        g_strdup_printf("http://127.0.0.1:%u", port);

    char *token_body = g_strdup_printf(
        "code=%s&client_id=%s&client_secret=%s&redirect_uri=%s&"
        "grant_type=authorization_code&code_verifier=%s",
        url_encode(code),
        url_encode(config->client_id),
        url_encode(config->client_secret),
        url_encode(redirect_uri),
        url_encode(verifier));
    char *token_response =
        http_request_uri(config->token_uri, "POST", token_body,
                         cancellable, &error);
    g_free(token_body);
    if (!token_response) {
        g_printerr("Google OAuth: token exchange request failed: %s\n",
                   error && error->message ? error->message :
                                             "unknown error");
        g_task_return_error(task, error);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    char *token_json = http_response_body(token_response);
    guint token_status = http_response_status(token_response);
    g_printerr("Google OAuth: token exchange HTTP status=%u\n",
               token_status);
    g_free(token_response);
    if (!token_json) {
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Token exchange failed: invalid HTTP response");
        g_task_return_error(task, error);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    if (token_status < 200 || token_status >= 300) {
        char *google_error = NULL;
        char *google_description = NULL;
        parse_google_error_response(token_json, &google_error,
                                    &google_description);
        g_printerr("Google OAuth: token error=%s, error_description=%s\n",
                   google_error ? google_error : "",
                   google_description ? google_description : "");
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Token exchange failed: %s",
                    google_error ? google_error :
                                   "HTTP status");
        g_free(google_error);
        g_free(google_description);
        g_task_return_error(task, error);
        g_free(token_json);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    char *access_token = NULL;
    if (!parse_json_string(token_json, "access_token",
                           &access_token, &error)) {
        g_task_return_error(task, error);
        g_free(token_json);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    g_free(token_json);

    char *profile_uri =
        g_strdup_printf("https://openidconnect.googleapis.com/v1/userinfo?"
                        "access_token=%s", url_encode(access_token));
    char *profile_response =
        http_request_uri(profile_uri, "GET", NULL, cancellable, &error);
    g_free(profile_uri);
    g_free(access_token);
    if (!profile_response) {
        g_task_return_error(task, error);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    char *profile_json = http_response_body(profile_response);
    guint profile_status = http_response_status(profile_response);
    g_printerr("Google OAuth: userinfo HTTP status=%u\n", profile_status);
    g_free(profile_response);
    if (!profile_json) {
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Userinfo request failed: invalid HTTP response");
        g_task_return_error(task, error);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    if (profile_status < 200 || profile_status >= 300) {
        char *google_error = NULL;
        char *google_description = NULL;
        parse_google_error_response(profile_json, &google_error,
                                    &google_description);
        g_printerr("Google OAuth: userinfo error=%s, description=%s\n",
                   google_error ? google_error : "",
                   google_description ? google_description : "");
        g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                    "Userinfo request failed: %s",
                    google_error ? google_error : "HTTP status");
        g_free(google_error);
        g_free(google_description);
        g_task_return_error(task, error);
        g_free(profile_json);
        google_config_free(config);
        g_free(verifier);
        g_free(challenge);
        g_free(state);
        g_free(code);
        g_free(redirect_uri);
        return;
    }
    GoogleProfile *profile = g_new0(GoogleProfile, 1);
    profile->avatar_url = g_strdup("");
    gboolean parsed =
        parse_json_string(profile_json, "sub", &profile->google_id, &error) &&
        parse_json_string(profile_json, "email", &profile->email, &error) &&
        parse_json_string(profile_json, "name", &profile->name, &error);
    JsonParser *parser = json_parser_new();
    if (json_parser_load_from_data(parser, profile_json, -1, NULL)) {
        JsonNode *root = json_parser_get_root(parser);
        if (root && JSON_NODE_HOLDS_OBJECT(root)) {
            JsonObject *object = json_node_get_object(root);
            if (json_object_has_member(object, "picture"))
                profile->avatar_url =
                    g_strdup(json_object_get_string_member(object,
                                                           "picture"));
        }
    }
    g_object_unref(parser);
    g_free(profile_json);
    if (parsed && profile->avatar_url && *profile->avatar_url) {
        GBytes *avatar_response =
            http_request_uri_bytes(profile->avatar_url, "GET", NULL,
                                   cancellable, NULL);
        if (avatar_response) {
            GBytes *avatar_body =
                http_response_body_bytes(avatar_response);
            g_bytes_unref(avatar_response);
            if (avatar_body) {
                profile->avatar_pixbuf = decode_pixbuf_bytes(avatar_body);
                g_bytes_unref(avatar_body);
            }
        }
    }
    if (!parsed) {
        google_profile_free(profile);
        g_task_return_error(task, error);
    } else {
        g_task_return_pointer(task, profile, (GDestroyNotify)google_profile_free);
    }
    google_config_free(config);
    g_free(verifier);
    g_free(challenge);
    g_free(state);
    g_free(code);
    g_free(redirect_uri);
}

static gboolean google_timeout(gpointer data) {
    AppState *state = data;
    state->google_timeout_id = 0;
    state->google_timed_out = TRUE;
    g_cancellable_cancel(state->google_cancellable);
    return G_SOURCE_REMOVE;
}

static void on_google_cancel(GtkButton *button, AppState *state) {
    (void)button;
    state->google_timed_out = FALSE;
    g_cancellable_cancel(state->google_cancellable);
}

static void google_oauth_complete(GObject *source, GAsyncResult *result,
                                  gpointer data) {
    (void)source;
    AppState *state = data;
    if (state->google_timeout_id) {
        g_source_remove(state->google_timeout_id);
        state->google_timeout_id = 0;
    }
    gtk_widget_set_visible(state->google_spinner, FALSE);
    gtk_widget_set_visible(state->google_cancel_button, FALSE);
    gtk_widget_set_sensitive(state->google_button, TRUE);

    GError *error = NULL;
    GoogleProfile *profile =
        g_task_propagate_pointer(G_TASK(result), &error);
    if (profile) {
        User user;
        if (db_google_user_get_or_create(profile->google_id,
                                         profile->email, profile->name,
                                         profile->avatar_url, &user)) {
            state->current_user = user;
            profile_menu_set_user(state->profile_menu, user.name, user.email);
            refresh_account_fields(state);
            profile_menu_set_photo(state->profile_menu, NULL);
            if (profile->avatar_pixbuf) {
                profile_menu_set_photo(state->profile_menu,
                                       profile->avatar_pixbuf);
            }
            gtk_widget_set_visible(state->login_error, FALSE);
            clear_google_errors(state);
            gtk_stack_set_visible_child_name(GTK_STACK(state->root_stack),
                                             "app");
        } else {
            GtkWidget *error_label = current_google_error_label(state);
            gtk_label_set_text(GTK_LABEL(error_label),
                               "Could not save the Google account.");
            gtk_widget_set_visible(error_label, TRUE);
        }
        google_profile_free(profile);
    } else {
        const char *message = "Google login failed. Please try again.";
        if (state->google_timed_out) {
            message = "Google login timed out. Please try again.";
        } else if (error &&
                   g_error_matches(error, G_IO_ERROR,
                                   G_IO_ERROR_CANCELLED)) {
            message = "Google login was cancelled.";
        } else if (error &&
                   (g_error_matches(error, G_IO_ERROR,
                                    G_IO_ERROR_NETWORK_UNREACHABLE) ||
                    g_error_matches(error, G_IO_ERROR,
                                    G_IO_ERROR_HOST_NOT_FOUND))) {
            message = "No internet connection. Check your network and try again.";
        } else if (error &&
                   g_error_matches(error, G_IO_ERROR,
                                   G_IO_ERROR_TIMED_OUT)) {
            message = "Google login timed out. Please try again.";
        } else if (error &&
                   g_error_matches(error, G_IO_ERROR,
                                   G_IO_ERROR_CONNECTION_REFUSED)) {
            message = "Could not reach Google. Please try again.";
        } else if (error &&
                   g_error_matches(error, G_IO_ERROR,
                                   G_IO_ERROR_FAILED)) {
            message =
                "Secure Google connection failed. Check TLS setup and try again.";
        } else if (error && error->message) {
            message = error->message;
        }
        GtkWidget *error_label = current_google_error_label(state);
        gtk_label_set_text(GTK_LABEL(error_label), message);
        gtk_widget_set_visible(error_label, TRUE);
    }
    if (error) g_error_free(error);
    g_clear_object(&state->google_cancellable);
    state->google_timed_out = FALSE;
}

static void google_login_start(AppState *state) {
    gtk_widget_set_visible(state->login_error, FALSE);
    clear_google_errors(state);
    gtk_widget_set_visible(state->google_spinner, TRUE);
    gtk_spinner_start(GTK_SPINNER(state->google_spinner));
    gtk_widget_set_visible(state->google_cancel_button, TRUE);
    gtk_widget_set_sensitive(state->google_button, FALSE);
    state->google_timed_out = FALSE;
    g_clear_object(&state->google_cancellable);
    state->google_cancellable = g_cancellable_new();
    state->google_timeout_id =
        g_timeout_add_seconds(120, google_timeout, state);

    GTask *task = g_task_new(NULL, state->google_cancellable,
                             google_oauth_complete, state);
    g_task_run_in_thread(task, google_oauth_thread);
    g_object_unref(task);
}

static void on_google_login(GtkButton *button, AppState *state) {
    (void)button;
    google_login_start(state);
}

static void on_forgot_password(GtkButton *button, AppState *state) {
    (void)button;
    show_message(GTK_WINDOW(state->window), "Forgot password",
                 "Contact your AquaFlow administrator to reset your password.");
}

static gboolean valid_email(const char *email) {
    const char *at = strchr(email, '@');
    if (!at || at == email || !at[1]) return FALSE;
    return strchr(at + 1, '.') != NULL;
}

static void on_signin_view(GtkButton *button, AppState *state) {
    (void)button;
    gtk_stack_set_visible_child_name(GTK_STACK(state->login_view_stack),
                                     "signin");
}

static void on_create_account(GtkButton *button, AppState *state) {
    (void)button;
    char *name = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(state->signup_name)));
    char *email = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(state->signup_email)));
    char *password = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(state->signup_password)));
    char *confirm = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(state->signup_confirm)));
    g_strstrip(name);
    g_strstrip(email);
    g_strstrip(password);
    g_strstrip(confirm);
    const char *error = NULL;
    if (!*name || !*email || !*password || !*confirm) {
        error = "Complete all fields.";
    } else if (!valid_email(email)) {
        error = "Enter a valid email address.";
    } else if (strlen(password) < 8) {
        error = "Password must be at least 8 characters.";
    } else if (strcmp(password, confirm) != 0) {
        error = "Passwords do not match.";
    } else if (!db_user_create(name, email, password)) {
        error = "An account with this email already exists.";
    }
    if (error) {
        gtk_label_set_text(GTK_LABEL(state->signup_error), error);
        gtk_widget_set_visible(state->signup_error, TRUE);
        g_free(name);
        g_free(email);
        g_free(password);
        g_free(confirm);
        return;
    }

    User user;
    if (!db_user_auth(email, password, &user)) {
        gtk_label_set_text(GTK_LABEL(state->signup_error),
                           "Account created, but sign-in failed.");
        gtk_widget_set_visible(state->signup_error, TRUE);
        g_free(name);
        g_free(email);
        g_free(password);
        g_free(confirm);
        return;
    }
    g_free(name);
    g_free(email);
    g_free(password);
    g_free(confirm);
    state->current_user = user;
    profile_menu_set_user(state->profile_menu, user.name, user.email);
    refresh_account_fields(state);
    gtk_stack_set_visible_child_name(GTK_STACK(state->root_stack), "app");
}

static void on_signup(GtkButton *button, AppState *state) {
    (void)button;
    gtk_stack_set_visible_child_name(GTK_STACK(state->login_view_stack),
                                     "signup");
}

static void on_password_toggle(GtkButton *button, GtkEntry *entry) {
    gboolean visible = gtk_entry_get_visibility(entry);
    gtk_entry_set_visibility(entry, !visible);
    GtkWidget *icon =
        gtk_image_new_from_icon_name(visible ? "view-reveal-symbolic"
                                             : "view-conceal-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 18);
    gtk_button_set_child(GTK_BUTTON(button), icon);
}

static gboolean login_check_timeout(gpointer data) {
    LoginRequest *request = data;
    AppState *state = request->state;
    User user;
    gboolean valid = db_user_auth(request->username, request->password,
                                  &user);
    // DEBUG: Report the database authentication result without logging credentials.
    g_print("DEBUG: sign-in query result=%s\n", valid ? "success" : "failure");
    if (!valid) {
        // DEBUG: Distinguish an unknown user, a wrong password, and database errors.
        g_print("DEBUG: sign-in failure reason=%s\n", db_error());
    }
    gtk_spinner_stop(GTK_SPINNER(state->login_spinner));
    gtk_widget_set_visible(state->login_spinner, FALSE);
    state->login_in_progress = FALSE;

    if (valid) {
        state->current_user = user;
        profile_menu_set_user(state->profile_menu, user.name, user.email);
        refresh_account_fields(state);
        gtk_widget_set_visible(state->login_error, FALSE);
        gtk_editable_set_text(GTK_EDITABLE(state->login_password), "");
        gtk_stack_set_visible_child_name(GTK_STACK(state->root_stack), "app");
        gtk_window_present(GTK_WINDOW(state->window));
    } else {
        const char *reason = db_error();
        char *message =
            g_strcmp0(reason, "User not found") == 0 ||
                    g_strcmp0(reason, "Wrong password") == 0
                ? g_strdup("Invalid username/email or password.")
                : g_strdup_printf("Sign in failed: %s", reason);
        gtk_label_set_text(GTK_LABEL(state->login_error), message);
        g_free(message);
        gtk_widget_set_visible(state->login_error, TRUE);
    }
    g_free(request->username);
    g_free(request->password);
    g_free(request);
    return G_SOURCE_REMOVE;
}

static void on_login(GtkButton *button, AppState *state) {
    (void)button;
    // DEBUG: Confirm the Sign in button or an entry's activate signal reached this handler.
    g_print("DEBUG: sign-in callback entered\n");
    if (state->login_in_progress) return;
    gtk_label_set_text(GTK_LABEL(state->login_error), "");
    gtk_widget_set_visible(state->login_error, FALSE);
    clear_google_errors(state);

    char *username = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(state->login_username)));
    char *password = g_strdup(gtk_editable_get_text(
        GTK_EDITABLE(state->login_password)));
    g_strstrip(username);
    g_strstrip(password);
    // DEBUG: Username length is useful for diagnosing empty/incorrect entry data.
    g_print("DEBUG: sign-in username length=%" G_GSIZE_FORMAT "\n",
            strlen(username));
    if (!*username || !*password) {
        gtk_label_set_text(GTK_LABEL(state->login_error),
                           "Enter your username/email and password.");
        gtk_widget_set_visible(state->login_error, TRUE);
        // DEBUG: Identify validation failures before the database query.
        g_print("DEBUG: sign-in failure reason=%s\n",
                !*username ? "empty username" : "empty password");
        g_free(username);
        g_free(password);
        return;
    }
    LoginRequest *request = g_new0(LoginRequest, 1);
    request->state = state;
    request->username = username;
    request->password = password;
    gtk_widget_set_visible(state->login_spinner, TRUE);
    gtk_spinner_start(GTK_SPINNER(state->login_spinner));
    state->login_in_progress = TRUE;
    g_timeout_add(150, login_check_timeout, request);
}

static void on_login_activate(GtkEntry *entry, AppState *state) {
    (void)entry;
    on_login(NULL, state);
}

static GtkWidget *make_nav_button(const char *label, const char *name,
                                  const char *title, const char *icon_path) {
    GtkWidget *button = gtk_button_new();
    gtk_widget_add_css_class(button, "nav-button");
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 14);
    gtk_widget_set_halign(row, GTK_ALIGN_START);
    GtkWidget *icon = load_icon(icon_path, NAV_ICON);
    GtkWidget *label_widget = make_label(label, "nav-label");
    gtk_box_append(GTK_BOX(row), icon);
    gtk_box_append(GTK_BOX(row), label_widget);
    gtk_button_set_child(GTK_BUTTON(button), row);
    g_object_set_data(G_OBJECT(button), "nav-icon", icon);
    g_object_set_data_full(G_OBJECT(button), "nav-icon-path",
                           g_strdup(icon_path), g_free);
    g_object_set_data_full(G_OBJECT(button), "page-name", g_strdup(name), g_free);
    g_object_set_data_full(G_OBJECT(button), "page-title", g_strdup(title), g_free);
    return button;
}

static GtkWidget *build_sidebar(AppState *state) {
    GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_widget_add_css_class(sidebar, "sidebar");
    gtk_widget_set_size_request(sidebar, SIDEBAR_W, -1);
    gtk_widget_set_vexpand(sidebar, TRUE);
    gtk_box_set_spacing(GTK_BOX(sidebar), 0);
    char *logo_path =
        resolve_install_path("assets/icons/logo_drop.png");
    gtk_box_append(GTK_BOX(sidebar), brand_header_new(logo_path));
    g_free(logo_path);
    const char *labels[] = {
        "Dashboard", "Households", "Meter Readings", "Billing & Payments",
        "Consumption Analytics", "Reports", "Alerts", "Settings"
    };
    const char *names[] = {
        "dashboard", "households", "readings", "billing",
        "analytics", "reports", "alerts", "settings"
    };
    const char *icon_paths[] = {
        "assets/icons/nav_dashboard_color.png",
        "assets/icons/nav_households_color.png",
        "assets/icons/nav_meter_color.png",
        "assets/icons/nav_billing_color.png",
        "assets/icons/nav_analytics_color.png",
        "assets/icons/nav_reports_color.png",
        "assets/icons/nav_alerts_color.png",
        "assets/icons/nav_settings_color.png"
    };
    for (int i = 0; i < 8; ++i) {
        GtkWidget *button = make_nav_button(labels[i], names[i], labels[i],
                                            icon_paths[i]);
        state->nav_buttons[i] = button;
        g_signal_connect(button, "clicked", G_CALLBACK(on_nav), state);
        gtk_box_append(GTK_BOX(sidebar), button);
    }
    GtkWidget *dashboard = state->nav_buttons[0];
    gtk_widget_add_css_class(dashboard, "nav-button-active");
    set_icon(g_object_get_data(G_OBJECT(dashboard), "nav-icon"),
             icon_paths[0], NAV_ICON);
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(sidebar), spacer);
    GtkWidget *status_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(status_row, 24);
    gtk_widget_set_margin_bottom(status_row, 8);
    GtkWidget *status_dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(status_dot, "status-dot");
    gtk_widget_set_size_request(status_dot, 8, 8);
    gtk_widget_set_valign(status_dot, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(status_row), status_dot);
    state->status_label = make_label("Database: connected", "sidebar-status");
    gtk_box_append(GTK_BOX(status_row), state->status_label);
    gtk_box_append(GTK_BOX(sidebar), status_row);
    GtkWidget *version = make_label("AquaFlow 1.0 | C11", "sidebar-status");
    gtk_widget_set_margin_start(version, 24);
    gtk_widget_set_margin_bottom(version, 22);
    gtk_box_append(GTK_BOX(sidebar), version);
    return sidebar;
}

static GtkWidget *build_header(AppState *state) {
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    gtk_widget_add_css_class(header, "topbar");
    gtk_widget_set_size_request(header, -1, 72);
    gtk_widget_set_valign(header, GTK_ALIGN_CENTER);

    GtkWidget *title_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(title_box, TRUE);
    gtk_widget_set_valign(title_box, GTK_ALIGN_CENTER);
    state->page_title =
        make_label("AquaFlow Dashboard", "top-title");
    gtk_box_append(GTK_BOX(title_box), state->page_title);

    GDateTime *now = g_date_time_new_now_local();
    char *date = g_date_time_format(now, "%A, %d %B %Y");
    char subtitle[128];
    snprintf(subtitle, sizeof(subtitle),
             "Live operational overview • %s", date);
    gtk_box_append(GTK_BOX(title_box),
                   make_label(subtitle, "header-subtitle"));
    g_free(date);
    g_date_time_unref(now);
    gtk_box_append(GTK_BOX(header), title_box);

    state->top_search = gtk_search_entry_new();
    gtk_widget_add_css_class(state->top_search, "header-search");
    gtk_widget_set_size_request(state->top_search, 360, -1);
    gtk_widget_set_valign(state->top_search, GTK_ALIGN_CENTER);
    gtk_search_entry_set_placeholder_text(
        GTK_SEARCH_ENTRY(state->top_search),
        "Search household, meter, or alert...");
    g_signal_connect(state->top_search, "search-changed",
                     G_CALLBACK(on_top_search), state);
    gtk_box_append(GTK_BOX(header), state->top_search);

    GtkWidget *bell_overlay = gtk_overlay_new();
    gtk_widget_set_valign(bell_overlay, GTK_ALIGN_CENTER);
    GtkWidget *bell = gtk_button_new();
    gtk_widget_add_css_class(bell, "header-icon-button");
    GtkWidget *bell_icon =
        load_icon("assets/icons/nav_alerts_color.png", 24);
    gtk_button_set_child(GTK_BUTTON(bell), bell_icon);
    g_object_set_data_full(G_OBJECT(bell), "page-name",
                           g_strdup("alerts"), g_free);
    g_object_set_data_full(G_OBJECT(bell), "page-title",
                           g_strdup("Alerts"), g_free);
    g_signal_connect(bell, "clicked", G_CALLBACK(on_nav), state);
    gtk_overlay_set_child(GTK_OVERLAY(bell_overlay), bell);

    state->alert_dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(state->alert_dot, "notification-dot");
    gtk_widget_set_size_request(state->alert_dot, 18, 18);
    gtk_widget_set_halign(state->alert_dot, GTK_ALIGN_END);
    gtk_widget_set_valign(state->alert_dot, GTK_ALIGN_START);
    gtk_widget_set_margin_end(state->alert_dot, -5);
    gtk_widget_set_margin_top(state->alert_dot, -5);
    gtk_widget_set_visible(state->alert_dot, FALSE);
    state->alert_count_label =
        make_label("0", "notification-count");
    gtk_widget_set_halign(state->alert_count_label, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(state->alert_count_label, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(state->alert_count_label, TRUE);
    gtk_widget_set_vexpand(state->alert_count_label, TRUE);
    gtk_box_append(GTK_BOX(state->alert_dot), state->alert_count_label);
    gtk_overlay_add_overlay(GTK_OVERLAY(bell_overlay), state->alert_dot);
    gtk_box_append(GTK_BOX(header), bell_overlay);

    state->profile_menu =
        profile_menu_new("Tayyab", "johnmark7503@gmail.com",
                         (ProfileMenuCallback)on_logout, state);
    profile_menu_set_item_callback(state->profile_menu, "My Profile",
                                   (ProfileMenuCallback)on_profile_my_profile,
                                   state);
    profile_menu_set_item_callback(
        state->profile_menu, "Account Settings",
        (ProfileMenuCallback)on_profile_account_settings, state);
    profile_menu_set_item_callback(
        state->profile_menu, "Change Password",
        (ProfileMenuCallback)on_profile_change_password, state);
    profile_menu_set_item_callback(state->profile_menu, "Help & Support",
                                   (ProfileMenuCallback)on_profile_help,
                                   state);
    gtk_box_append(GTK_BOX(header),
                   profile_menu_get_widget(state->profile_menu));

    return header;
}

static GtkWidget *build_login_page(AppState *state) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(root, "login-root");
    gtk_widget_set_hexpand(root, TRUE);
    gtk_widget_set_vexpand(root, TRUE);
    gtk_box_set_homogeneous(GTK_BOX(root), TRUE);

    GtkWidget *brand_panel = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(brand_panel, "login-brand-panel");
    gtk_widget_set_hexpand(brand_panel, TRUE);
    gtk_widget_set_halign(brand_panel, GTK_ALIGN_FILL);
    gtk_widget_set_vexpand(brand_panel, TRUE);
    gtk_widget_set_valign(brand_panel, GTK_ALIGN_FILL);
    GtkWidget *brand_content =
        gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_halign(brand_content, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(brand_content, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(brand_content, TRUE);
    GtkWidget *logo = load_icon("assets/icons/logo_drop.png", 96);
    gtk_widget_set_halign(logo, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(brand_content), logo);
    GtkWidget *brand_title =
        make_label("AQUAFLOW", "login-brand-title");
    gtk_widget_set_halign(brand_title, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(brand_content), brand_title);
    GtkWidget *tagline =
        make_label("Smart Water Consumption Management",
                   "login-brand-subtitle");
    gtk_widget_set_halign(tagline, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(brand_content), tagline);
    gtk_box_append(GTK_BOX(brand_panel), brand_content);
    GtkWidget *brand_footer =
        make_label("© AquaFlow", "login-brand-footer");
    gtk_widget_set_halign(brand_footer, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_bottom(brand_footer, 24);
    gtk_box_append(GTK_BOX(brand_panel), brand_footer);
    gtk_box_append(GTK_BOX(root), brand_panel);

    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(right, "login-side");
    gtk_widget_set_hexpand(right, TRUE);
    gtk_widget_set_halign(right, GTK_ALIGN_FILL);
    gtk_widget_set_vexpand(right, TRUE);
    gtk_widget_set_valign(right, GTK_ALIGN_FILL);
    GtkWidget *card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_add_css_class(card, "login-card");
    gtk_widget_set_size_request(card, 440, -1);
    gtk_widget_set_halign(card, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(card, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(card, FALSE);

    gtk_box_append(GTK_BOX(card),
                   make_label("Welcome back", "login-title"));
    gtk_box_append(GTK_BOX(card),
                   make_label("Sign in to continue", "login-subtitle"));

    state->login_username = gtk_entry_new();
    gtk_widget_add_css_class(state->login_username, "login-field");
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->login_username),
                                   "Username or email");
    gtk_widget_set_size_request(state->login_username, -1, 46);
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(state->login_username),
                                      GTK_ENTRY_ICON_PRIMARY,
                                      "mail-symbolic");
    gtk_box_append(GTK_BOX(card), state->login_username);
    g_signal_connect(state->login_username, "activate",
                     G_CALLBACK(on_login_activate), state);

    GtkWidget *password_overlay = gtk_overlay_new();
    state->login_password = gtk_entry_new();
    gtk_widget_add_css_class(state->login_password, "login-field");
    gtk_entry_set_visibility(GTK_ENTRY(state->login_password), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->login_password),
                                   "Password");
    gtk_widget_set_size_request(state->login_password, -1, 46);
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(state->login_password),
                                      GTK_ENTRY_ICON_PRIMARY,
                                      "system-lock-screen-symbolic");
    gtk_overlay_set_child(GTK_OVERLAY(password_overlay),
                          state->login_password);
    GtkWidget *password_toggle = gtk_button_new();
    GtkWidget *eye_icon =
        gtk_image_new_from_icon_name("view-reveal-symbolic");
    gtk_image_set_pixel_size(GTK_IMAGE(eye_icon), 18);
    gtk_button_set_child(GTK_BUTTON(password_toggle), eye_icon);
    gtk_widget_add_css_class(password_toggle, "password-toggle");
    gtk_widget_set_halign(password_toggle, GTK_ALIGN_END);
    gtk_widget_set_valign(password_toggle, GTK_ALIGN_CENTER);
    gtk_widget_set_can_focus(password_toggle, FALSE);
    g_signal_connect(password_toggle, "clicked",
                     G_CALLBACK(on_password_toggle),
                     state->login_password);
    gtk_overlay_add_overlay(GTK_OVERLAY(password_overlay),
                            password_toggle);
    gtk_box_append(GTK_BOX(card), password_overlay);
    g_signal_connect(state->login_password, "activate",
                     G_CALLBACK(on_login_activate), state);

    GtkWidget *options = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *remember = gtk_check_button_new_with_label("Remember me");
    gtk_widget_add_css_class(remember, "login-checkbox");
    gtk_box_append(GTK_BOX(options), remember);
    GtkWidget *spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_append(GTK_BOX(options), spacer);
    GtkWidget *forgot = gtk_button_new_with_label("Forgot password?");
    gtk_widget_add_css_class(forgot, "login-link");
    g_signal_connect(forgot, "clicked", G_CALLBACK(on_forgot_password), state);
    gtk_box_append(GTK_BOX(options), forgot);
    gtk_box_append(GTK_BOX(card), options);

    state->login_error = make_label("", "login-error");
    gtk_widget_set_visible(state->login_error, FALSE);
    gtk_box_append(GTK_BOX(card), state->login_error);

    state->login_button = gtk_button_new();
    gtk_widget_add_css_class(state->login_button, "login-primary");
    gtk_widget_set_size_request(state->login_button, -1, 48);
    GtkWidget *login_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(login_row, GTK_ALIGN_CENTER);
    state->login_spinner = gtk_spinner_new();
    gtk_widget_set_visible(state->login_spinner, FALSE);
    gtk_box_append(GTK_BOX(login_row), state->login_spinner);
    gtk_box_append(GTK_BOX(login_row),
                   make_label("Sign in", "login-button-label"));
    gtk_button_set_child(GTK_BUTTON(state->login_button), login_row);
    g_signal_connect(state->login_button, "clicked",
                     G_CALLBACK(on_login), state);
    gtk_box_append(GTK_BOX(card), state->login_button);

    GtkWidget *divider = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *line1 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *line2 = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_add_css_class(line1, "login-divider-line");
    gtk_widget_add_css_class(line2, "login-divider-line");
    gtk_widget_set_hexpand(line1, TRUE);
    gtk_widget_set_hexpand(line2, TRUE);
    gtk_box_append(GTK_BOX(divider), line1);
    gtk_box_append(GTK_BOX(divider),
                   make_label("or", "login-divider-text"));
    gtk_box_append(GTK_BOX(divider), line2);
    gtk_box_append(GTK_BOX(card), divider);

    state->google_button = gtk_button_new();
    gtk_widget_add_css_class(state->google_button, "login-google");
    gtk_widget_set_size_request(state->google_button, -1, 48);
    GtkWidget *google_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(google_row, GTK_ALIGN_CENTER);
    state->google_spinner = gtk_spinner_new();
    gtk_widget_set_visible(state->google_spinner, FALSE);
    gtk_box_append(GTK_BOX(google_row), state->google_spinner);
    gtk_box_append(GTK_BOX(google_row),
                   load_icon("assets/icons/google_g.png", 22));
    gtk_box_append(GTK_BOX(google_row),
                   make_label("Continue with Google", "login-google-label"));
    gtk_button_set_child(GTK_BUTTON(state->google_button), google_row);
    g_signal_connect(state->google_button, "clicked",
                     G_CALLBACK(on_google_login), state);
    gtk_box_append(GTK_BOX(card), state->google_button);
    state->google_error = make_label("", "login-error");
    gtk_widget_set_visible(state->google_error, FALSE);
    gtk_box_append(GTK_BOX(card), state->google_error);

    state->google_cancel_button =
        gtk_button_new_with_label("Cancel Google login");
    gtk_widget_add_css_class(state->google_cancel_button, "login-link");
    gtk_widget_set_visible(state->google_cancel_button, FALSE);
    gtk_widget_set_halign(state->google_cancel_button, GTK_ALIGN_CENTER);
    g_signal_connect(state->google_cancel_button, "clicked",
                     G_CALLBACK(on_google_cancel), state);
    gtk_box_append(GTK_BOX(card), state->google_cancel_button);

    GtkWidget *footer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(footer, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(footer),
                   make_label("Don't have an account?", "login-footer"));
    GtkWidget *signup = gtk_button_new_with_label("Sign up");
    gtk_widget_add_css_class(signup, "login-link");
    g_signal_connect(signup, "clicked", G_CALLBACK(on_signup), state);
    gtk_box_append(GTK_BOX(footer), signup);
    gtk_box_append(GTK_BOX(card), footer);

    state->login_view_stack = gtk_stack_new();
    gtk_widget_set_hexpand(state->login_view_stack, TRUE);
    gtk_widget_set_vexpand(state->login_view_stack, TRUE);
    gtk_stack_set_transition_type(GTK_STACK(state->login_view_stack),
                                  GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_add_named(GTK_STACK(state->login_view_stack), card, "signin");

    GtkWidget *signup_card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_add_css_class(signup_card, "login-card");
    gtk_widget_set_size_request(signup_card, 440, -1);
    gtk_widget_set_halign(signup_card, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(signup_card, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(signup_card, FALSE);
    gtk_box_append(GTK_BOX(signup_card),
                   make_label("Create account", "login-title"));
    gtk_box_append(GTK_BOX(signup_card),
                   make_label("Start managing water consumption",
                              "login-subtitle"));

    state->signup_name = gtk_entry_new();
    gtk_widget_add_css_class(state->signup_name, "login-field");
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->signup_name),
                                   "Full name");
    gtk_widget_set_size_request(state->signup_name, -1, 46);
    gtk_box_append(GTK_BOX(signup_card), state->signup_name);

    state->signup_email = gtk_entry_new();
    gtk_widget_add_css_class(state->signup_email, "login-field");
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->signup_email),
                                   "Email");
    gtk_widget_set_size_request(state->signup_email, -1, 46);
    gtk_box_append(GTK_BOX(signup_card), state->signup_email);

    state->signup_password = gtk_entry_new();
    gtk_widget_add_css_class(state->signup_password, "login-field");
    gtk_entry_set_visibility(GTK_ENTRY(state->signup_password), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->signup_password),
                                   "Password");
    gtk_widget_set_size_request(state->signup_password, -1, 46);
    gtk_box_append(GTK_BOX(signup_card), state->signup_password);

    state->signup_confirm = gtk_entry_new();
    gtk_widget_add_css_class(state->signup_confirm, "login-field");
    gtk_entry_set_visibility(GTK_ENTRY(state->signup_confirm), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(state->signup_confirm),
                                   "Confirm password");
    gtk_widget_set_size_request(state->signup_confirm, -1, 46);
    gtk_box_append(GTK_BOX(signup_card), state->signup_confirm);

    state->signup_error = make_label("", "login-error");
    gtk_widget_set_visible(state->signup_error, FALSE);
    gtk_box_append(GTK_BOX(signup_card), state->signup_error);

    state->signup_button = gtk_button_new_with_label("Create account");
    gtk_widget_add_css_class(state->signup_button, "login-primary");
    gtk_widget_set_size_request(state->signup_button, -1, 48);
    g_signal_connect(state->signup_button, "clicked",
                     G_CALLBACK(on_create_account), state);
    gtk_box_append(GTK_BOX(signup_card), state->signup_button);

    GtkWidget *signup_divider = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    GtkWidget *signup_line1 =
        gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *signup_line2 =
        gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_add_css_class(signup_line1, "login-divider-line");
    gtk_widget_add_css_class(signup_line2, "login-divider-line");
    gtk_widget_set_hexpand(signup_line1, TRUE);
    gtk_widget_set_hexpand(signup_line2, TRUE);
    gtk_box_append(GTK_BOX(signup_divider), signup_line1);
    gtk_box_append(GTK_BOX(signup_divider),
                   make_label("or", "login-divider-text"));
    gtk_box_append(GTK_BOX(signup_divider), signup_line2);
    gtk_box_append(GTK_BOX(signup_card), signup_divider);

    GtkWidget *signup_google = gtk_button_new();
    gtk_widget_add_css_class(signup_google, "login-google");
    gtk_widget_set_size_request(signup_google, -1, 48);
    GtkWidget *signup_google_row =
        gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(signup_google_row, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(signup_google_row),
                   load_icon("assets/icons/google_g.png", 22));
    gtk_box_append(GTK_BOX(signup_google_row),
                   make_label("Continue with Google", "login-google-label"));
    gtk_button_set_child(GTK_BUTTON(signup_google), signup_google_row);
    g_signal_connect(signup_google, "clicked",
                     G_CALLBACK(on_google_login), state);
    gtk_box_append(GTK_BOX(signup_card), signup_google);
    state->signup_google_error = make_label("", "login-error");
    gtk_widget_set_visible(state->signup_google_error, FALSE);
    gtk_box_append(GTK_BOX(signup_card), state->signup_google_error);

    GtkWidget *signup_footer =
        gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_halign(signup_footer, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(signup_footer),
                   make_label("Already have an account?", "login-footer"));
    GtkWidget *signin_link = gtk_button_new_with_label("Sign in");
    gtk_widget_add_css_class(signin_link, "login-link");
    g_signal_connect(signin_link, "clicked",
                     G_CALLBACK(on_signin_view), state);
    gtk_box_append(GTK_BOX(signup_footer), signin_link);
    gtk_box_append(GTK_BOX(signup_card), signup_footer);

    gtk_stack_add_named(GTK_STACK(state->login_view_stack),
                        signup_card, "signup");
    gtk_stack_set_visible_child_name(GTK_STACK(state->login_view_stack),
                                     "signin");
    gtk_box_append(GTK_BOX(right), state->login_view_stack);
    gtk_box_append(GTK_BOX(root), right);
    return root;
}

static void on_window_destroy(GtkWidget *window, AppState *state) {
    (void)window;
    db_close();
    profile_menu_free(state->profile_menu);
    g_free(state);
}

static void load_css(GtkWidget *window) {
    GtkCssProvider *provider = gtk_css_provider_new();
    char *path = resolve_install_path("assets/styles/style.css");
    gtk_css_provider_load_from_path(provider, path);
    gtk_style_context_add_provider_for_display(
        gtk_widget_get_display(window), GTK_STYLE_PROVIDER(provider),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(provider);
    g_free(path);
}

static GtkWidget *build_app_shell(AppState *state) {
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *sidebar = build_sidebar(state);
    gtk_box_append(GTK_BOX(root), sidebar);
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(right, TRUE);
    GtkWidget *header = build_header(state);
    gtk_box_append(GTK_BOX(right), header);
    state->stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(state->stack),
                                  GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(state->stack), 180);
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_dashboard_page(state), "dashboard");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_households_page(state), "households");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_readings_page(state), "readings");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_billing_page(state), "billing");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_analytics_page(state), "analytics");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_reports_page(state), "reports");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_alerts_page(state), "alerts");
    gtk_stack_add_named(GTK_STACK(state->stack),
                        create_settings_page(state), "settings");
    gtk_widget_set_vexpand(state->stack, FALSE);
    gtk_widget_set_valign(state->stack, GTK_ALIGN_START);
    gtk_stack_set_vhomogeneous(GTK_STACK(state->stack), FALSE);
    gtk_stack_set_hhomogeneous(GTK_STACK(state->stack), FALSE);

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_widget_add_css_class(scroller, "page-scroller");
    gtk_widget_set_hexpand(scroller, TRUE);
    gtk_widget_set_vexpand(scroller, TRUE);
    gtk_widget_set_halign(scroller, GTK_ALIGN_FILL);
    gtk_widget_set_valign(scroller, GTK_ALIGN_FILL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_kinetic_scrolling(
        GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_scrolled_window_set_overlay_scrolling(
        GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller),
                                  state->stack);
    gtk_box_append(GTK_BOX(right), scroller);
    gtk_box_append(GTK_BOX(root), right);
    return root;
}

static void on_activate(GtkApplication *app, AppState *state) {
    state->window = gtk_application_window_new(app);
    load_css(state->window);
    gtk_window_set_title(GTK_WINDOW(state->window),
                         "AquaFlow - Water Consumption Management");
    gtk_window_set_default_size(GTK_WINDOW(state->window), 1280, 720);
    gtk_widget_set_size_request(state->window, 1000, 640);
    gtk_widget_add_css_class(state->window, "application");

    state->root_stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(state->root_stack),
                                  GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(state->root_stack), 180);
    gtk_stack_add_named(GTK_STACK(state->root_stack),
                        build_login_page(state), "login");
    gtk_stack_add_named(GTK_STACK(state->root_stack),
                        build_app_shell(state), "app");
    gtk_stack_set_visible_child_name(GTK_STACK(state->root_stack), "login");

    gtk_window_set_child(GTK_WINDOW(state->window), state->root_stack);
    g_signal_connect(state->window, "destroy",
                     G_CALLBACK(on_window_destroy), state);
    gtk_window_present(GTK_WINDOW(state->window));
}

int aquaflow_run(int argc, char **argv) {
    GError *error = NULL;
    if (!initialize_app_paths(&error) ||
        !configure_gtk_runtime(&error)) {
        report_startup_error(
            "AquaFlow startup error",
            error ? error->message : "Could not initialize app paths.");
        g_clear_error(&error);
        return 1;
    }
    if (!db_open(database_path) || !db_init()) {
        report_startup_error("AquaFlow database error", db_error());
        return 1;
    }
    AppState *state = g_new0(AppState, 1);
    GDateTime *now = g_date_time_new_now_local();
    state->chart_year = g_date_time_get_year(now);
    g_date_time_unref(now);
    GtkApplication *app = gtk_application_new(
        "org.aquaflow.desktop", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), state);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
