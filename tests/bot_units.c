/* The words and numbers of the Telegram bot, and its reader for JSON. */
#include "bot/json.h"
#include "bot/page.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* In memory of the exact size, so that the sanitizer sees one byte too many. */
static const char *open_copy(const char *text)
{
    static char *copy;
    free(copy);
    assert((copy=malloc(strlen(text)+1)));
    strcpy(copy,text);
    return json_open(copy);
}

static void json(void)
{
    char out[64];
    int64_t n=0;
    const char *v=open_copy(" { \"a\" : [ 1 , {\"b\":-7} , \"x\" ] , \"id\":\"123\",\"t\":true , \"e\":{},\"n\":null }\n");
    assert(v && json_number(json_item(json_get(v,"a"),0),&n) && n==1);
    assert(json_number(json_get(json_item(json_get(v,"a"),1),"b"),&n) && n==-7);
    assert(json_text(json_item(json_get(v,"a"),2),out,sizeof out) && !strcmp(out,"x") && !json_item(json_get(v,"a"),3));
    assert(json_number(json_get(v,"id"),&n) && n==123 && json_true(json_get(v,"t")) && !json_true(json_get(v,"n")));
    assert(!json_get(v,"b") && !json_get(json_get(v,"e"),"a") && !json_get(NULL,"a") && !json_number(NULL,&n) && !json_text(json_get(v,"t"),out,sizeof out));
    v=open_copy("[\"\\u09b0\\u09b9\\u09bf\\u09ae \\ud83d\\ude00 \\\"q\\\" \\n\",\"\\u0000\",\"\\ud83d\",1.5,1e3,\"12a\",12345678901234567890]");
    assert(json_text(json_item(v,0),out,sizeof out) && !strcmp(out,"রহিম 😀 \"q\" \n"));
    assert(!json_text(json_item(v,0),out,12) && !*out);
    for (int i=1;i<3;i++) assert(!json_text(json_item(v,i),out,sizeof out));
    for (int i=3;i<7;i++) assert(!json_number(json_item(v,i),&n));
    static const char *const bad[]={"","{","[","\"","[1","[1,]","{\"a\"}","{\"a\":}","{\"a\":1,}","{a:1}","[1]x","01","-","1.","1e","\"\\x\"","\"\\u12g4\"",
        "\"\\u12\"","tru","[\"a\n\"]","{\"a\":1 \"b\":2}","[,]","\"\\","nul","{\"a\":1","[1 2]"};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) assert(!open_copy(bad[i]));
    /* Every cut of a good text is refused and never read beyond its end. */
    const char *good="{\"ok\":true,\"result\":[{\"update_id\":1,\"message\":{\"text\":\"\\u09b0\\\"x\",\"n\":-1.5e+3}}]}";
    for (size_t i=0;i<strlen(good);i++) {
        char cut[128];
        snprintf(cut,sizeof cut,"%.*s",(int)i,good);
        assert(!open_copy(cut));
    }
    assert(open_copy(good));
    char deep[2*JSON_DEPTH+8]="";
    for (int i=0;i<JSON_DEPTH;i++) strcat(deep,"[");
    for (int i=0;i<JSON_DEPTH;i++) strcat(deep,"]");
    assert(open_copy(deep));
    memset(deep,'[',sizeof deep-1);
    deep[sizeof deep-1]=0;
    assert(!open_copy(deep));
    size_t used=json_quote(out,0,sizeof out,"a\"\\\n\x01রহিম");
    assert(used==strlen(out) && json_text(open_copy(out),deep,sizeof deep) && !strcmp(deep,"a\"\\\n\x01রহিম"));
    for (size_t size=0;size<30;size++) {
        char *small=malloc(size+1);
        assert(small);
        used=json_quote(small,0,size,"\x01\x01\"abcdefgh");
        assert(!used || used<size);
        free(small);
    }
}

