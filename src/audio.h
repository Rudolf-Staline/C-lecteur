#pragma once
#include <gst/gst.h>
extern GstElement *player;
extern const int hz[8];
gboolean audio_init(gboolean silent);
void audio_eq(const double *values, gboolean enabled, double volume);
void audio_close(void);
