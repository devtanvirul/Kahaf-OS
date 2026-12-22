#ifndef KAHAF_MODE_SERVICE_H
#define KAHAF_MODE_SERVICE_H
#include "mode_control.h"

/* Caller supplies a trusted driver and an already guarded customer path.
 * This function never provisions a missing database or verifier. */
bool mode_serve(const char *state,const char *runtime,const ModeDriver *driver);
#endif