static void words(void)
{
    char out[40],mac[13];
    int64_t n=0;
    typed(out,sizeof out,"  KH-০১১ \n\t x  ");
    assert(!strcmp(out,"KH-011 x"));
    typed(out,sizeof out,"\xff\xe0\xa6 a\x01""b\xc2\xa0");
    assert(!strcmp(out,"a b"));
    typed(out,8,"রহিম");
    assert(!strcmp(out,"রহ"));
    assert(!strcmp(html("<b>&\xff\n"),"&lt;b&gt;&amp;??") && !strcmp(shown("a<b"),"a<b"));
    assert(!strcmp(taka(0),"৳0") && !strcmp(taka(999),"৳999") && !strcmp(taka(1000),"৳1,000") && !strcmp(taka(1234567),"৳1,234,567"));
    assert(!strcmp(khid(7),"KH-007") && !strcmp(khid(1234),"KH-1234") && !strcmp(date(20270105),"05/01/2027"));
    assert(!strcmp(bytes_text(0),"0.00 GB") && !strcmp(bytes_text(1),"less than 0.01 GB") && !strcmp(bytes_text(142600000000),"142.60 GB") &&
        !strcmp(bytes_text(1500000000000),"1.50 TB"));
    assert(read_whole("500",999,&n) && n==500 && read_whole("৳1,00,000",999999,&n) && n==100000 && read_whole("0",9,&n) && !n);
    static const char *const no[]={"","-5","5.5","1,0","05","৳","1000","5x","99999999999999999999","1,,000"};
    for (size_t i=0;i<sizeof no/sizeof *no;i++) assert(!read_whole(no[i],999,&n));
    assert(read_khid("KH-011",false)==11 && read_khid("kh 11",false)==11 && read_khid("#7",false)==7 && read_khid("11",true)==11 &&
        !read_khid("11",false) && !read_khid("KH-",false) && !read_khid("khan",false) && !read_khid("KH-0",false) && !read_khid("",true));
    assert(read_mac("a4:c3:f0:12:7a:10",mac) && !strcmp(mac,"A4C3F0127A10") && read_mac("A4-C3-F0-12-7A-10",mac) && !read_mac("a4:c3",mac) &&
        !read_mac("a4:c3:f0:12:7a:10:1",mac) && !read_mac("a4:c3:f0:12:7a:1g",mac));
    static const struct { const char *text; int today,day; } days[]={{"5/2/2027",20261229,20270205},{"05-02-27",20261229,20270205},{"2027-2-5",20261229,20270205},
        {"5/2",20261229,20270205},{"28/12",20261229,20261228},{"25/12",20270105,20261225},{"29/2",20271220,20280229},{"5.2.2027",20261229,20270205}};
    for (size_t i=0;i<sizeof days/sizeof *days;i++) {
        int d=0;
        assert(read_date(days[i].text,days[i].today,&d) && d==days[i].day);
    }
    static const char *const never[]={"","5","31/2/2027","29/2/2027","0/1","1/13","1/1/1999","1/1/2200","5/2/2027/1","5//2","x/2","5/2/","20270205"};
    for (size_t i=0;i<sizeof never/sizeof *never;i++) { int d; assert(!read_date(never[i],20261229,&d)); }
    int day=20000101;
    for (int i=0;i<73049;i++) {
        int next=day_shift(day,1);
        assert(day_between(day,next)==1 && day_shift(next,-1)==day && next>day && day_shift(20000101,i+1)==next);
        day=next;
    }
    assert(day==22000101 && month_shift(20270131,1,31)==20270228 && month_shift(20270228,1,31)==20270331 && month_shift(20261215,1,15)==20270115 &&
        month_shift(20260115,-1,15)==20251215 && month_shift(20270201,0,31)==20270228);
    assert(letters("রহিম a")==6);
}

static void page(void)
{
    page_new();
    say("a%s",html("<\"x\">"));
    line("Fee","%s",taka(5));
    key(PLAIN,"One \"1\"","c:%d",1);
    key(BAD,"Two","c:2");
    row();
    row();
    key(MAIN,"Three","h");
    char all[2000];
    snprintf(all,sizeof all,"{%s}",page_json());
    const char *v=open_copy(all),*rows=json_get(json_get(v,"reply_markup"),"inline_keyboard");
    char out[64];
    assert(v && json_item(rows,1) && !json_item(rows,2) && json_item(json_item(rows,0),1) && !json_item(json_item(rows,0),2));
    assert(json_text(json_get(v,"text"),out,sizeof out) && !strcmp(out,"a&lt;\"x\"&gt;Fee: <b>৳5</b>"));
    assert(json_text(json_get(json_item(json_item(rows,0),1),"style"),out,sizeof out) && !strcmp(out,"danger"));
    page_new();
    say("x");
    snprintf(all,sizeof all,"{%s}",page_json());
    assert(open_copy(all));
    /* Too much of anything gives no page at all, never a cut one. */
    page_new();
    for (int i=0;i<2000;i++) say("0123456789");
    assert(!page_json());
    page_new();
    for (int i=0;i<2000;i++) key(PLAIN,"button","c:%d",i);
    assert(!page_json());
    page_new();
    key(PLAIN,"long","%065d",1);
    assert(!page_json());
}

int main(void)
{
    json();
    words();
    page();
    puts("PASS bot: JSON, typed values, dates and pages");
}
