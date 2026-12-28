#include "desktop_abi.h"
#include <assert.h>
#include <gtk/gtk.h>
#include <string.h>
#include <unistd.h>

static gboolean respond(gpointer data) {
    GList *windows = gtk_window_list_toplevels();
    for (GList *i = windows; i; i = i->next) {
        if (!GTK_IS_FILE_CHOOSER_DIALOG(i->data) || !gtk_widget_get_visible(i->data))
            continue;
        if (data) {
            assert(gtk_file_chooser_get_do_overwrite_confirmation(GTK_FILE_CHOOSER(i->data)) ==
                   (gtk_file_chooser_get_action(GTK_FILE_CHOOSER(i->data)) ==
                    GTK_FILE_CHOOSER_ACTION_SAVE));
            char *file = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(i->data));
            if (g_strcmp0(file, data)) {
                gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(i->data), data);
                g_free(file);
                g_list_free(windows);
                return G_SOURCE_CONTINUE;
            }
            g_free(file);
        }
        gtk_dialog_response(GTK_DIALOG(i->data), data ? GTK_RESPONSE_ACCEPT : GTK_RESPONSE_CANCEL);
        g_list_free(windows);
        return G_SOURCE_REMOVE;
    }
    g_list_free(windows);
    return G_SOURCE_CONTINUE;
}

static gboolean close_picker(gpointer unused) {
    (void)unused;
    GList *windows = gtk_window_list_toplevels();
    gboolean found = FALSE;
    for (GList *i = windows; i; i = i->next) {
        if (GTK_IS_FILE_CHOOSER_DIALOG(i->data) && gtk_widget_get_visible(i->data)) {
            gtk_window_close(GTK_WINDOW(i->data));
            found = TRUE;
            break;
        }
    }
    g_list_free(windows);
    return !found;
}

int main(void) {
    gtk_init(NULL, NULL);
    uint64_t token, size;
    char *dir = g_dir_make_tmp("chooser-XXXXXX", NULL);
    assert(dir);
    for (int save = 0; save <= 1; save++) {
        char *path = g_build_filename(dir, save ? "ny æ.docx" : "ø 1.docx", NULL);
        if (!save)
            assert(g_file_set_contents(path, "", 0, NULL));
        g_timeout_add(150, respond, path);
        int rc = save ? blood_ui_desktop_save_file(NULL, 0, NULL, 0, (uint8_t *)dir, strlen(dir),
                                                   (uint8_t *)"ny æ.docx", strlen("ny æ.docx"),
                                                   (uint8_t *)"docx", 4, &token, &size)
                      : blood_ui_desktop_open_files(NULL, 0, NULL, 0, (uint8_t *)dir, strlen(dir),
                                                    (uint8_t *)"docx", 4, BLOOD_DESKTOP_OPEN_FILES,
                                                    &token, &size);
        assert(rc == BLOOD_DESKTOP_OK && token && size == strlen(path));
        uint8_t *out = g_malloc(size);
        assert(!blood_ui_desktop_result_copy(token, out, size - 1));
        assert(blood_ui_desktop_result_copy(token, out, size) == size && !memcmp(path, out, size));
        blood_ui_desktop_result_free(token);
        assert(!blood_ui_desktop_result_copy(token, out, size));
        if (!save)
            unlink(path);
        g_free(out);
        g_free(path);
    }
    g_timeout_add(150, respond, NULL);
    assert(blood_ui_desktop_open_files(NULL, 0, NULL, 0, NULL, 0, NULL, 0, BLOOD_DESKTOP_OPEN_FILES,
                                       &token, &size) == BLOOD_DESKTOP_CANCELLED);
    assert(!token && !size);
    for (int i = 0; i < 3; ++i) {
        g_timeout_add(150, close_picker, NULL);
        assert(blood_ui_desktop_open_files(NULL, 0, NULL, 0, NULL, 0, NULL, 0,
                                           BLOOD_DESKTOP_OPEN_FILES, &token, &size) ==
               BLOOD_DESKTOP_CANCELLED);
        assert(!token && !size);
    }
    rmdir(dir);
    g_free(dir);
    puts("Open, save, cancel, UTF-8, overwrite confirmation setting and result lifetime passed.");
}
