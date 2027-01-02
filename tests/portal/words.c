/* The words of the owner on the customer pages: the file, every word on the
 * page that stands beside it in the panel, the WhatsApp button and the ring. */
#undef NDEBUG
#define _POSIX_C_SOURCE 200809L
#include "samples.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* host/preview.js and host/words.js name these pages and words by number. */
_Static_assert(S_SOON==0 && S_ENDED==2 && S_WAIT==7 && S_ON==11 && S_NEW==15 && S_BLOCKED==19 && S_COUNT==31,"pages of the panel");
_Static_assert(W_MOBILE==35 && W_BTN_WHATSAPP==99 && W_WHATSAPP_TO==113 && W_WHATSAPP_ON==114 && W_TELL_WAY==115 && W_COUNT==120,"words are stored by number");

static const struct { const char *name; int letters; bool hides; enum Sample sample; enum WordGroup group; } list[]={{"",0,false,0,0},
#define WORD(name,letters,hides,group,sample,label,text) {#name,letters,hides,sample,group},
    WORDS(WORD)
#undef WORD
};
static PayQr qr;
static PortalPrefs prefs={"নীলাকাশ","01700000000","{bill}","ক","খ","গ","ঘ",true,"নতুন","খ",10,NULL,NULL};
enum { TODAY=20261229 };

static char *page(enum Sample sample,const PortalPrefs *p)
{
    char *text;
    size_t size;
    FILE *f=open_memstream(&text,&size);
    assert(f && !portal_sample(f,sample,p,TODAY,1798460040,false) && !fclose(f));
    assert(!strstr(text,"<script") && strstr(text,"devtanvirul.com</a></footer>") && size<65536);
    return text;
}

static size_t record(unsigned char *to,int word,const char *text)
{
    size_t n=strlen(text);
    to[0]=(unsigned char)word; to[1]=(unsigned char)(n>>8); to[2]=(unsigned char)n;
    memcpy(to+3,text,n);
    return n+3;
}
static bool one(int word,const char *text,Words *out)
{
    unsigned char data[2048];
    return words_decode(data,record(data,word,text),out);
}

static void file(void)
{
    static Words w;
    unsigned char data[WORDS_MAX+1]={0};
    struct stat st;
    assert(words_read(&w) && !w.own[W_ON] && !strcmp(w.text[W_ON],"ইন্টারনেট চালু আছে"));
    size_t n=record(data,W_CHIP_ON,"চালু");
    n+=record(data+n,W_ON_TEXT,"");
    n+=record(data+n,W_BTN_WHATSAPP,"<b>&\"'");
    n+=record(data+n,250,"a later package");
    assert(!words_save(data,n) && words_read(&w) && w.own[W_CHIP_ON] && !strcmp(w.text[W_CHIP_ON],"চালু") &&
           w.own[W_ON_TEXT] && !*w.text[W_ON_TEXT] && !w.own[W_ON]);
    assert(!stat("words",&st) && (st.st_mode&0777)==0600);
    /* Nothing of a file that cannot be used counts, and it can be replaced. */
    assert(!chmod("words",0644) && !words_read(&w) && !w.own[W_CHIP_ON] && !strcmp(w.text[W_CHIP_ON],"সক্রিয়"));
    assert(!words_save(data,0) && words_read(&w) && !w.own[W_CHIP_ON]);
    FILE *f=fopen("words","w");
    assert(f && fputs("KPW2",f)>=0 && !fclose(f) && !words_read(&w) && !w.own[W_CHIP_ON] && !unlink("words"));

    static const struct { int word; const char *text; bool good; } cases[]={{W_ON,"",false},{W_ON,"  ",false},{W_ON,"a\nb",false},{W_ON,"a\x1f",false},{W_ON,"\xff",false},
        {W_LEFT_DAYS,"1234567890123456",true},{W_LEFT_DAYS,"12345678901234567",false},{W_LEFT_DAYS,"দদদদদদদদদদদদদদদদ",true},{0,"x",false},
        {W_WHATSAPP_TO,"",true},{W_WHATSAPP_TO,"01700000000",true},{W_WHATSAPP_TO,"+8801700000000",true},{W_WHATSAPP_TO,"0170000",false},{W_WHATSAPP_TO,"01700 000000",false},
        {W_WHATSAPP_TO,"https://wa.me/8801700000000?text=Hi%20there",true},{W_WHATSAPP_TO,"https://chat.whatsapp.com/AbC",true},{W_WHATSAPP_TO,"http://wa.me/1",false},
        {W_WHATSAPP_TO,"javascript:alert(1)",false},{W_WHATSAPP_TO,"https://",false},{W_WHATSAPP_TO,"https:///x",false},{W_WHATSAPP_TO,"https://x.y/\"onclick",false},
        {W_WHATSAPP_TO,"https://x.y/<b>",false},{W_WHATSAPP_TO,"https://x.y/ a",false},{W_WHATSAPP_ON,"gdosnb",true},{W_WHATSAPP_ON,"",true},{W_WHATSAPP_ON,"do",true},
        {W_WHATSAPP_ON,"od",false},{W_WHATSAPP_ON,"dd",false},{W_WHATSAPP_ON,"x",false}};
    for (size_t i=0;i<sizeof cases/sizeof *cases;i++)
        if (one(cases[i].word,cases[i].text,&w)!=cases[i].good) { fprintf(stderr,"%s: %s\n",list[cases[i].word].name,cases[i].text); abort(); }
    /* Wrong order, twice the same, cut off, a zero inside, too much. */
    n=record(data,W_CHIP_ON,"a"); n+=record(data+n,W_CHIP_ON,"b");
    assert(!words_decode(data,n,&w) && !w.own[W_CHIP_ON]);
    n=record(data,W_ON,"a"); n+=record(data+n,W_CHIP_ON,"b");
    assert(!words_decode(data,n,&w) && !w.own[W_ON]);
    n=record(data,W_ON,"abc");
    for (size_t cut=1;cut<n;cut++) assert(!words_decode(data,cut,&w));
    data[4]=0;
    assert(!words_decode(data,n,&w) && words_save(data,n)==BAD_INPUT && access("words",F_OK) && !words_decode(data,sizeof data,&w));
    puts("PASS words file: kept, private, later numbers, broken and refused data");
}

