/* Synchronous ui.desktop file picker implementation for the GTK main thread. */
#include <gtk/gtk.h>
#include <string.h>

// Mirror the optional ELF library records used by ui/linux/ui_linux.h.
static const char gtk_libs[] __attribute__((used, section(".blood.deplibs"), aligned(1))) =
    "gtk-3\0gdk-3\0gobject-2.0\0glib-2.0";

static GHashTable *results;
static guint next_key;

static gboolean valid_text(const uint8_t *s, uint64_t n) {
    return n == 0 ||
           (s && n <= BLOOD_DESKTOP_MAX_INPUT_BYTES && g_utf8_validate((const char *)s, n, NULL));
}

static int choose(gboolean save, const uint8_t *title, uint64_t nt, const uint8_t *prompt,
                  uint64_t np, const uint8_t *dir, uint64_t nd, const uint8_t *name, uint64_t nn,
                  const uint8_t *exts, uint64_t ne, uint32_t flags, uint64_t *token,
                  uint64_t *len) {
    if (!token || !len || token == len)
        return BLOOD_DESKTOP_ERR_INVALID_ARG;
    stub_clear_out(token, len);
    if (!valid_text(title, nt) || !valid_text(prompt, np) || !valid_text(dir, nd) ||
        !valid_text(name, nn) || !valid_text(exts, ne))
        return BLOOD_DESKTOP_ERR_INVALID_ARG;

    gboolean folders = flags & BLOOD_DESKTOP_OPEN_DIRS;
    if (folders && (flags & BLOOD_DESKTOP_OPEN_FILES))
        return BLOOD_DESKTOP_ERR_UNSUPPORTED;
    if (!gtk_init_check(NULL, NULL))
        return BLOOD_DESKTOP_ERR_NO_APP;
    g_autofree char *caption = nt ? g_strndup((const char *)title, nt) : NULL;
    g_autofree char *label = np ? g_strndup((const char *)prompt, np) : NULL;
    GtkFileChooserAction action = save      ? GTK_FILE_CHOOSER_ACTION_SAVE
                                  : folders ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER
                                            : GTK_FILE_CHOOSER_ACTION_OPEN;
    GtkWidget *dialog =
        gtk_file_chooser_dialog_new(caption, NULL, action, "_Cancel", GTK_RESPONSE_CANCEL,
                                    label  ? label
                                    : save ? "_Save"
                                           : "_Open",
                                    GTK_RESPONSE_ACCEPT, NULL);
    GtkFileChooser *picker = GTK_FILE_CHOOSER(dialog);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
    gtk_file_chooser_set_local_only(picker, TRUE);
    if (nd) {
        g_autofree char *folder = g_strndup((const char *)dir, nd);
        gtk_file_chooser_set_current_folder(picker, folder);
    }
    if (save) {
        gtk_file_chooser_set_do_overwrite_confirmation(picker, TRUE);
        if (nn) {
            g_autofree char *filename = g_strndup((const char *)name, nn);
            gtk_file_chooser_set_current_name(picker, filename);
        }
    } else
        gtk_file_chooser_set_select_multiple(picker, !!(flags & BLOOD_DESKTOP_OPEN_MULTI));
    if (ne && !folders) {
        g_autofree char *list = g_strndup((const char *)exts, ne);
        g_auto(GStrv) extensions = g_strsplit(list, "\n", -1);
        GtkFileFilter *filter = gtk_file_filter_new();
        g_autofree char *description = g_strjoinv(", ", extensions);
        gtk_file_filter_set_name(filter, description);
        for (char **p = extensions; *p; ++p) {
            g_autofree char *pattern = g_strconcat("*.", *p, NULL);
            g_autofree char *upper = g_ascii_strup(pattern, -1);
            gtk_file_filter_add_pattern(filter, pattern);
            gtk_file_filter_add_pattern(filter, upper);
        }
        gtk_file_chooser_add_filter(picker, filter);
    }
    int status = BLOOD_DESKTOP_CANCELLED;
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        GSList *paths = gtk_file_chooser_get_filenames(picker);
        GString *data = g_string_new(NULL);
        status = BLOOD_DESKTOP_ERR_FAILED;
        for (GSList *i = paths; i; i = i->next) {
            size_t bytes = strlen(i->data);
            if (!g_utf8_validate(i->data, -1, NULL) ||
                bytes + data->len + (data->len != 0) > BLOOD_DESKTOP_MAX_RESULT_BYTES) {
                g_string_truncate(data, 0);
                break;
            }
            if (data->len)
                g_string_append_c(data, 0);
            g_string_append(data, i->data);
        }
        g_slist_free_full(paths, g_free);
        if (data->len && data->len <= BLOOD_DESKTOP_MAX_RESULT_BYTES) {
            if (!results)
                results = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL,
                                                (GDestroyNotify)g_bytes_unref);
            do {
                ++next_key;
            } while (!next_key || g_hash_table_contains(results, GUINT_TO_POINTER(next_key)));
            *token = next_key;
            *len = data->len;
            g_hash_table_insert(results, GUINT_TO_POINTER(next_key), g_string_free_to_bytes(data));
            status = BLOOD_DESKTOP_OK;
        } else
            g_string_free(data, TRUE);
    }
    gtk_widget_destroy(dialog);
    // The caller resumes its own event loop and may never pump GTK again.
    gdk_display_flush(gdk_display_get_default());

    return status;
}
int32_t blood_ui_desktop_open_files(const uint8_t *title, uint64_t title_len, const uint8_t *prompt,
                                    uint64_t prompt_len, const uint8_t *dir, uint64_t dir_len,
                                    const uint8_t *exts_nl, uint64_t exts_nl_len, uint32_t flags,
                                    uint64_t *out_token, uint64_t *out_len) {
    return choose(FALSE, title, title_len, prompt, prompt_len, dir, dir_len, NULL, 0, exts_nl,
                  exts_nl_len, flags, out_token, out_len);
}

int32_t blood_ui_desktop_save_file(const uint8_t *title, uint64_t title_len, const uint8_t *prompt,
                                   uint64_t prompt_len, const uint8_t *dir, uint64_t dir_len,
                                   const uint8_t *default_name, uint64_t default_name_len,
                                   const uint8_t *exts_nl, uint64_t exts_nl_len,
                                   uint64_t *out_token, uint64_t *out_len) {
    return choose(TRUE, title, title_len, prompt, prompt_len, dir, dir_len, default_name,
                  default_name_len, exts_nl, exts_nl_len, 0, out_token, out_len);
}

uint64_t blood_ui_desktop_result_copy(uint64_t token, uint8_t *out, uint64_t out_cap) {
    if (!results || !out || token > G_MAXUINT)
        return 0;
    GBytes *bytes = g_hash_table_lookup(results, GUINT_TO_POINTER(token));
    if (!bytes || g_bytes_get_size(bytes) > out_cap)
        return 0;
    memcpy(out, g_bytes_get_data(bytes, NULL), g_bytes_get_size(bytes));
    return g_bytes_get_size(bytes);
}

void blood_ui_desktop_result_free(uint64_t token) {
    if (results && token <= G_MAXUINT)
        g_hash_table_remove(results, GUINT_TO_POINTER(token));
}
