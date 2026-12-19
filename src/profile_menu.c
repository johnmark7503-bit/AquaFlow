#include "profile_menu.h"
#include <glib.h>

struct ProfileMenu {
    GtkWidget *button;
    GtkWidget *popover;
    GtkWidget *chevron;
    GtkWidget *button_initial;
    GtkWidget *button_photo;
    GtkWidget *popover_initial;
    GtkWidget *popover_photo;
    GtkWidget *button_name;
    GtkWidget *button_email;
    GtkWidget *popover_name;
    GtkWidget *popover_email;
    GtkWidget *item_my_profile;
    GtkWidget *item_account_settings;
    GtkWidget *item_change_password;
    GtkWidget *item_help;
    GtkWidget *item_logout;
};

typedef struct {
    ProfileMenuCallback callback;
    gpointer data;
    GtkPopover *popover;
} ProfileMenuItemData;

static void profile_menu_item_data_free(gpointer data) {
    g_free(data);
}

static void profile_menu_item_clicked(GtkButton *button, gpointer data) {
    ProfileMenuItemData *item = data;
    if (item->callback)
        item->callback(button, item->data);
    gtk_popover_popdown(item->popover);
}

static GtkWidget *profile_menu_add_item(GtkWidget *list, const char *text,
                                  const char *icon_name, const char *css,
                                  ProfileMenuCallback callback,
                                  gpointer callback_data,
                                  GtkPopover *popover) {
    GtkWidget *button = gtk_button_new();
    gtk_widget_add_css_class(button, "menu-item");
    if (css) gtk_widget_add_css_class(button, css);
    GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    gtk_widget_set_halign(row, GTK_ALIGN_START);
    GtkWidget *icon = gtk_image_new_from_icon_name(icon_name);
    gtk_image_set_pixel_size(GTK_IMAGE(icon), 18);
    gtk_box_append(GTK_BOX(row), icon);
    GtkWidget *label = gtk_label_new(text);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(row), label);
    gtk_button_set_child(GTK_BUTTON(button), row);

    ProfileMenuItemData *item = g_new0(ProfileMenuItemData, 1);
    item->callback = callback;
    item->data = callback_data;
    item->popover = popover;
    g_object_set_data_full(G_OBJECT(button), "profile-menu-item",
                           item, profile_menu_item_data_free);
    g_signal_connect(button, "clicked",
                     G_CALLBACK(profile_menu_item_clicked), item);
    gtk_box_append(GTK_BOX(list), button);
    return button;
}

static GtkWidget *profile_menu_make_avatar(int size, GtkWidget **initial,
                                           GtkWidget **photo) {
    GtkWidget *overlay = gtk_overlay_new();
    GtkWidget *avatar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(avatar, "avatar");
    gtk_widget_set_size_request(avatar, size, size);
    gtk_widget_set_halign(avatar, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(avatar, GTK_ALIGN_CENTER);

    *initial = gtk_label_new("T");
    gtk_widget_add_css_class(*initial, "avatar-initial");
    gtk_widget_set_halign(*initial, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(*initial, GTK_ALIGN_CENTER);
    gtk_widget_set_hexpand(*initial, TRUE);
    gtk_widget_set_vexpand(*initial, TRUE);
    gtk_box_append(GTK_BOX(avatar), *initial);

    *photo = gtk_image_new();
    gtk_widget_add_css_class(*photo, "avatar-photo");
    gtk_widget_set_size_request(*photo, size, size);
    gtk_widget_set_visible(*photo, FALSE);
    gtk_box_append(GTK_BOX(avatar), *photo);
    gtk_overlay_set_child(GTK_OVERLAY(overlay), avatar);

    GtkWidget *dot = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_add_css_class(dot, "profile-status-dot");
    gtk_widget_set_size_request(dot, 12, 12);
    gtk_widget_set_halign(dot, GTK_ALIGN_END);
    gtk_widget_set_valign(dot, GTK_ALIGN_END);
    gtk_widget_set_can_target(dot, FALSE);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay), dot);
    return overlay;
}

static void profile_menu_visible_changed(GtkPopover *popover,
                                         GParamSpec *pspec,
                                         ProfileMenu *menu) {
    (void)pspec;
    if (gtk_widget_get_visible(GTK_WIDGET(popover)))
        gtk_widget_add_css_class(menu->chevron, "profile-chevron-open");
    else
        gtk_widget_remove_css_class(menu->chevron, "profile-chevron-open");
}

