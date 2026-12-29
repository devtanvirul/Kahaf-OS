/* One rendered page per line on standard input: ACCESS END DUE DAYS LEFT and the
 * stored settings in hex. Prints the title and the message that customers see. */
#include "../policy/portal_settings.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    int access;
    char hex[2*PORTAL_MAX+2],raw[PORTAL_MAX+1],scratch[PORTAL_MAX+1];
    Notice n={.name="রহিম <উদ্দিন>",.fee=500,.bill=500};
    while (scanf("%d %d %d %d %d %10301s",&access,&n.end,&n.due,&n.days,&n.left,hex)==6) {
        size_t size=strlen(hex)/2;
        assert(size<=PORTAL_MAX);
        for (size_t i=0;i<size;i++) {
            char pair[]={hex[2*i],hex[2*i+1],0};
            raw[i]=(char)strtol(pair,NULL,16);
        }
        raw[size]=0;
        n.access=access ? ALLOW_GRACE : NOTICE_ONLY;
        PortalPrefs p;
        char *body=NULL;
        assert(portal_decode(raw,scratch,&p));
        FILE *f=open_memstream(&body,&size);
        assert(f && !portal_render(f,&n,&p) && !fclose(f));
        char *from=strstr(body,"<h1>"),*to=from ? strstr(from,"</p>") : NULL;
        assert(to && strstr(to,"<section>"));
        printf("%d %.*s\n",p.seconds,(int)(to-from),from);
        free(body);
    }
    return 0;
}
