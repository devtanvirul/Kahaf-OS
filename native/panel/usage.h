/* Lab-only codec for the private report worker. Included by adapter.c. */
static size_t usage_request(char *body,uint8_t *packet)
{
    char *parts[6];
    for (size_t i=0;i<6;i++) {
        parts[i]=strsep(&body,",");
        if (!parts[i]) return 0;
    }
    uint64_t period,back;
    if (body || !field(parts[1],packet+66,0) || !field(parts[2],packet+74,0) ||
        !number(parts[3],&period) || period>3 || !number(parts[4],&back) || back>30000)
        return 0;
    if (!strcmp(parts[0],"devices") && value(packet+66) && !value(packet+74)) packet[1]=5;
    else if (!strcmp(parts[0],"chart") && (value(packet+66) || !value(packet+74))) packet[1]=6;
    else return 0;
    packet[82]=(uint8_t)period;
    packet[83]=(uint8_t)(back>>8);
    packet[84]=(uint8_t)back;
    if (!*parts[5]) return 85;
    return unhex(parts[5],packet+85,16) ? 101 : 0;
}

static unsigned small(const uint8_t *p,int bytes)
{
    unsigned n=0;
    while (bytes--) n=(n<<8)|*p++;
    return n;
}

static int valid_bucket(const uint8_t *p)
{
    uint64_t up=value(p+13),down=value(p+21);
    return small(p,4) && small(p,4)<=small(p+4,4) &&
        small(p+10,2)<=small(p+8,2) && small(p+8,2)<=366 &&
        p[12]<=31 && up<=UINT64_MAX-down && value(p+29)==up+down;
}

static void write_bucket(FILE *out,const uint8_t *p)
{
    fprintf(out,"{\"first\":%u,\"last\":%u,\"elapsed\":%u,\"recorded\":%u,\"flags\":%u,"
            "\"up\":\"%" PRIu64 "\",\"down\":\"%" PRIu64 "\",\"total\":\"%" PRIu64 "\"}",
            small(p,4),small(p+4,4),small(p+8,2),small(p+10,2),(unsigned)p[12],
            value(p+13),value(p+21),value(p+29));
}

/* The entire frame, before anything of it goes out. */
static int usage_valid(const uint8_t *p)
{
    unsigned count=p[1],more=p[2];
    if (count>3 || more>1 || (more && count!=3) || !valid_bucket(p+19)) return 0;
    if (!more && (value(p+3) || value(p+11))) return 0;
    for (unsigned i=56+45*count;i<191;i++) if (p[i]) return 0;
    for (unsigned i=0;i<count;i++) {
        const uint8_t *row=p+56+45*i;
        if (!value(row) || value(row)>INT64_MAX || !valid_bucket(row+8)) return 0;
    }
    return 1;
}

static void usage_rows(FILE *out,const uint8_t *p,int first)
{
    for (unsigned i=0;i<p[1];i++) {
        const uint8_t *row=p+56+45*i;
        fprintf(out,"%s{\"id\":\"%" PRIu64 "\",\"usage\":",i || !first?",":"",value(row));
        write_bucket(out,row+8);
        putc('}',out);
    }
}

static int usage_reply(FILE *out,const uint8_t *p)
{
    if (!usage_valid(p)) return error_reply(out,503);
    headers(out,200,NULL,0);
    fputs("{\"summary\":",out);
    write_bucket(out,p+19);
    fputs(",\"rows\":[",out);
    usage_rows(out,p,1);
    fputs("],\"next\":\"",out);
    if (p[2]) for (int i=3;i<19;i++) fprintf(out,"%02x",p[i]);
    fputs("\"}",out);
    return 0;
}