ProfileMenu *profile_menu_new(const char *name, const char *email,
                              ProfileMenuCallback logout_callback,
                              gpointer logout_data) {
    ProfileMenu *menu = g_new0(ProfileMenu, 1);
    menu->button = gtk_menu_button_new();
    gtk_widget_add_css_class(menu->button, "profile-btn");
    gtk_widget_set_valign(menu->button, GTK_ALIGN_CENTER);
    gtk_widget_set_cursor_from_name(menu->button, "pointer");

    GtkWidget *chip = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_set_valign(chip, GTK_ALIGN_CENTER);
    GtkWidget *button_avatar =
        profile_menu_make_avatar(40, &menu->button_initial,
                                 &menu->button_photo);
    gtk_box_append(GTK_BOX(chip), button_avatar);

    GtkWidget *text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 1);
    gtk_widget_set_valign(text, GTK_ALIGN_CENTER);
    menu->button_name = gtk_label_new(name ? name : "");
    gtk_widget_add_css_class(menu->button_name, "profile-name");
    gtk_widget_set_halign(menu->button_name, GTK_ALIGN_START);
    gtk_label_set_max_width_chars(GTK_LABEL(menu->button_name), 150);
    gtk_label_set_ellipsize(GTK_LABEL(menu->button_name),
                            PANGO_ELLIPSIZE_END);
    menu->button_email = gtk_label_new(email ? email : "");
    gtk_widget_add_css_class(menu->button_email, "profile-email");
    gtk_widget_set_halign(menu->button_email, GTK_ALIGN_START);
    gtk_label_set_max_width_chars(GTK_LABEL(menu->button_email), 150);
    gtk_label_set_ellipsize(GTK_LABEL(menu->button_email),
                            PANGO_ELLIPSIZE_END);
    gtk_box_append(GTK_BOX(text), menu->button_name);
    gtk_box_append(GTK_BOX(text), menu->button_email);
    gtk_box_append(GTK_BOX(chip), text);

    menu->chevron =
        gtk_image_new_from_icon_name("pan-down-symbolic");
    gtk_widget_add_css_class(menu->chevron, "profile-chevron");
    gtk_image_set_pixel_size(GTK_IMAGE(menu->chevron), 16);
    gtk_widget_set_valign(menu->chevron, GTK_ALIGN_CENTER);
    gtk_box_append(GTK_BOX(chip), menu->chevron);
    gtk_menu_button_set_child(GTK_MENU_BUTTON(menu->button), chip);

    menu->popover = gtk_popover_new();
    gtk_widget_add_css_class(menu->popover, "profile-popover");
    gtk_widget_set_size_request(menu->popover, 240, -1);
    gtk_popover_set_position(GTK_POPOVER(menu->popover), GTK_POS_BOTTOM);
    gtk_popover_set_has_arrow(GTK_POPOVER(menu->popover), FALSE);
    gtk_popover_set_autohide(GTK_POPOVER(menu->popover), TRUE);

    GtkWidget *popover_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_widget_add_css_class(header, "profile-popover-header");
    GtkWidget *popover_avatar =
        profile_menu_make_avatar(44, &menu->popover_initial,
                                 &menu->popover_photo);
    gtk_box_append(GTK_BOX(header), popover_avatar);
    GtkWidget *header_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_valign(header_text, GTK_ALIGN_CENTER);
    menu->popover_name = gtk_label_new(name ? name : "");
    gtk_widget_add_css_class(menu->popover_name, "profile-popover-name");
    gtk_label_set_ellipsize(GTK_LABEL(menu->popover_name),
                            PANGO_ELLIPSIZE_END);
    menu->popover_email = gtk_label_new(email ? email : "");
    gtk_widget_add_css_class(menu->popover_email, "profile-popover-email");
    gtk_label_set_ellipsize(GTK_LABEL(menu->popover_email),
                            PANGO_ELLIPSIZE_END);
    GtkWidget *badge = gtk_label_new("Admin");
    gtk_widget_add_css_class(badge, "profile-admin-badge");
    gtk_widget_set_halign(badge, GTK_ALIGN_START);
    gtk_box_append(GTK_BOX(header_text), menu->popover_name);
    gtk_box_append(GTK_BOX(header_text), menu->popover_email);
    gtk_box_append(GTK_BOX(header_text), badge);
    gtk_box_append(GTK_BOX(header), header_text);
    gtk_box_append(GTK_BOX(popover_box), header);

    GtkWidget *list = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_add_css_class(list, "profile-menu-list");
    gtk_widget_set_hexpand(list, TRUE);
    gtk_widget_set_halign(list, GTK_ALIGN_FILL);
    menu->item_my_profile =
        profile_menu_add_item(list, "My Profile", "system-users-symbolic",
                              NULL, NULL, NULL, GTK_POPOVER(menu->popover));
    menu->item_account_settings =
        profile_menu_add_item(list, "Account Settings",
                              "preferences-system-symbolic", NULL, NULL, NULL,
                              GTK_POPOVER(menu->popover));
    gtk_box_append(GTK_BOX(list),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    menu->item_change_password =
        profile_menu_add_item(list, "Change Password",
                              "dialog-password-symbolic", NULL, NULL, NULL,
                              GTK_POPOVER(menu->popover));
    menu->item_help =
        profile_menu_add_item(list, "Help & Support", "help-browser-symbolic",
                              NULL, NULL, NULL, GTK_POPOVER(menu->popover));
    gtk_box_append(GTK_BOX(list),
                   gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
    menu->item_logout =
        profile_menu_add_item(list, "Logout", "system-log-out-symbolic",
                              "logout-item", logout_callback, logout_data,
                              GTK_POPOVER(menu->popover));

    GtkWidget *scroller = gtk_scrolled_window_new();
    gtk_widget_set_hexpand(scroller, TRUE);
    gtk_widget_set_halign(scroller, GTK_ALIGN_FILL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroller),
                                   GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(
        GTK_SCROLLED_WINDOW(scroller), TRUE);
    gtk_scrolled_window_set_min_content_width(
        GTK_SCROLLED_WINDOW(scroller), 240);
    gtk_scrolled_window_set_max_content_height(
        GTK_SCROLLED_WINDOW(scroller), 360);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroller), list);
    gtk_box_append(GTK_BOX(popover_box), scroller);
    gtk_popover_set_child(GTK_POPOVER(menu->popover), popover_box);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu->button),
                                GTK_WIDGET(menu->popover));
    g_signal_connect(menu->popover, "notify::visible",
                     G_CALLBACK(profile_menu_visible_changed), menu);

    profile_menu_set_user(menu, name, email);
    return menu;
}

