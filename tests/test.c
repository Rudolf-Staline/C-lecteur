#include "audio.h"
#include "catalog.h"
#include <glib/gstdio.h>
static void catalog(void) {
  catalog_init("assets");
  g_assert_cmpuint(tracks->len, ==, 8);
  g_assert_false(add_file("assets/0.mp3"));
  g_assert_false(add_file("Makefile"));
  current = tracks->pdata[4];
  current->favorite = TRUE;
  g_ptr_array_remove(order, tracks->pdata[2]);
  forget(tracks->pdata[0]);
  g_assert_true(save_catalog(4000000000LL));
  catalog_free();
  catalog_init("assets");
  g_assert_true(current->favorite);
  g_assert_cmpstr(current->title, ==, "Dunes");
  g_assert_cmpuint(order->len, ==, 6);
  g_assert_true(order->pdata[2] == current);
  g_assert_cmpint(g_key_file_get_int64(prefs, "studio", "position", NULL), ==,
                  4000000000LL);
  while (tracks->len)
    forget(tracks->pdata[0]);
  g_assert_true(save_catalog(0));
  catalog_free();
  catalog_init("assets");
  g_assert_cmpuint(tracks->len, ==, 0);
  g_assert_null(current);
  catalog_free();
}
static void playback(void) {
  g_assert_true(audio_init(TRUE));
  double values[8] = {-1, 5, 2, 3, 1, 0, 0, 0};
  audio_eq(values, TRUE, .8);
  GstElement *eq = NULL;
  g_object_get(player, "audio-filter", &eq, NULL);
  GObject *band = gst_child_proxy_get_child_by_index(GST_CHILD_PROXY(eq), 1);
  double gain = 0;
  g_object_get(band, "gain", &gain, NULL);
  g_assert_cmpfloat(gain, ==, 5);
  audio_eq(values, FALSE, .8);
  g_object_get(band, "gain", &gain, NULL);
  g_assert_cmpfloat(gain, ==, 0);
  g_object_unref(band);
  gst_object_unref(eq);
  g_autofree char *path = g_canonicalize_filename("assets/0.mp3", NULL);
  g_autofree char *uri = g_filename_to_uri(path, NULL, NULL);
  g_object_set(player, "uri", uri, NULL);
  gst_element_set_state(player, GST_STATE_PAUSED);
  g_assert_cmpint(gst_element_get_state(player, NULL, NULL, 5 * GST_SECOND), ==,
                  GST_STATE_CHANGE_SUCCESS);
  gint64 d;
  g_assert_true(gst_element_query_duration(player, GST_FORMAT_TIME, &d));
  g_assert_cmpint(d, >, 15 * GST_SECOND);
  g_assert_true(gst_element_seek_simple(player, GST_FORMAT_TIME,
                                        GST_SEEK_FLAG_FLUSH, d - GST_SECOND));
  gst_element_set_state(player, GST_STATE_PLAYING);
  GstBus *bus = gst_element_get_bus(player);
  GstMessage *m = gst_bus_timed_pop_filtered(
      bus, 5 * GST_SECOND, GST_MESSAGE_EOS | GST_MESSAGE_ERROR);
  g_assert_nonnull(m);
  g_assert_cmpint(GST_MESSAGE_TYPE(m), ==, GST_MESSAGE_EOS);
  gst_message_unref(m);
  gst_object_unref(bus);
  audio_close();
}
int main(int argc, char **argv) {
  g_autofree char *dir = g_dir_make_tmp("onde-test-XXXXXX", NULL);
  g_assert_nonnull(dir);
  g_setenv("XDG_CONFIG_HOME", dir, TRUE);
  gst_init(&argc, &argv);
  g_test_init(&argc, &argv, NULL);
  g_test_add_func("/onde/catalog", catalog);
  g_test_add_func("/onde/playback", playback);
  int rc = g_test_run();
  g_autofree char *base = g_build_filename(dir, "onde-studio", NULL);
  g_autofree char *file = g_build_filename(base, "library.ini", NULL);
  g_remove(file);
  g_rmdir(base);
  g_rmdir(dir);
  return rc;
}
