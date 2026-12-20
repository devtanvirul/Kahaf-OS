#ifndef KAHAF_CREDENTIALS_H
#define KAHAF_CREDENTIALS_H
#include "../backend/admin.h"

/* Locks the private state directory until process exit. Returns directory fd. */
int state_lock(const char *path);
bool load_verifier(Verifier *v);
bool bootstrap(int parent);
bool provision(int dir, const char *action);
#endif
