/* The customer pages of this version with made-up data, one file for each state.
 * For pictures and the standalone demo. Never on the router. With "words" as a
 * second word it writes what the panel reads for its page of texts. */
#include "../policy/samples.h"
#include <assert.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

int main(int count,char **args)
{
    assert(count>=2 && !chdir(args[1]));
    static const struct { const char *name; enum Sample page; } pages[]={{"grace",S_GRACE},{"soon",S_SOON},{"expired",S_ENDED},{"form",S_FORM},{"wait",S_WAIT},
        {"missed",S_MISSED},{"paid",S_PAID},{"on",S_ON},{"last",S_LAST},{"blocked",S_BLOCKED},{"new",S_NEW},{"guest",S_GUEST},{"done",S_DONE},{"note",S_NOTE_BUSY}};
    static PayQr q;
    static Words marks;
    PortalPrefs p={"নীলাকাশ নেটওয়ার্ক","01700000000","","বিল পরিশোধের সময় হয়েছে","প্রিয় {name}, সংযোগ চালু রাখতে আগামী {left} দিনের মধ্যে {bill} পরিশোধ করুন।",
        "ইন্টারনেটের মেয়াদ শেষ","ইন্টারনেট চালু করতে অনুগ্রহ করে বকেয়া বিল পরিশোধ করুন।",true,"আপনার ইন্টারনেট এখনও সচল হয়নি",
        "ইন্টারনেট চালু করতে এই MAC ঠিকানাটি অ্যাডমিনকে দিন।",10,NULL,NULL};
    time_t now=time(NULL),day=now+21600;
    struct tm *d=gmtime(&day);
    int today=(d->tm_year+1900)*10000+(d->tm_mon+1)*100+d->tm_mday;
    sample_qr(&q);
    p.qr=&q;
    bool texts=count>2 && !strcmp(args[2],"words");
    if (texts) sample_marks(&p,&marks);
    for (size_t i=0;i<(texts ? (size_t)S_COUNT : sizeof pages/sizeof *pages);i++) {
        char name[40];
        if (texts) snprintf(name,sizeof name,"sample-%zu.html",i);
        else snprintf(name,sizeof name,"%s.html",pages[i].name);
        FILE *f=fopen(name,"w");
        assert(f && !portal_sample(f,texts ? (enum Sample)i : pages[i].page,&p,today,now,false) && !fclose(f));
    }
    if (!texts) return 0;
    /* number, group, sample, can be hidden, letters, label and standard text */
    FILE *f=fopen("words.tsv","w");
    assert(f);
#define WORD(name,letters,hides,group,sample,label,text) fprintf(f,"%d\t%d\t%d\t%d\t%d\t%s\t%s\n",W_##name,group,sample,hides,letters,label,text);
    WORDS(WORD)
#undef WORD
    return fclose(f);
}