static int billing_reply(FILE *out,const uint8_t *packet,const uint8_t *data)
{
    static const char *keys[]={"owner","revision","op","day","amount","months",
                               "fee","credit","end","base"};
    uint64_t v[10],before=packet[1]==7 ? value(packet+74) : 0;
    for (int i=0;i<10;i++) {
        v[i]=value(data+8*i);
        if (v[i]>INT64_MAX) return error_reply(out,503);
    }
    if (v[0]!=value(packet+66) || (before && v[1]!=before-1) || v[2]>5 || v[5]>120 ||
        v[8]<10000101 || v[8]>99991231 ||
        (v[1] && (!v[2] || v[9]>=v[1] || v[3]<10000101 || v[3]>99991231)) ||
        (!v[1] && (v[2] || v[9] || v[3]))) return error_reply(out,503);
#ifdef PANEL_PAYMENTS
    if (packet[1]==9 && (v[1]!=value(packet+74)+1 || v[2]!=packet[90] ||
        v[4]!=value(packet+82))) return error_reply(out,503);
    if (packet[1]==10 && (data[80]>1 || !v[1] || v[2]>3)) return error_reply(out,503);
#endif
    headers(out,200,NULL,0);
    for (int i=0;i<10;i++)
        fprintf(out,"%c\"%s\":\"%" PRIu64 "\"",i?',':'{',keys[i],v[i]);
#ifdef PANEL_PAYMENTS
    if (packet[1]==9) {
        fprintf(out,",\"approval\":\"");
        for (int i=80;i<96;i++) fprintf(out,"%02x",data[i]);
        fputc('"',out);
    }
    if (packet[1]==10) fprintf(out,",\"duplicate\":%s",data[80]?"true":"false");
#endif
    fputc('}',out);
    return 0;
}

static size_t quote_request(char *body,uint8_t *packet)
{
    char *owner=strsep(&body,","),*input=strsep(&body,",");
    char *unit=strsep(&body,","),*basis=strsep(&body,",");
    if (!basis || body || !field(owner,packet+66,1) || !field(input,packet+74,1)) return 0;
    packet[82]=packet[83]=0;
    if (!strcmp(unit,"months")) packet[82]=1;
    else if (strcmp(unit,"amount")) return 0;
    if (!strcmp(basis,"paid")) packet[83]=1;
    else if (!strcmp(basis,"daily")) packet[83]=2;
    else if (strcmp(basis,"auto")) return 0;
    return 84;
}

static int quote_reply(FILE *out,const uint8_t *packet,const uint8_t *data)
{
    static const char *keys[]={"owner","revision","day","amount","months","fee","credit","end"};
    uint64_t v[8];
    for (int i=0;i<8;i++) {
        v[i]=value(data+8*i);
        if (v[i]>INT64_MAX) return error_reply(out,503);
    }
    if (v[0]!=value(packet+66) || v[2]<10000101 || v[2]>99991231 ||
        v[4]>120 || (v[4] && v[5]<=v[6]) || v[7]<10000101 || v[7]>99991231 ||
        /* Who pays next month also owes the months before the one asked for. */
        (packet[82] ? v[4]<value(packet+74) : v[3]!=value(packet+74))) return error_reply(out,503);
    headers(out,200,NULL,0);
    for (int i=0;i<8;i++)
        fprintf(out,"%c\"%s\":\"%" PRIu64 "\"",i?',':'{',keys[i],v[i]);
    fputc('}',out);
    return 0;
}