GtkWidget *profile_menu_get_widget(ProfileMenu *menu) {
    return menu ? menu->button : NULL;
}

void profile_menu_set_user(ProfileMenu *menu, const char *name,
                           const char *email) {
    if (!menu) return;
    const char *safe_name = name && *name ? name : "T";
    const char *safe_email = email ? email : "";
    gtk_label_set_text(GTK_LABEL(menu->button_name), safe_name);
    gtk_label_set_text(GTK_LABEL(menu->button_email), safe_email);
    gtk_label_set_text(GTK_LABEL(menu->popover_name), safe_name);
    gtk_label_set_text(GTK_LABEL(menu->popover_email), safe_email);
    gunichar first = g_utf8_get_char(safe_name);
    char initial[8] = {0};
    g_unichar_to_utf8(g_unichar_toupper(first), initial);
    gtk_label_set_text(GTK_LABEL(menu->button_initial), initial);
    gtk_label_set_text(GTK_LABEL(menu->popover_initial), initial);
}

void profile_menu_set_photo(ProfileMenu *menu, GdkPixbuf *pixbuf) {
    if (!menu) return;
    gboolean visible = pixbuf != NULL;
    if (pixbuf) {
        G_GNUC_BEGIN_IGNORE_DEPRECATIONS
        gtk_image_set_from_pixbuf(GTK_IMAGE(menu->button_photo), pixbuf);
        gtk_image_set_from_pixbuf(GTK_IMAGE(menu->popover_photo), pixbuf);
        G_GNUC_END_IGNORE_DEPRECATIONS
    }
    gtk_widget_set_visible(menu->button_photo, visible);
    gtk_widget_set_visible(menu->button_initial, !visible);
    gtk_widget_set_visible(menu->popover_photo, visible);
    gtk_widget_set_visible(menu->popover_initial, !visible);
}

void profile_menu_set_item_callback(ProfileMenu *menu, const char *text,
                                    ProfileMenuCallback callback,
                                    gpointer callback_data) {
    if (!menu || !text) return;
    GtkWidget *button = NULL;
    if (g_strcmp0(text, "My Profile") == 0)
        button = menu->item_my_profile;
    else if (g_strcmp0(text, "Account Settings") == 0)
        button = menu->item_account_settings;
    else if (g_strcmp0(text, "Change Password") == 0)
        button = menu->item_change_password;
    else if (g_strcmp0(text, "Help & Support") == 0)
        button = menu->item_help;
    else if (g_strcmp0(text, "Logout") == 0)
        button = menu->item_logout;
    if (!button) return;
    ProfileMenuItemData *item =
        g_object_get_data(G_OBJECT(button), "profile-menu-item");
    if (item) {
        item->callback = callback;
        item->data = callback_data;
    }
}

void profile_menu_free(ProfileMenu *menu) {
    g_free(menu);
}
