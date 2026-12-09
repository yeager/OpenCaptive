#ifndef CAPTIVE_DATA_PATH_H
#define CAPTIVE_DATA_PATH_H

#include <stdbool.h>
#include <stddef.h>

/* Resolve either a direct DOS game directory or OpenCaptive's known
 * .opencaptive/captivedebug/captive layout. Does not search arbitrary child
 * directories, where saved work copies may exist. */
bool captive_data_path_resolve(const char *data_path, char *out,
                               size_t out_size);

#endif