#ifdef PANEL_PAYMENTS
static const char *methods[]={"","Cash","bKash","Nagad","Bank","Other"};
static size_t payment_request(char *body,uint8_t *packet)
{
    char *owner=strsep(&body,",");
    if (!body || !field(owner,packet+66,1)) return 0;
    if (packet[1]==10) return unhex(body,packet+74,16) ? 90 : 0;
    char *rev=strsep(&body,","),*amount=strsep(&body,",");
    char *op=strsep(&body,","),*basis=strsep(&body,",");
    if (!basis || !field(rev,packet+74,0) || !field(amount,packet+82,0)) return 0;
    if (!strcmp(op,"pay")) packet[90]=1;
    else if (!strcmp(op,"correct")) packet[90]=2;
    else if (!strcmp(op,"undo")) packet[90]=3;
    else return 0;
    if (!strcmp(basis,"paid")) packet[91]=1;
    else if (!strcmp(basis,"daily")) packet[91]=2;
    else if (!strcmp(basis,"auto")) packet[91]=0;
    else return 0;
    if (!body) return 92;
    char *method=strsep(&body,",");
    if (!body || packet[90]==3 || strlen(body)>192) return 0;
    for (unsigned i=1;i<=5;i++) if (!strcmp(methods[i],method)) {
        packet[92]=(uint8_t)i;
        size_t n=strlen(body);
        memcpy(packet+93,body,n);
        return 93+n;
    }
    return 0;
}
#endif

#ifdef PANEL_PAYMENTS
static size_t collection_request(char *body,uint8_t *packet)
{
    char *owner=strsep(&body,","),*filter=strsep(&body,",");
    uint64_t f;
    if (!body || !field(owner,packet+66,0) || !number(filter,&f) || f>2) return 0;
    packet[74]=(uint8_t)f;
    char *token=strsep(&body,",");
    if (!body || !*body) {
        if (!*token) return 75;
        return unhex(token,packet+75,16) ? 91 : 0;
    }
    size_t n=strlen(body);
    if (n>192 || (*token && !unhex(token,packet+76,16))) return 0;
    packet[1]=13;
    packet[75]=*token!=0;
    size_t start=*token ? 92u : 76u;
    memcpy(packet+start,body,n);
    return start+n;
}

static int collection_reply(FILE *out,const uint8_t *packet,const uint8_t *p)
{
    int count=p[0],more=p[1];
    unsigned today=small(p+50,4);
    if (count>3 || more>1 || (more && count!=3) || today<20000101 || today>99991231 ||
        (!more && (value(p+2) || value(p+10)))) return error_reply(out,503);
    for (int i=54+43*count;i<183;i++) if (p[i]) return error_reply(out,503);
    for (int i=0;i<count;i++) {
        const uint8_t *r=p+54+43*i;
        if (!value(r) || !value(r+8) || value(r)>INT64_MAX || value(r+8)>INT64_MAX ||
            value(r+16)>INT64_MAX || value(r+24)>INT64_MAX ||
            (value(packet+66) && value(r)!=value(packet+66)) ||
            small(r+32,4)<10000101 || small(r+32,4)>today ||
            small(r+36,4)<10000101 || small(r+36,4)>99991231 ||
            r[40]>120 || r[41]<1 || r[41]>2 || r[42]>1 ||
            (packet[74] && packet[74]!=r[42]+1)) return error_reply(out,503);
    }
    headers(out,200,NULL,0);
    fprintf(out,"{\"today\":%u,\"collected\":\"%" PRIu64 "\",\"due\":\"%" PRIu64
            "\",\"free\":\"%" PRIu64 "\",\"credit\":\"%" PRIu64 "\",\"next\":\"",
            today,value(p+18),value(p+26),value(p+34),value(p+42));
    if (more) for (int i=2;i<18;i++) fprintf(out,"%02x",p[i]);
    fprintf(out,"\",\"rows\":[");
    for (int i=0;i<count;i++) {
        const uint8_t *r=p+54+43*i;
        fprintf(out,"%s{\"owner\":\"%" PRIu64 "\",\"revision\":\"%" PRIu64
            "\",\"amount\":\"%" PRIu64 "\",\"credit\":\"%" PRIu64
            "\",\"day\":%u,\"end\":%u,\"months\":%u,\"op\":%u,\"reversed\":%s}",
            i?",":"",value(r),value(r+8),value(r+16),value(r+24),small(r+32,4),small(r+36,4),
            r[40],r[41],r[42]?"true":"false");
    }
    fprintf(out,"]}");
    return 0;
}
#endif
