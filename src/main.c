#include "audio.h"
#include "catalog.h"
#include <gtk/gtk.h>
#include <math.h>
#include <string.h>
static GtkWidget *win, *title, *artist, *cover, *info, *play, *bar, *elapsed,
    *total, *volume, *enabled, *presets, *bands[8], *graph, *list, *search,
    *view, *status, *randomize, *repeat, *fav, *favfilter, *primary, *up, *down,
    *remove_btn;
static GtkListStore *model;
static GHashTable *thumbs;
static gboolean library, playing, updating, loading, restoring;
static gint64 position;
static int failures;
static double gains[8], personal[8];
static const double profiles[][8] = {{-3, 0, 3, 3.5, -2, .5, 5, 2},
                                     {0},
                                     {7, 6, 4, 1, 0, 0, 0, 1},
                                     {-4, -3, -1, 1, 3, 4, 3, 2},
                                     {5, 4, 2, -2, -1, 1, 3, 5}};
#define ON(w, s, f) g_signal_connect(w, s, G_CALLBACK(f), NULL)
#define LABEL(w, t) gtk_label_set_text(GTK_LABEL(w), t)
#define ACTIVE(w) gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(w))
#define VALUE(w) gtk_range_get_value(GTK_RANGE(w))
#define SET(w, v) gtk_range_set_value(GTK_RANGE(w), v)
#define IDX(w) gtk_combo_box_get_active(GTK_COMBO_BOX(w))
#define TELL(t) LABEL(status, t)
static GtkWidget *box(GtkOrientation o, int gap) { return gtk_box_new(o, gap); }
static void put(GtkWidget *b, GtkWidget *w, gboolean fill) {
  gtk_box_pack_start(GTK_BOX(b), w, fill, fill, 0);
}
static GtkWidget *label(const char *text, const char *name) {
  GtkWidget *w = gtk_label_new(text);
  gtk_widget_set_name(w, name);
  gtk_label_set_xalign(GTK_LABEL(w), 0);
  gtk_label_set_ellipsize(GTK_LABEL(w), PANGO_ELLIPSIZE_END);
  return w;
}
static GtkWidget *button(const char *text, GCallback cb) {
  GtkWidget *b = gtk_button_new_with_label(text);
  g_signal_connect(b, "clicked", cb, NULL);
  return b;
}
static void icon(GtkWidget *btn, const char *name) {
  gtk_button_set_image(GTK_BUTTON(btn), gtk_image_new_from_icon_name(
                                            name, GTK_ICON_SIZE_LARGE_TOOLBAR));
  gtk_button_set_always_show_image(GTK_BUTTON(btn), TRUE);
}
static GtkWidget *tool(const char *name, const char *tip, GCallback cb) {
  GtkWidget *b = gtk_button_new();
  icon(b, name);
  gtk_widget_set_tooltip_text(b, tip);
  g_signal_connect(b, "clicked", cb, NULL);
  return b;
}
static void stamp(gint64 ns, char *s) {
  int t = (int)(MAX(ns, 0) / GST_SECOND);
  g_snprintf(s, 24, "%d:%02d", t / 60, t % 60);
}
static int index_of(GPtrArray *arr, Track *t) {
  guint i;
  return g_ptr_array_find(arr, t, &i) ? (int)i : -1;
}
static GdkPixbuf *art(Track *t, int size) {
  g_autofree char *fallback = g_build_filename(assets, "0.jpg", NULL);
  const char *path = t && t->cover ? t->cover : fallback;
  if (size == 55) {
    GdkPixbuf *hit = g_hash_table_lookup(thumbs, path);
    if (hit)
      return g_object_ref(hit);
  }
  GdkPixbuf *pix =
      gdk_pixbuf_new_from_file_at_scale(path, size, size, TRUE, NULL);
  if (size == 55 && pix)
    g_hash_table_insert(thumbs, g_strdup(path), g_object_ref(pix));
  return pix;
}
static void header(void) {
  LABEL(title, current ? current->title : "À toi de jouer");
  LABEL(artist, current ? current->artist : "Importe un fichier ou un dossier");
  gtk_button_set_label(GTK_BUTTON(fav),
                       current && current->favorite ? "♥" : "♡");
  g_autoptr(GdkPixbuf) pix = art(current, 290);
  gtk_image_set_from_pixbuf(GTK_IMAGE(cover), pix);
  const char *suffix = current ? strrchr(current->path, '.') : NULL;
  g_autofree char *fmt = g_ascii_strup(suffix ? suffix + 1 : "", -1);
  LABEL(info, fmt);
}
enum { PIX, TEXT, LENGTH, PTR, NCOLS };
static Track *selected(void) {
  GtkTreeIter it;
  Track *t = NULL;
  if (gtk_tree_selection_get_selected(
          gtk_tree_view_get_selection(GTK_TREE_VIEW(list)), NULL, &it))
    gtk_tree_model_get(GTK_TREE_MODEL(model), &it, PTR, &t, -1);
  return t;
}
static void render(void) {
  Track *sel = selected();
  gtk_list_store_clear(model);
  GPtrArray *arr = library ? tracks : order;
  const char *needle = gtk_entry_get_text(GTK_ENTRY(search));
  for (guint i = 0; i < arr->len; i++) {
    Track *t = arr->pdata[i];
    if (ACTIVE(favfilter) && !t->favorite)
      continue;
    g_autofree char *text = g_strconcat(t->title, " ", t->artist, NULL);
    if (*needle && !g_str_match_string(needle, text, TRUE))
      continue;
    g_autofree char *markup = g_markup_printf_escaped(
        "<b><span foreground=\"%s\">%s%s</span></b>\n<span size=\"small\" "
        "foreground=\"#bdc2c9\">%s</span>",
        t == current ? "#83ffc1" : "#ffffff", t->favorite ? "♥  " : "",
        t->title, t->artist);
    char duration[24] = "";
    if (t->duration > 0)
      stamp(t->duration, duration);
    GtkTreeIter it;
    g_autoptr(GdkPixbuf) pix = art(t, 55);
    gtk_list_store_insert_with_values(model, &it, -1, PIX, pix, TEXT, markup,
                                      LENGTH, duration, PTR, t, -1);
    if (t == sel)
      gtk_tree_selection_select_iter(
          gtk_tree_view_get_selection(GTK_TREE_VIEW(list)), &it);
  }
  LABEL(view, library ? "Bibliothèque" : "File d’attente");
  gtk_button_set_label(GTK_BUTTON(primary),
                       library ? "Ajouter à la file" : "Lire");
  gtk_widget_set_sensitive(up, !library);
  gtk_widget_set_sensitive(down, !library);
  gtk_widget_set_tooltip_text(
      remove_btn, library
                      ? "Retirer de la bibliothèque, sans effacer le fichier"
                      : "Retirer de la file");
}
static void set_playing(gboolean on) {
  playing = on;
  icon(play,
       on ? "media-playback-pause-symbolic" : "media-playback-start-symbolic");
  gtk_widget_set_tooltip_text(play, on ? "Pause" : "Lire");
}
static void load_track(Track *t, gboolean run, gint64 start) {
  gst_element_set_state(player, GST_STATE_NULL);
  current = t;
  position = start;
  restoring = start > 0;
  loading = !!t;
  header();
  render();
  set_playing(t && run);
  TELL("");
  LABEL(elapsed, "0:00");
  LABEL(total, "–:––");
  SET(bar, 0);
  if (!t)
    return;
  g_autofree char *uri = g_filename_to_uri(t->path, NULL, NULL);
  g_object_set(player, "uri", uri, NULL);
  gst_element_set_state(player, run ? GST_STATE_PLAYING : GST_STATE_PAUSED);
}
static void toggle(void) {
  if (!current) {
    if (order->len)
      load_track(order->pdata[0], TRUE, 0);
    else
      TELL("Ajoute un titre à la file.");
    return;
  }
  GstState state;
  gst_element_get_state(player, &state, NULL, 0);
  if (!playing && state == GST_STATE_NULL) {
    load_track(current, TRUE, position);
    return;
  }
  set_playing(!playing);
  gst_element_set_state(player, playing ? GST_STATE_PLAYING : GST_STATE_PAUSED);
}
static void advance(int delta, gboolean automatic) {
  int n = (int)order->len, i = index_of(order, current);
  if (automatic && IDX(repeat) == 2 && current) {
    load_track(current, TRUE, 0);
    return;
  }
  if (!n) {
    load_track(NULL, FALSE, 0);
    return;
  }
  if (ACTIVE(randomize) && n > 1 && delta > 0) {
    int j = g_random_int_range(0, n - 1);
    i = j + (j >= i && i >= 0);
  } else {
    i += delta;
    if (i >= n && automatic && IDX(repeat) == 0) {
      load_track(current, FALSE, 0);
      return;
    }
    i = (i + n) % n;
  }
  load_track(order->pdata[i], TRUE, 0);
}
static void next(void) { advance(1, FALSE); }
static void previous(void) {
  if (position > 3 * GST_SECOND && current)
    load_track(current, playing, 0);
  else
    advance(-1, FALSE);
}
static gboolean seek(GtkRange *r, GtkScrollType type, double v, gpointer data) {
  if (current && current->duration > 0)
    gst_element_seek_simple(player, GST_FORMAT_TIME,
                            GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_ACCURATE,
                            (gint64)(v * current->duration));
  return FALSE;
}
static gboolean tick(gpointer unused) {
  gint64 dur = 0, p = 0;
  if (!current || loading)
    return G_SOURCE_CONTINUE;
  if (gst_element_query_duration(player, GST_FORMAT_TIME, &dur) && dur > 0) {
    current->duration = dur;
    char s[24];
    stamp(dur, s);
    LABEL(total, s);
  }
  if (gst_element_query_position(player, GST_FORMAT_TIME, &p) && p >= 0) {
    position = p;
    char s[24];
    stamp(p, s);
    LABEL(elapsed, s);
    if (dur > 0)
      SET(bar, (double)p / dur);
  }
  return G_SOURCE_CONTINUE;
}
static gboolean bus_event(GstBus *bus, GstMessage *m, gpointer unused) {
  switch (GST_MESSAGE_TYPE(m)) {
  case GST_MESSAGE_ASYNC_DONE:
    if (!loading)
      break;
    loading = FALSE;
    failures = 0;
    if (restoring) {
      restoring = FALSE;
      gst_element_seek_simple(player, GST_FORMAT_TIME, GST_SEEK_FLAG_FLUSH,
                              position);
    }
    tick(NULL);
    render();
    break;
  case GST_MESSAGE_EOS:
    advance(1, TRUE);
    break;
  case GST_MESSAGE_ERROR: {
    GError *e = NULL;
    gst_message_parse_error(m, &e, NULL);
    g_warning("%s", e->message);
    gboolean skip = playing && ++failures < (int)order->len && IDX(repeat) != 2;
    gst_element_set_state(player, GST_STATE_NULL);
    set_playing(FALSE);
    loading = FALSE;
    if (skip)
      advance(1, FALSE);
    TELL(e->message);
    g_error_free(e);
    break;
  }
  case GST_MESSAGE_TAG: {
    if (!current)
      break;
    GstTagList *tags = NULL;
    gst_message_parse_tag(m, &tags);
    char *val = NULL;
    gboolean changed = FALSE;
    GstSample *image = NULL;
    if (gst_tag_list_get_sample(tags, GST_TAG_IMAGE, &image)) {
      GstBuffer *buf = gst_sample_get_buffer(image);
      GstMapInfo map;
      if (buf && gst_buffer_get_size(buf) < 12 * 1024 * 1024 &&
          gst_buffer_map(buf, &map, GST_MAP_READ)) {
        g_autofree char *cache =
            g_build_filename(g_get_user_cache_dir(), "onde-studio", NULL);
        g_autofree char *key =
            g_compute_checksum_for_data(G_CHECKSUM_SHA256, map.data, map.size);
        g_autofree char *path = g_build_filename(cache, key, NULL);
        if (!g_mkdir_with_parents(cache, 0700) &&
            (g_file_test(path, G_FILE_TEST_EXISTS) ||
             g_file_set_contents(path, (const char *)map.data, map.size,
                                 NULL))) {
          g_free(current->cover);
          current->cover = g_strdup(path);
          changed = TRUE;
        }
        gst_buffer_unmap(buf, &map);
      }
      gst_sample_unref(image);
    }
    if (gst_tag_list_get_string(tags, GST_TAG_TITLE, &val)) {
      g_free(current->title);
      current->title = val;
      changed = TRUE;
    }
    if (gst_tag_list_get_string(tags, GST_TAG_ARTIST, &val)) {
      g_free(current->artist);
      current->artist = val;
      changed = TRUE;
    }
    if (changed) {
      header();
      render();
    }
    gst_tag_list_unref(tags);
    break;
  }
  default:
    break;
  }
  return TRUE;
}
static void activate(void) {
  Track *t = selected();
  if (!t)
    return;
  if (index_of(order, t) < 0)
    g_ptr_array_add(order, t);
  load_track(t, TRUE, 0);
}
static void add_selected(void) {
  Track *t = selected();
  if (!library) {
    activate();
    return;
  }
  if (!t)
    return;
  if (index_of(order, t) < 0) {
    g_ptr_array_add(order, t);
    TELL("Titre ajouté.");
  } else
    TELL("Déjà dans la file.");
}
static void move(GtkWidget *w, gpointer data) {
  Track *t = selected();
  int i = index_of(order, t), j = i + (w == up ? -1 : 1);
  if (library || i < 0 || j < 0 || j >= (int)order->len)
    return;
  order->pdata[i] = order->pdata[j];
  order->pdata[j] = t;
  render();
}
static void remove_item(void) {
  Track *t = selected();
  if (!t)
    return;
  if (library) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(win), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
        GTK_BUTTONS_YES_NO,
        "Retirer « %s » de la bibliothèque ? Le fichier sera conservé.",
        t->title);
    int res = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (res != GTK_RESPONSE_YES)
      return;
  }
  gboolean same = current == t;
  int i = index_of(order, t);
  if (same)
    load_track(NULL, FALSE, 0);
  gtk_list_store_clear(model);
  if (library)
    forget(t);
  else
    g_ptr_array_remove(order, t);
  if (same && order->len)
    load_track(order->pdata[MAX(i, 0) % order->len], FALSE, 0);
  else
    render();
}
static void heart(void) {
  if (current) {
    current->favorite = !current->favorite;
    header();
    render();
  }
}
static void switch_view(GtkWidget *b, gpointer data) {
  library = GPOINTER_TO_INT(data);
  gtk_entry_set_text(GTK_ENTRY(search), "");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(favfilter), FALSE);
  render();
}
static void scan(const char *path, GPtrArray *paths, int depth) {
  if (depth > 48 || g_file_test(path, G_FILE_TEST_IS_SYMLINK))
    return;
  if (!g_file_test(path, G_FILE_TEST_IS_DIR)) {
    g_ptr_array_add(paths, g_strdup(path));
    return;
  }
  GDir *d = g_dir_open(path, 0, NULL);
  if (!d)
    return;
  const char *s;
  while ((s = g_dir_read_name(d)))
    if (*s != '.') {
      g_autofree char *p = g_build_filename(path, s, NULL);
      scan(p, paths, depth + 1);
    }
  g_dir_close(d);
}
static void worker(GTask *task, gpointer obj, gpointer data,
                   GCancellable *cancel) {
  GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
  for (GSList *l = data; l; l = l->next)
    scan(l->data, paths, 0);
  g_task_return_pointer(task, paths, (GDestroyNotify)g_ptr_array_unref);
}
static void free_paths(gpointer data) { g_slist_free_full(data, g_free); }
static void imported(GObject *obj, GAsyncResult *res, gpointer data) {
  g_autoptr(GPtrArray) paths = g_task_propagate_pointer(G_TASK(res), NULL);
  guint before = tracks->len;
  for (guint i = 0; i < paths->len; i++)
    add_file(paths->pdata[i]);
  if (!current && order->len)
    load_track(order->pdata[0], FALSE, 0);
  switch_view(NULL, GINT_TO_POINTER(1));
  g_autofree char *msg = g_strdup_printf(
      "%u nouveau(x) titre(s) · double-clic pour lire", tracks->len - before);
  TELL(msg);
}
static void choose(GtkWidget *w, gpointer dir) {
  GtkWidget *d = gtk_file_chooser_dialog_new(
      "Importer", GTK_WINDOW(win),
      dir ? GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER
          : GTK_FILE_CHOOSER_ACTION_OPEN,
      "Annuler", GTK_RESPONSE_CANCEL, "Ajouter", GTK_RESPONSE_ACCEPT, NULL);
  gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), TRUE);
  if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
    GSList *l = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
    TELL("Recherche des titres…");
    GTask *task = g_task_new(NULL, NULL, imported, NULL);
    g_task_set_task_data(task, l, free_paths);
    g_task_run_in_thread(task, worker);
    g_object_unref(task);
  }
  gtk_widget_destroy(d);
}
static void apply(void) {
  audio_eq(gains, ACTIVE(enabled), VALUE(volume));
  gtk_widget_queue_draw(graph);
}
static void profile(void) {
  if (updating)
    return;
  int p = IDX(presets);
  if (p < 0)
    return;
  updating = TRUE;
  memcpy(gains, p == 5 ? personal : profiles[p], sizeof gains);
  for (int i = 0; i < 8; i++)
    SET(bands[i], gains[i]);
  updating = FALSE;
  apply();
}
static void adjust(void) {
  if (updating)
    return;
  updating = TRUE;
  for (int i = 0; i < 8; i++)
    personal[i] = gains[i] = VALUE(bands[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(presets), 5);
  updating = FALSE;
  apply();
}
static gboolean draw(GtkWidget *w, cairo_t *c, gpointer data) {
  int width = gtk_widget_get_allocated_width(w),
      height = gtk_widget_get_allocated_height(w);
  cairo_set_source_rgb(c, .2, .21, .22);
  cairo_set_line_width(c, 1);
  for (int j = 0; j < 5; j++) {
    cairo_move_to(c, 0, height * j / 4.);
    cairo_line_to(c, width, height * j / 4.);
  }
  cairo_stroke(c);
  for (int x = 0; x <= width; x++) {
    double sum = 0;
    for (int i = 0; i < 8; i++) {
      double d = x * 8. / width - i - .5;
      sum += gains[i] / (1 + 6 * d * d);
    }
    cairo_line_to(c, x, height * (.5 - sum / 24.));
  }
  cairo_set_source_rgba(c, .5, 1, .75, ACTIVE(enabled) ? .8 : .2);
  cairo_set_line_width(c, 2);
  cairo_stroke_preserve(c);
  cairo_line_to(c, width, height);
  cairo_line_to(c, 0, height);
  cairo_set_source_rgba(c, .4, 1, .75, .07);
  cairo_fill(c);
  return FALSE;
}
static int pref(const char *key, int def) {
  return g_key_file_has_key(prefs, "studio", key, NULL)
             ? g_key_file_get_integer(prefs, "studio", key, NULL)
             : def;
}
static gboolean save(void) {
#define SAVE(k, v) g_key_file_set_integer(prefs, "studio", k, v)
  SAVE("volume", (int)round(VALUE(volume) * 100));
  SAVE("enabled", ACTIVE(enabled));
  SAVE("profile", IDX(presets));
  SAVE("repeat", IDX(repeat));
  SAVE("shuffle", ACTIVE(randomize));
  g_key_file_set_double_list(prefs, "studio", "personal", personal, 8);
  return save_catalog(position);
}
static gboolean quit(GtkWidget *w, GdkEvent *ev, gpointer data) {
  if (!save()) {
    GtkWidget *d = gtk_message_dialog_new(
        GTK_WINDOW(win), GTK_DIALOG_MODAL, GTK_MESSAGE_WARNING,
        GTK_BUTTONS_YES_NO, "Sauvegarde impossible. Quitter quand même ?");
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    if (r != GTK_RESPONSE_YES)
      return TRUE;
  }
  gtk_main_quit();
  return TRUE;
}
static gboolean keys(GtkWidget *w, GdkEventKey *e, gpointer data) {
  if ((e->state & GDK_CONTROL_MASK) && e->keyval == GDK_KEY_f) {
    gtk_widget_grab_focus(search);
    return TRUE;
  }
  if ((e->state & GDK_CONTROL_MASK) && e->keyval == GDK_KEY_o) {
    choose(NULL, NULL);
    return TRUE;
  }
  if ((e->state & GDK_CONTROL_MASK) && e->keyval == GDK_KEY_q) {
    quit(NULL, NULL, NULL);
    return TRUE;
  }
  if (GTK_IS_ENTRY(gtk_window_get_focus(GTK_WINDOW(win))))
    return FALSE;
  if (e->keyval == GDK_KEY_space) {
    toggle();
    return TRUE;
  }
  if (e->state & GDK_CONTROL_MASK) {
    if (e->keyval == GDK_KEY_Right) {
      next();
      return TRUE;
    }
    if (e->keyval == GDK_KEY_Left) {
      previous();
      return TRUE;
    }
  }
  return FALSE;
}
static GtkWidget *combo(const char **values, int index) {
  GtkWidget *c = gtk_combo_box_text_new();
  for (int i = 0; values[i]; i++)
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(c), values[i]);
  gtk_combo_box_set_active(GTK_COMBO_BOX(c), index);
  return c;
}
// GTK passes the emitting widget and the connection data to each handler.
#define ACTION(fn)                                                             \
  static void on_##fn(GtkWidget *sender, gpointer data) { fn(); }
