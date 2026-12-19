#ifndef AQUAFLOW_PROFILE_MENU_H
#define AQUAFLOW_PROFILE_MENU_H

#include <gtk/gtk.h>

typedef void (*ProfileMenuCallback)(GtkButton *button, gpointer data);

typedef struct ProfileMenu ProfileMenu;

ProfileMenu *profile_menu_new(const char *name, const char *email,
                              ProfileMenuCallback logout_callback,
                              gpointer logout_data);
GtkWidget *profile_menu_get_widget(ProfileMenu *menu);
void profile_menu_set_user(ProfileMenu *menu, const char *name,
                           const char *email);
void profile_menu_set_photo(ProfileMenu *menu, GdkPixbuf *pixbuf);
void profile_menu_set_item_callback(ProfileMenu *menu, const char *text,
                                    ProfileMenuCallback callback,
                                    gpointer callback_data);
void profile_menu_free(ProfileMenu *menu);

#endif
