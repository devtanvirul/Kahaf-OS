#ifndef KAHAF_CREDENTIALS_H
#define KAHAF_CREDENTIALS_H
#include "../backend/admin.h"

/* Locks the private state directory until process exit. Returns directory fd. */
int state_lock(const char *path);
bool load_verifier(Verifier *v);
bool bootstrap(int parent);
/* authority: the folder of the owner's own authority, or NULL. */
bool tls_identity(int parent,const char *ip,bool rotate,const char *authority);
bool tls_authority(int parent,const char *const ips[],int count,bool rotate);
bool tls_authority_end(int parent);
bool provision(int dir, const char *action);
#endif
