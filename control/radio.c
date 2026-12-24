#define _GNU_SOURCE
/* Channel, width, power and country of the radios. All networks of a radio
 * move with it. guard.c keeps the way back.
 *
 * Bangladesh allows only the upper channels of 5 GHz (5735 to 5835 MHz), and
 * some phones there do not show a network on 36 to 48 at all. Without a
 * country, on the other hand, OpenWrt starts an access point on 36 to 48 only. So
 * the country and the channel are changed together. */
#include "radio.h"
#include "control.h"
#include "guard.h"
#include "lookup.h"
#include "tool.h"
#include "wifi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char *radio,*country; char channel[8],mode[8],power[8]; } Wanted;
static const struct { const char *prefix; unsigned char standard; } modes[]={{"HT",4},{"VHT",5},{"HE",6},{"EHT",7}};

/* All options of one radio at once. */
static void read_radio(const char *radio,char text[2048])
{
    char key[96];
    snprintf(key,sizeof key,"wireless.%s",radio);
    char *const args[]={UCI,"-q","-X","show",key,NULL};
    if (!run(args,NULL,text,2048)) text[0]=0;
}

/* Empty when it is missing. */
static void read_option(const char *text,const char *radio,const char *name,char out[64])
{
    option(text,"wireless",radio,name,out,64);
}

/* A decimal number from 1 to limit, or RADIO_SAME for anything else. */
static unsigned char number(const char *text,int limit)
{
    size_t n=strlen(text);
    int value=n && n<4 && strspn(text,"0123456789")==n ? atoi(text) : 0;
    return value>0 && value<=limit ? (unsigned char)value : RADIO_SAME;
}

static int band(const char *text,const char *radio)
{
    char value[64];
    read_option(text,radio,"band",value);
    return !strcmp(value,"2g") ? 2 : !strcmp(value,"5g") ? 5 : !strcmp(value,"6g") ? 6 : 0;
}

/* Channels that need no radar check. What Bangladesh and a router without a
 * country allow is known here. Another country can still forbid some. */
static bool allowed(int band,const unsigned char *want,const char *country,const char *present)
{
    unsigned char c=want[0],standard=want[1],width=want[2],power=want[3];
    if (band!=2 && band!=5) return false;
    bool two=band==2;
    if (c && c!=RADIO_SAME && !(two ? c<=11 : (c>=36 && c<=48 && !(c%4)) || (c>=149 && c<=161 && c%4==1))) return false;
    if (power>30 && power!=RADIO_SAME) return false;
    bool set=want[4] || want[5],bangladesh=set || !strcmp(country,"BD"),none=!country[0] || !strcmp(country,"00");
    if (set && (two || memcmp(want+4,"BD",2))) return false;
    int next=c==RADIO_SAME ? atoi(present) : c;
    if (!two && next && (set || c!=RADIO_SAME) && ((bangladesh && next<149) || (!bangladesh && none && next>48))) return false;
    if (standard==RADIO_SAME || width==RADIO_SAME) return standard==width;
    return (standard==6 || standard==(two ? 4 : 5)) && (width==20 || width==40 || (width==80 && !two));
}

static bool applied(const void *wanted)
{
    const Wanted *want=wanted;
    char text[2048],channel[64],mode[64],power[64],country[64];
    read_radio(want->radio,text);
    read_option(text,want->radio,"channel",channel);
    read_option(text,want->radio,"htmode",mode);
    read_option(text,want->radio,"txpower",power);
    read_option(text,want->radio,"country",country);
    return !strcmp(country,want->country) && !strcmp(channel,want->channel) && !strcmp(mode,want->mode) && !strcmp(power,want->power);
}

