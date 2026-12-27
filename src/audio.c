#include "audio.h"
#include <math.h>
GstElement *player;
static GstElement *eq;
const int hz[] = {31, 62, 125, 250, 500, 1000, 2000, 4000};
gboolean audio_init(gboolean silent) {
  player = gst_element_factory_make("playbin", NULL);
  eq = gst_element_factory_make("equalizer-nbands", NULL);
  if (!player || !eq)
    return FALSE;
  g_object_set(eq, "num-bands", 8u, NULL);
  for (int i = 0; i < 8; i++) {
    GObject *b = gst_child_proxy_get_child_by_index(GST_CHILD_PROXY(eq), i);
    g_object_set(b, "freq", (double)hz[i], "bandwidth", hz[i] * 0.71, NULL);
    g_object_unref(b);
  }
  guint flags;
  g_object_get(player, "flags", &flags, NULL);
  // Keep audio and software volume. Disable video, text and visualisations.
  g_object_set(player, "flags", (flags | 2u) & ~13u, "audio-filter", eq, NULL);
  if (silent) {
    GstElement *sink = gst_element_factory_make("fakesink", NULL);
    g_object_set(sink, "sync", TRUE, NULL);
    g_object_set(player, "audio-sink", sink, NULL);
  }
  return TRUE;
}
void audio_eq(const double *values, gboolean enabled, double volume) {
  double peak = 0;
  for (int i = 0; i < 8; i++) {
    GObject *b = gst_child_proxy_get_child_by_index(GST_CHILD_PROXY(eq), i);
    double gain = enabled ? values[i] : 0;
    peak = MAX(peak, gain);
    g_object_set(b, "gain", gain, NULL);
    g_object_unref(b);
  }
  g_object_set(player, "volume", volume * pow(10, -peak / 20), NULL);
}
void audio_close(void) {
  gst_element_set_state(player, GST_STATE_NULL);
  gst_object_unref(player);
}
