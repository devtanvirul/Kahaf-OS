/* Test the lab codec without a socket, listener or worker. */
#define PANEL_LIBRARY
#define PANEL_REPORT_LAB
#include "../../native/panel/adapter.c"
#include <assert.h>

static void check(uint8_t *frame,int ok)
{
    char *text=NULL;
    size_t size=0;
    FILE *out=open_memstream(&text,&size);
    assert(out && !usage_reply(out,frame) && !fclose(out));
    assert(size && strstr(text,"Cache-Control: no-store"));
    if (ok) {
        assert(strstr(text,"HTTP/1.1 200 ") && strstr(text,"\"total\":\"18446744073709551615\""));
    } else {
        assert(strstr(text,"HTTP/1.1 503 ") && strstr(text,"\r\n\r\n{}"));
        assert(!strstr(text,"summary"));
    }
    free(text);
}

static void check_entry(uint8_t *packet,uint8_t *data,int ok)
{
    char *text=NULL;
    size_t size=0;
    FILE *out=open_memstream(&text,&size);
    assert(out && !billing_reply(out,packet,data) && !fclose(out));
    assert(size && strstr(text,"Cache-Control: no-store"));
    if (ok) assert(strstr(text,"HTTP/1.1 200 ") &&
                   strstr(text,"\"amount\":\"9007199254740993\""));
    else assert(strstr(text,"HTTP/1.1 503 ") && !strstr(text,"amount"));
    free(text);
}

int main(void)
{
    uint8_t quote[258]={1,8};
    char valid[]="1,2,months,paid";
    assert(quote_request(valid,quote)==84 && quote[82]==1 && quote[83]==1);
    const char *invalid_quotes[]={"", "1", "1,2", "1,2,months", "1,2,months,paid,",
                                  "0,2,amount,auto", "1,0,months,paid", "1,1,x,auto"};
    for (size_t i=0;i<sizeof invalid_quotes/sizeof *invalid_quotes;i++) {
        char input[64];
        strcpy(input,invalid_quotes[i]);
        assert(!quote_request(input,quote));
    }
    uint8_t packet[258]={1,7};
    uint8_t entry[80]={0};
    packet[73]=1;
    packet[81]=2;
    entry[7]=entry[15]=entry[23]=1;
    assert(field("20261231",entry+24,0) && field("20270131",entry+64,0));
    assert(field("9007199254740993",entry+32,0));
    check_entry(packet,entry,1);
    const int bad[]={7,15,23,47,79};
    for (size_t i=0;i<sizeof bad/sizeof *bad;i++) {
        uint8_t old=entry[bad[i]];
        entry[bad[i]]=121;
        check_entry(packet,entry,0);
        entry[bad[i]]=old;
    }
    packet[1]=5;
    char body[]="chart,1,9007199254740993,3,30000,0123456789abcdef0123456789abcdef";
    assert(usage_request(body,packet)==101 && packet[1]==6);
    assert(value(packet+74)==UINT64_C(9007199254740993));
    assert(packet[82]==3 && small(packet+83,2)==30000 && packet[100]==239);
    uint8_t frame[191]={0};
    frame[22]=frame[26]=1;
    memset(frame+32,255,8);
    memset(frame+48,255,8);
    check(frame,1);
    /* An overflowing sum must fail even if the wrapped total matches. */
    frame[47]=1;
    memset(frame+48,0,8);
    check(frame,0);
    frame[47]=0;
    check(frame,0);
    memset(frame+48,255,8);
    const int invalid[]={2,3,19,29,31,190};
    for (size_t i=0;i<sizeof invalid/sizeof *invalid;i++) {
        int at=invalid[i];
        frame[at]=at==31 ? 32 : 1;
        check(frame,0);
        frame[at]=0;
    }
    frame[1]=1;
    check(frame,0);
    frame[63]=1;
    memcpy(frame+64,frame+19,37);
    check(frame,1);
    frame[56]=128;
    check(frame,0);
    puts("PASS native report codec, exact unsigned counters and malformed replies");
}