static enum WifiResult change(const unsigned char *in)
{
    char radio[ZONES][64],value[64],country[64],script[2048],text[2048];
    unsigned char now[8];
    int count=wifi_radios(radio,NULL),i=in[1],n=0;
    const unsigned char *to=in+10;
    if (i>=count) return WIFI_STALE;
    read_radio(radio[i],text);
    read_option(text,radio[i],"country",country);
    read_option(text,radio[i],"channel",value);
    if (!allowed(band(text,radio[i]),to,country,value)) return WIFI_REFUSED;
    read_option(text,radio[i],"htmode",value);
    if (to[4] && to[1]==RADIO_SAME && strstr(value,"160")) return WIFI_REFUSED; /* Wider than the allowed part. */
    if (guard_busy(GUARD_WIRELESS)) return WIFI_WAITING;
    if (!guard_revision(GUARD_WIRELESS,now) || memcmp(now,in+2,8)) return WIFI_STALE;
    Wanted want={.radio=radio[i],.country=country};
    const char *const names[]={"channel","htmode","txpower"};
    char *const values[]={want.channel,want.mode,want.power};
    const bool keep[]={to[0]==RADIO_SAME,to[1]==RADIO_SAME,to[3]==RADIO_SAME};
    if (to[0]) snprintf(want.channel,sizeof want.channel,"%u",to[0]);
    else strcpy(want.channel,"auto");
    for (size_t m=0;m<sizeof modes/sizeof *modes;m++)
        if (modes[m].standard==to[1]) snprintf(want.mode,sizeof want.mode,"%s%u",modes[m].prefix,to[2]);
    if (to[3]) snprintf(want.power,sizeof want.power,"%u",to[3]);
    for (int o=0;o<3;o++) {
        read_option(text,radio[i],names[o],value);
        if (keep[o]) {
            /* What cannot be shown here stays. Too long to compare is too odd to touch. */
            if (strlen(value)>=sizeof want.mode) return WIFI_REFUSED;
            strcpy(values[o],value);
        } else if (values[o][0])
            n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.%s='%s'\n",radio[i],names[o],values[o]);
        else if (value[0])
            n+=snprintf(script+n,sizeof script-(size_t)n,"delete wireless.%s.%s\n",radio[i],names[o]);
    }
    if (to[4]) {
        /* The country counts for the whole router. */
        strcpy(country,"BD");
        for (int r=0;r<count;r++) n+=snprintf(script+n,sizeof script-(size_t)n,"set wireless.%s.country='BD'\n",radio[r]);
    }
    snprintf(script+n,sizeof script-(size_t)n,"commit wireless\n");
    return guard_change(GUARD_WIRELESS,script,applied,&want) ? WIFI_OK : WIFI_FAILED;
}

void radio_request(const unsigned char *in,unsigned char *out)
{
    char radio[ZONES][64],value[64],text[2048];
    bool shared[ZONES];
    enum WifiResult result=WIFI_OK;
    int left;
    if (in[0]==RADIO_SET) {
        result=change(in);
        fprintf(stderr,"kahaf-control: radio change: result %d\n",result);
    }
    int count=wifi_radios(radio,shared),i=in[1];
    out[1]=(unsigned char)result;
    out[2]=(unsigned char)count;
    out[3]=in[1];
    if (guard_pending(&left)==GUARD_WIRELESS) out[4]=(unsigned char)left;
    if (!guard_revision(GUARD_WIRELESS,out+5) && result==WIFI_OK) out[1]=WIFI_FAILED;
    if (i>=count) return;
    read_radio(radio[i],text);
    out[13]=(unsigned char)band(text,radio[i]);
    read_option(text,radio[i],"channel",value);
    out[14]=!value[0] || !strcmp(value,"auto") || !strcmp(value,"0") ? 0 : number(value,233);
    read_option(text,radio[i],"htmode",value);
    out[15]=out[16]=RADIO_SAME;
    for (size_t m=0;m<sizeof modes/sizeof *modes;m++) {
        size_t n=strlen(modes[m].prefix);
        if (strncmp(value,modes[m].prefix,n) || number(value+n,160)==RADIO_SAME) continue;
        out[15]=modes[m].standard;
        out[16]=number(value+n,160);
    }
    read_option(text,radio[i],"txpower",value);
    out[17]=value[0] ? number(value,30) : 0;
    read_option(text,radio[i],"disabled",value);
    out[18]=(unsigned char)((!strcmp(value,"1") ? RADIO_OFF : 0)|(shared[i] ? RADIO_SHARED : 0));
    read_option(text,radio[i],"country",value);
    if (strlen(value)==2 && word(value)) memcpy(out+19,value,2);
}
