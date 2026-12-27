#pragma once
#include <glib.h>
typedef struct {
  char *path, *title, *artist, *cover;
  gboolean favorite;
  gint64 duration;
} Track;
extern GPtrArray *tracks, *order;
extern Track *current;
extern GKeyFile *prefs;
extern char *assets;
void catalog_init(const char *dir);
gboolean add_file(const char *path);
void forget(Track *track);
gboolean save_catalog(gint64 position);
void catalog_free(void);