/* Each word shows on the page that the panel puts beside its field. */
static void everywhere(void)
{
    static Words marks,own;
    PortalPrefs sample=prefs;
    sample.qr=&qr;
    sample_marks(&sample,&marks);
    int shown=0;
    for (int i=1;i<W_WHATSAPP_TO;i++) {
        /* Kept for its number alone. */
        if (list[i].group==G_GONE) continue;
        PortalPrefs p=prefs;
        p.qr=&qr;
        char text[40];
        snprintf(text,sizeof text,"<%d&",i);
        assert(one(i,text,&own));
        p.words=&own;
        char *drawn=page(list[i].sample,&p),*marked=page(list[i].sample,&sample);
        snprintf(text,sizeof text,"&lt;%d&amp;",i);
        if (!strstr(drawn,text) || !strstr(marked,marks.text[i])) { fprintf(stderr,"%s is not on page %d\n",list[i].name,list[i].sample); abort(); }
        snprintf(text,sizeof text,"<%d&",i);
        assert(!strstr(drawn,text));
        free(drawn);
        if (list[i].hides) {
            assert(one(i,"",&own));
            drawn=page(list[i].sample,&p);
            assert(!strstr(drawn,"<p></p>") && !strstr(drawn,"<span></span></li>") && !strstr(drawn,"<b></b>"));
            const char *body=strstr(drawn,"</header>");
            assert(body && !strstr(body,word_standard((enum Word)i)));
            free(drawn);
        }
        free(marked);
        shown++;
    }
    /* No fixed text is left: without the marks a sample has letters only in its data. */
    static const char *const data[]={"রহিম উদ্দিন"};
    for (int s=0;s<S_COUNT;s++) {
        char *text=page((enum Sample)s,&sample),*at=strstr(text,"<main");
        for (size_t i=0;i<sizeof data/sizeof *data;i++) for (char *hit;(hit=strstr(at,data[i]));) memset(hit,' ',strlen(data[i]));
        char *label=strstr(at,"aria-label='বাংলা QR'");
        if (label) memset(label,' ',strlen("aria-label='বাংলা QR'"));
        if ((label=strstr(at,"aria-label=\""))) for (label+=12;*label!='"';label++) *label=' ';
        for (unsigned char *c=(unsigned char *)at;*c;c++) if (c[0]==0xe0 && (c[1]==0xa6 || c[1]==0xa7)) {
            unsigned letter=(unsigned)(c[1]&63)<<6|(c[2]&63);
            if ((letter<0x9e6 || letter>0x9ef) && letter!=0x9f3) { fprintf(stderr,"page %d keeps a fixed text: %.60s\n",s,(char *)c); abort(); }
            c+=2;
        }
        free(text);
    }
    printf("PASS %d words, each one on its page, as text only, and none is fixed\n",shown);
}

