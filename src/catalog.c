#include "catalog.h"
#include <string.h>
GPtrArray *tracks, *order;
Track *current;
GKeyFile *prefs;
char *assets;
static char *state;
static GHashTable *known;
static const char *titles[] = {"Orbite", "Altitude", "Clarté",  "Vesprée",
                               "Dunes",  "Cascade",  "Sillage", "Néon"};
static const char *artists[] = {"Sélène",       "Armand Lenoir", "Nina Vastre",
                                "Léo Marchal",  "Élise Caron",   "Mathis Belin",
                                "Clara Montet", "Romain Skye"};
static void release(gpointer data) {
  Track *t = data;
  g_free(t->path);
  g_free(t->title);
  g_free(t->artist);
  g_free(t->cover);
  g_free(t);
}
static Track *append(const char *path) {
  if (!path || !g_utf8_validate(path, -1, NULL))
    return NULL;
  g_autofree char *abs = g_canonicalize_filename(path, NULL);
  if (g_hash_table_contains(known, abs))
    return NULL;
  Track *t = g_new0(Track, 1);
  t->path = g_strdup(abs);
  t->title = g_path_get_basename(abs);
  char *ext = strrchr(t->title, '.');
  if (ext)
    *ext = 0;
  t->artist = g_strdup("Ma musique");
  g_autofree char *dir = g_path_get_dirname(abs);
  if (!strcmp(dir, assets) && strlen(t->title) == 1 && *t->title >= '0' &&
      *t->title <= '7') {
    int i = *t->title - '0';
    g_free(t->title);
    g_free(t->artist);
    t->title = g_strdup(titles[i]);
    t->artist = g_strdup(artists[i]);
    t->cover = g_strdup_printf("%s/%d.jpg", assets, i);
    t->duration = 16000000000LL;
  } else {
    const char *names[] = {"cover.jpg", "folder.jpg", "cover.png", "Folder.jpg",
                           NULL};
    for (int i = 0; names[i]; i++) {
      g_autofree char *p = g_build_filename(dir, names[i], NULL);
      if (g_file_test(p, G_FILE_TEST_IS_REGULAR)) {
        t->cover = g_strdup(p);
        break;
      }
    }
  }
  g_hash_table_insert(known, t->path, t);
  g_ptr_array_add(tracks, t);
  return t;
}
gboolean add_file(const char *path) {
  const char *ext = strrchr(path, '.');
  const char *types[] = {".mp3", ".wav", ".flac", ".m4a", ".opus", ".ogg",
                         ".aac", ".oga", ".aiff", ".wma", NULL};
  if (!ext || !g_file_test(path, G_FILE_TEST_IS_REGULAR))
    return FALSE;
  for (int i = 0; types[i]; i++)
    if (!g_ascii_strcasecmp(ext, types[i])) {
      Track *t = append(path);
      if (!t)
        return FALSE;
      g_ptr_array_add(order, t);
      return TRUE;
    }
  return FALSE;
}
void forget(Track *t) {
  g_ptr_array_remove(order, t);
  if (t == current)
    current = NULL;
  g_hash_table_remove(known, t->path);
  g_ptr_array_remove(tracks, t);
}
void catalog_init(const char *dir) {
  assets = g_canonicalize_filename(dir, NULL);
  tracks = g_ptr_array_new_with_free_func(release);
  order = g_ptr_array_new();
  known = g_hash_table_new(g_str_hash, g_str_equal);
  prefs = g_key_file_new();
  g_autofree char *base =
      g_build_filename(g_get_user_config_dir(), "onde-studio", NULL);
  g_mkdir_with_parents(base, 0700);
  state = g_build_filename(base, "library.ini", NULL);
  if (!g_file_test(state, G_FILE_TEST_EXISTS)) {
    for (int i = 0; i < 8; i++) {
      g_autofree char *p = g_strdup_printf("%s/%d.mp3", assets, i);
      add_file(p);
    }
    if (order->len)
      current = order->pdata[0];
    return;
  }
  GError *error = NULL;
  if (!g_key_file_load_from_file(prefs, state, 0, &error))
    g_error("Lecture de %s impossible : %s", state, error->message);
  int n = g_key_file_get_integer(prefs, "studio", "count", NULL);
  for (int i = 0; i < n; i++) {
    g_autofree char *key = g_strdup_printf("track%d", i);
    g_autofree char *p = g_key_file_get_string(prefs, key, "path", NULL);
    Track *t = append(p);
    if (!t)
      continue;
    t->favorite = g_key_file_get_boolean(prefs, key, "favorite", NULL);
    if (g_key_file_has_key(prefs, key, "title", NULL)) {
      g_free(t->title);
      t->title = g_key_file_get_string(prefs, key, "title", NULL);
    }
    if (g_key_file_has_key(prefs, key, "artist", NULL)) {
      g_free(t->artist);
      t->artist = g_key_file_get_string(prefs, key, "artist", NULL);
    }
    g_autofree char *cover = g_key_file_get_string(prefs, key, "cover", NULL);
    if (cover && g_file_test(cover, G_FILE_TEST_IS_REGULAR)) {
      g_free(t->cover);
      t->cover = g_strdup(cover);
    }
    t->duration = g_key_file_get_int64(prefs, key, "duration", NULL);
  }
  gsize len = 0;
  g_autofree int *ids =
      g_key_file_get_integer_list(prefs, "studio", "queue", &len, NULL);
  for (gsize i = 0; i < len; i++)
    if (ids[i] >= 0 && (guint)ids[i] < tracks->len)
      g_ptr_array_add(order, tracks->pdata[ids[i]]);
  g_autofree char *p = g_key_file_get_string(prefs, "studio", "current", NULL);
  if (p)
    current = g_hash_table_lookup(known, p);
}
gboolean save_catalog(gint64 pos) {
  int old = g_key_file_get_integer(prefs, "studio", "count", NULL);
  for (guint i = 0; i < tracks->len || i < (guint)MAX(0, old); i++) {
    g_autofree char *k = g_strdup_printf("track%u", i);
    if (i >= tracks->len) {
      g_key_file_remove_group(prefs, k, NULL);
      continue;
    }
    Track *t = tracks->pdata[i];
    g_key_file_set_string(prefs, k, "path", t->path);
    g_key_file_set_string(prefs, k, "cover", t->cover ? t->cover : "");
    g_key_file_set_string(prefs, k, "title", t->title);
    g_key_file_set_string(prefs, k, "artist", t->artist);
    g_key_file_set_boolean(prefs, k, "favorite", t->favorite);
    g_key_file_set_int64(prefs, k, "duration", t->duration);
  }
  g_key_file_set_integer(prefs, "studio", "count", tracks->len);
  g_key_file_set_string(prefs, "studio", "current",
                        current ? current->path : "");
  g_key_file_set_int64(prefs, "studio", "position", pos);
  g_autofree int *ids = g_new0(int, order->len + 1);
  for (guint i = 0; i < order->len; i++) {
    guint j = 0;
    g_ptr_array_find(tracks, order->pdata[i], &j);
    ids[i] = j;
  }
  g_key_file_set_integer_list(prefs, "studio", "queue", ids, order->len);
  return g_key_file_save_to_file(prefs, state, NULL);
}
void catalog_free(void) {
  g_hash_table_unref(known);
  g_ptr_array_unref(order);
  g_ptr_array_unref(tracks);
  g_key_file_unref(prefs);
  g_free(assets);
  g_free(state);
  current = NULL;
}
