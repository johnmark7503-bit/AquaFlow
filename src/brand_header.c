#include "brand_header.h"

static GtkWidget *brand_header_make_logo(const char *logo_path) {
    GError *error = NULL;
    GdkPixbuf *pixbuf =
        gdk_pixbuf_new_from_file_at_scale(logo_path, 64, 64, TRUE, &error);
    if (!pixbuf) {
        if (error) g_error_free(error);
        return gtk_image_new_from_icon_name("weather-few-showers-symbolic");
    }

    GtkWidget *image = gtk_image_new();
    G_GNUC_BEGIN_IGNORE_DEPRECATIONS
    gtk_image_set_from_pixbuf(GTK_IMAGE(image), pixbuf);
    G_GNUC_END_IGNORE_DEPRECATIONS
    g_object_unref(pixbuf);
    return image;
}

GtkWidget *brand_header_new(const char *logo_path) {
    GtkWidget *header = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_add_css_class(header, "brand-header");
    gtk_widget_set_hexpand(header, TRUE);
    gtk_widget_set_halign(header, GTK_ALIGN_FILL);
    gtk_widget_set_vexpand(header, FALSE);
    gtk_widget_set_valign(header, GTK_ALIGN_START);
    gtk_widget_set_margin_top(header, 16);

    GtkWidget *logo = gtk_grid_new();
    gtk_widget_add_css_class(logo, "brand-logo");
    gtk_widget_set_size_request(logo, 64, 64);
    gtk_widget_set_hexpand(logo, FALSE);
    gtk_widget_set_halign(logo, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(logo, GTK_ALIGN_START);
    gtk_widget_set_vexpand(logo, FALSE);
    gtk_widget_set_cursor_from_name(logo, "pointer");
    GtkWidget *logo_icon = brand_header_make_logo(logo_path);
    gtk_image_set_pixel_size(GTK_IMAGE(logo_icon), 32);
    gtk_widget_set_size_request(logo_icon, 32, 32);
    gtk_widget_set_hexpand(logo_icon, FALSE);
    gtk_widget_set_halign(logo_icon, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(logo_icon, GTK_ALIGN_CENTER);
    gtk_widget_set_vexpand(logo_icon, FALSE);
    gtk_widget_set_margin_start(logo_icon, 0);
    gtk_widget_set_margin_end(logo_icon, 0);
    gtk_widget_set_margin_top(logo_icon, 0);
    gtk_widget_set_margin_bottom(logo_icon, 0);
    gtk_grid_attach(GTK_GRID(logo), logo_icon, 0, 0, 1, 1);
    gtk_widget_set_margin_bottom(logo, 10);
    gtk_box_append(GTK_BOX(header), logo);

    GtkWidget *title = gtk_label_new("AquaFlow");
    gtk_widget_add_css_class(title, "brand-title");
    gtk_widget_set_halign(title, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(title, GTK_ALIGN_START);
    gtk_widget_set_vexpand(title, FALSE);
    gtk_widget_set_margin_bottom(title, 4);
    gtk_box_append(GTK_BOX(header), title);

    GtkWidget *subtitle =
        gtk_label_new("Water Consumption Management");
    gtk_widget_add_css_class(subtitle, "brand-subtitle");
    gtk_widget_set_halign(subtitle, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(subtitle, GTK_ALIGN_START);
    gtk_widget_set_vexpand(subtitle, FALSE);
    gtk_label_set_single_line_mode(GTK_LABEL(subtitle), TRUE);
    gtk_widget_set_margin_bottom(subtitle, 16);
    gtk_box_append(GTK_BOX(header), subtitle);

    GtkWidget *divider =
        gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_widget_add_css_class(divider, "brand-divider");
    gtk_widget_set_hexpand(divider, TRUE);
    gtk_widget_set_halign(divider, GTK_ALIGN_FILL);
    gtk_widget_set_margin_bottom(divider, 12);
    gtk_box_append(GTK_BOX(header), divider);

    return header;
}
