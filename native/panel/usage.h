/* Lab-only codec for the private report worker. Included by adapter.c. */
static size_t usage_request(char *body,uint8_t *packet)
{
    char *parts[6];
    for (size_t i=0;i<6;i++) {
        parts[i]=strsep(&body,",");
        if (!parts[i]) return 0;
    }
    uint64_t period,back;
    if (body || !field(parts[1],packet+66,1) || !field(parts[2],packet+74,0) ||
        !number(parts[3],&period) || period>3 || !number(parts[4],&back) || back>30000)
        return 0;
    if (!strcmp(parts[0],"devices") && !value(packet+74)) packet[1]=5;
    else if (!strcmp(parts[0],"chart")) packet[1]=6;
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

static int usage_reply(FILE *out,const uint8_t *p)
{
    /* Validate the entire frame before committing a success header. */
    unsigned count=p[1],more=p[2];
    if (count>3 || more>1 || (more && count!=3) || !valid_bucket(p+19))
        return error_reply(out,503);
    if (!more && (value(p+3) || value(p+11))) return error_reply(out,503);
    for (unsigned i=56+45*count;i<191;i++) if (p[i]) return error_reply(out,503);
    for (unsigned i=0;i<count;i++) {
        const uint8_t *row=p+56+45*i;
        if (!value(row) || value(row)>INT64_MAX || !valid_bucket(row+8))
            return error_reply(out,503);
    }
    headers(out,200,NULL,0);
    fputs("{\"summary\":",out);
    write_bucket(out,p+19);
    fputs(",\"rows\":[",out);
    for (unsigned i=0;i<count;i++) {
        const uint8_t *row=p+56+45*i;
        fprintf(out,"%s{\"id\":\"%" PRIu64 "\",\"usage\":",i?",":"",value(row));
        write_bucket(out,row+8);
        putc('}',out);
    }
    fputs("],\"next\":\"",out);
    if (more) for (int i=3;i<19;i++) fprintf(out,"%02x",p[i]);
    fputs("\"}",out);
    return 0;
}
