/* A stand-in for libhardware.so, inside the APK: apps may not open the system's. Turnip only asks it for gralloc;
   without an answer it reads the buffers of Qualcomm phones itself (Mesa's u_gralloc_fallback.c). */
#include <errno.h>
int hw_get_module(const char* id, const void** module) {
  (void)id;
  *module = 0;
  return -ENOENT;
}