static void contains(enum Sample s,const PortalPrefs *p,const char *want,bool yes)
{
    char *text=page(s,p);
    if (!strstr(text,want)==yes) { fprintf(stderr,"page %d, %s\n",s,want); abort(); }
    free(text);
}
static void whatsapp(void)
{
    static Words w;
    PortalPrefs p=prefs;
    p.qr=&qr;
    p.words=&w;
    unsigned char data[1024];
    static const struct { const char *to,*off,*on; } links[]={
        {"01812345678","\"whatsapp://send?phone=8801812345678\"","\"https://wa.me/8801812345678\""},
        {"+8801812345678","\"whatsapp://send?phone=8801812345678\"","\"https://wa.me/8801812345678\""},
        {"https://wa.me/8801812345678","\"whatsapp://send?phone=8801812345678\"","\"https://wa.me/8801812345678\""},
        {"https://wa.me/8801812345678?text=A&b=1","\"whatsapp://send?phone=8801812345678&amp;text=A&amp;b=1\"","\"https://wa.me/8801812345678?text=A&amp;b=1\""},
        {"https://chat.whatsapp.com/AbC","\"https://chat.whatsapp.com/AbC\"","\"https://chat.whatsapp.com/AbC\""},
        {"https://wa.me/message/XYZ","\"https://wa.me/message/XYZ\"","\"https://wa.me/message/XYZ\""}};
    for (size_t i=0;i<sizeof links/sizeof *links;i++) {
        size_t n=record(data,W_WHATSAPP_TO,links[i].to);
        n+=record(data+n,W_WHATSAPP_ON,WHATSAPP_PAGES);
        assert(words_decode(data,n,&w));
        static const enum Sample off[]={S_GRACE,S_ENDED,S_WAIT,S_MISSED,S_NEW,S_BLOCKED},on[]={S_ON,S_PAID};
        for (size_t k=0;k<sizeof off/sizeof *off;k++) contains(off[k],&p,links[i].off,true);
        for (size_t k=0;k<sizeof on/sizeof *on;k++) contains(on[k],&p,links[i].on,true);
    }
    /* Only on the chosen pages, and nowhere without one. */
    assert(one(W_WHATSAPP_ON,"o",&w));
    contains(S_ON,&p,"https://wa.me/8801700000000",true);
    contains(S_ENDED,&p,"whatsapp://",false);
    assert(one(W_WHATSAPP_ON,"",&w));
    contains(S_ENDED,&p,"whatsapp://",false);
    /* No choice: beside the apps that stay open, as before. */
    assert(words_decode(data,0,&w));
    contains(S_ENDED,&p,"\"whatsapp://send?phone=8801700000000\"",true);
    contains(S_ON,&p,"wa.me",false);
    contains(S_NEW,&p,"whatsapp://",false);
    /* No number anywhere: no button. */
    p.support="";
    assert(one(W_WHATSAPP_ON,WHATSAPP_PAGES,&w));
    contains(S_NEW,&p,"whatsapp",false);
    puts("PASS WhatsApp button: number, message link, group link, chosen pages and none");
}

static void ring(void)
{
    static const struct { int left; const char *look,*part; } days[]={{30,"<div class=trip>","'100.1 100'"},{16,"<div class=trip>","'53.1 100'"},{4,"<div class=trip>","'13.1 100'"},
        {3,"<div class=\"trip soon\">","'10.1 100'"},{1,"<div class=\"trip soon\">","'3.1 100'"},{0,"<div class=\"trip last\">","'0.1 100'"}};
    Notice n={.access=ALLOW,.fee=500,.end=20270115,.name="রিমা"};
    for (size_t i=0;i<sizeof days/sizeof *days;i++) {
        char *text;
        size_t size;
        FILE *f=open_memstream(&text,&size);
        n.left=days[i].left;
        assert(f && !portal_render_on(f,&n,&prefs,false) && !fclose(f));
        assert(strstr(text,days[i].look) && strstr(text,days[i].part) && !strstr(text,"আজই শেষ দিন")==(days[i].left>0));
        assert(strstr(text,"--part:#1fa971") && strstr(text,".soon{--part:#f5a524") && strstr(text,".last{--part:#e5405b"));
        free(text);
    }
    puts("PASS days left: green, orange in the last three days, red on the last one");
}

int main(int count,char **args)
{
    assert(count==2 && !chdir(args[1]));
    sample_qr(&qr);
    file();
    everywhere();
    whatsapp();
    ring();
    return 0;
}