ACTION(heart)
ACTION(previous)
ACTION(next)
ACTION(toggle)
ACTION(remove_item)
ACTION(add_selected)
ACTION(adjust)
ACTION(render)
ACTION(apply)
ACTION(profile)
static void on_activate(GtkTreeView *tree, GtkTreePath *path,
                        GtkTreeViewColumn *column, gpointer data) {
  activate();
}
static GtkWidget *studio_panel(void) {
  GtkWidget *left = box(1, 20);
  gtk_container_set_border_width(GTK_CONTAINER(left), 24);
  GtkWidget *now = box(0, 24);
  put(left, now, 0);
  cover = gtk_image_new();
  gtk_widget_set_size_request(cover, 290, 290);
  put(now, cover, 0);
  GtkWidget *meta = box(1, 12);
  put(now, meta, 1);
  gtk_widget_set_valign(meta, GTK_ALIGN_CENTER);
  GtkWidget *line = box(0, 3);
  put(meta, line, 0);
  put(line, title = label("", "title"), 1);
  put(line, fav = button("♡", G_CALLBACK(on_heart)), 0);
  gtk_widget_set_name(fav, "star");
  put(meta, artist = label("", "artist"), 0);
  put(meta, info = label("", "accent"), 0);
  line = box(0, 4);
  put(meta, line, 0);
  put(line, elapsed = label("0:00", "time"), 0);
  bar = gtk_scale_new_with_range(0, 0, 1, .001);
  gtk_scale_set_draw_value(GTK_SCALE(bar), FALSE);
  put(line, bar, 1);
  ON(bar, "change-value", seek);
  put(line, total = label("–:––", "time"), 0);
  line = box(0, 14);
  gtk_widget_set_halign(line, GTK_ALIGN_CENTER);
  put(meta, line, 0);
  put(line,
      tool("media-skip-backward-symbolic", "Précédent",
           G_CALLBACK(on_previous)),
      0);
  put(line,
      play =
          tool("media-playback-start-symbolic", "Lire", G_CALLBACK(on_toggle)),
      0);
  gtk_widget_set_name(play, "play");
  gtk_widget_set_size_request(play, 62, 62);
  put(line, tool("media-skip-forward-symbolic", "Suivant", G_CALLBACK(on_next)),
      0);
  line = box(0, 6);
  put(left, line, 0);
  randomize = gtk_toggle_button_new_with_label("Aléatoire");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(randomize),
                               pref("shuffle", 0));
  put(line, randomize, 0);
  const char *modes[] = {"Sans répétition", "Répéter la file",
                         "Répéter le titre", NULL};
  put(line, repeat = combo(modes, CLAMP(pref("repeat", 0), 0, 2)), 0);
  put(line, label("Volume", "time"), 0);
  put(line, volume = gtk_scale_new_with_range(0, 0, 1, .01), 1);
  gtk_scale_set_draw_value(GTK_SCALE(volume), FALSE);
  SET(volume, pref("volume", 70) / 100.);
  put(left, gtk_separator_new(0), 0);
  line = box(0, 12);
  put(left, line, 0);
  put(line, label("Égaliseur", "heading"), 1);
  const char *names[] = {"Acoustique", "Neutre",  "Basses profondes",
                         "Voix",       "Électro", "Personnel",
                         NULL};
  put(line, presets = combo(names, CLAMP(pref("profile", 0), 0, 5)), 0);
  enabled = gtk_check_button_new_with_label("Activé");
  gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(enabled), pref("enabled", 1));
  put(line, enabled, 0);
  gsize n = 0;
  g_autofree double *saved =
      g_key_file_get_double_list(prefs, "studio", "personal", &n, NULL);
  if (n == 8)
    for (int i = 0; i < 8; i++)
      personal[i] = CLAMP(saved[i], -12, 12);
  GtkWidget *overlay = gtk_overlay_new();
  put(left, overlay, 1);
  graph = gtk_drawing_area_new();
  gtk_widget_set_size_request(graph, -1, 140);
  gtk_widget_set_margin_bottom(graph, 32);
  gtk_container_add(GTK_CONTAINER(overlay), graph);
  ON(graph, "draw", draw);
  GtkWidget *grid = box(0, 0);
  gtk_box_set_homogeneous(GTK_BOX(grid), TRUE);
  gtk_overlay_add_overlay(GTK_OVERLAY(overlay), grid);
  for (int i = 0; i < 8; i++) {
    GtkWidget *col = box(1, 5);
    put(grid, col, 1);
    bands[i] = gtk_scale_new_with_range(1, -12, 12, .5);
    gtk_range_set_inverted(GTK_RANGE(bands[i]), TRUE);
    gtk_scale_set_draw_value(GTK_SCALE(bands[i]), FALSE);
    gtk_widget_set_halign(bands[i], GTK_ALIGN_CENTER);
    put(col, bands[i], 1);
    g_autofree char *s = hz[i] < 1000 ? g_strdup_printf("%d Hz", hz[i])
                                      : g_strdup_printf("%d kHz", hz[i] / 1000);
    GtkWidget *l = label(s, "time");
    gtk_widget_set_halign(l, GTK_ALIGN_CENTER);
    put(col, l, 0);
    ON(bands[i], "value-changed", on_adjust);
  }
  ON(enabled, "toggled", on_apply);
  ON(volume, "value-changed", on_apply);
  ON(presets, "changed", on_profile);
  profile();
  return left;
}
static GtkWidget *sidebar(void) {
  GtkWidget *side = box(1, 12);
  gtk_widget_set_name(side, "side");
  gtk_widget_set_size_request(side, 360, -1);
  put(side, view = label("File d’attente", "heading"), 0);
  GtkWidget *line = box(0, 6);
  put(side, line, 0);
  put(line, search = gtk_search_entry_new(), 1);
  gtk_entry_set_placeholder_text(GTK_ENTRY(search), "Rechercher");
  ON(search, "changed", on_render);
  put(line, favfilter = gtk_toggle_button_new_with_label("♥"), 0);
  gtk_widget_set_tooltip_text(favfilter, "Favoris");
  ON(favfilter, "toggled", on_render);
  GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
  put(side, scroll, 1);
  gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER,
                                 GTK_POLICY_AUTOMATIC);
  model = gtk_list_store_new(NCOLS, GDK_TYPE_PIXBUF, G_TYPE_STRING,
                             G_TYPE_STRING, G_TYPE_POINTER);
  list = gtk_tree_view_new_with_model(GTK_TREE_MODEL(model));
  gtk_container_add(GTK_CONTAINER(scroll), list);
  gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(list), FALSE);
  gtk_tree_view_set_enable_search(GTK_TREE_VIEW(list), FALSE);
  GtkCellRenderer *pix = gtk_cell_renderer_pixbuf_new();
  g_object_set(pix, "ypad", 8u, "xpad", 6u, NULL);
  gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(list), -1, "", pix,
                                              "pixbuf", PIX, NULL);
  GtkCellRenderer *text = gtk_cell_renderer_text_new();
  g_object_set(text, "ellipsize", PANGO_ELLIPSIZE_END, "xpad", 10u, NULL);
  gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(list), -1, "Titre",
                                              text, "markup", TEXT, NULL);
  gtk_tree_view_column_set_expand(
      gtk_tree_view_get_column(GTK_TREE_VIEW(list), 1), TRUE);
  gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(list), -1, "Durée",
                                              gtk_cell_renderer_text_new(),
                                              "text", LENGTH, NULL);
  ON(list, "row-activated", on_activate);
  line = box(0, 4);
  put(side, line, 0);
  put(line, primary = button("Lire", G_CALLBACK(on_add_selected)), 1);
  put(line, up = tool("go-up-symbolic", "Monter", G_CALLBACK(move)), 0);
  put(line, down = tool("go-down-symbolic", "Descendre", G_CALLBACK(move)), 0);
  put(line,
      remove_btn =
          tool("list-remove-symbolic", "Retirer", G_CALLBACK(on_remove_item)),
      0);
  return side;
}
static void ui(void) {
  GtkCssProvider *css = gtk_css_provider_new();
  g_autofree char *style = g_build_filename(assets, "studio.css", NULL);
  gtk_css_provider_load_from_path(css, style, NULL);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);
  win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(win), "ONDE Studio");
  gtk_window_set_default_size(GTK_WINDOW(win), 1220, 800);
  gtk_widget_set_name(win, "onde");
  ON(win, "delete-event", quit);
  ON(win, "key-press-event", keys);
  GtkWidget *root = box(1, 0);
  gtk_container_add(GTK_CONTAINER(win), root);
  GtkWidget *nav = box(0, 12);
  gtk_widget_set_name(nav, "nav");
  put(root, nav, 0);
  put(nav, label("∿  O N D E", "brand"), 1);
  const char *tabs[] = {"File d’attente", "Bibliothèque", "Fichiers +",
                        "Dossier +"};
  for (int i = 0; i < 4; i++) {
    GtkWidget *b = gtk_button_new_with_label(tabs[i]);
    put(nav, b, 0);
    g_signal_connect(b, "clicked",
                     i < 2 ? G_CALLBACK(switch_view) : G_CALLBACK(choose),
                     GINT_TO_POINTER(i % 2));
  }
  GtkWidget *row = box(0, 0);
  put(root, row, 1);
  put(row, studio_panel(), 1);
  put(row, sidebar(), 0);
  put(root, status = label("", "status"), 0);
  gtk_widget_show_all(win);
}
int main(int argc, char **argv) {
  gst_init(&argc, &argv);
  gtk_init(&argc, &argv);
  g_object_set(gtk_settings_get_default(), "gtk-application-prefer-dark-theme",
               TRUE, NULL);
  g_autofree char *exe = g_file_read_link("/proc/self/exe", NULL);
  g_autofree char *dir = g_path_get_dirname(exe ? exe : argv[0]);
  g_autofree char *local = g_build_filename(dir, "assets", NULL);
  g_autofree char *installed =
      g_build_filename(dir, "..", "share", "onde-studio", NULL);
  catalog_init(g_file_test(local, G_FILE_TEST_IS_DIR) ? local : installed);
  if (!audio_init(g_getenv("ONDE_TEST_SILENT") != NULL)) {
    g_printerr("Installez GStreamer plugins-base et plugins-good.\n");
    return 1;
  }
  Track *first = NULL;
  for (int i = 1; i < argc; i++) {
    g_autofree char *p = g_canonicalize_filename(argv[i], NULL);
    add_file(p);
    for (guint j = 0; !first && j < tracks->len; j++) {
      Track *t = tracks->pdata[j];
      if (!strcmp(t->path, p))
        first = t;
    }
  }
  thumbs =
      g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_object_unref);
  ui();
  GstBus *bus = gst_element_get_bus(player);
  guint watch = gst_bus_add_watch(bus, bus_event, NULL);
  gst_object_unref(bus);
  load_track(first ? first : current, first != NULL,
             first ? 0
                   : g_key_file_get_int64(prefs, "studio", "position", NULL));
  guint timer = g_timeout_add(250, tick, NULL);
  gtk_main();
  g_source_remove(timer);
  g_source_remove(watch);
  audio_close();
  gtk_widget_destroy(win);
  g_object_unref(model);
  g_hash_table_unref(thumbs);
  catalog_free();
  return 0;
}
