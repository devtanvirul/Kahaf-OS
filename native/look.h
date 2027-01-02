#ifndef KAHAF_LOOK_H
#define KAHAF_LOOK_H

/* The pictures and fonts of host/look. The panel and the customer page give out
 * these names and no others. They are the same for everybody and say nothing
 * about the router or a customer. Browsers keep them, so a changed picture
 * needs a new name. tests/scene.py compares the list with the folder. */
#ifndef LOOK
#define LOOK "/usr/share/kahaf/look"
#endif
#define LOOK_KEEP "Cache-Control: public, max-age=2592000, immutable\r\n"
static const struct { const char *path,*type; } look_files[]={
    {"/look/sky-night.webp","image/webp"},{"/look/sky-morning.webp","image/webp"},{"/look/sky-afternoon.webp","image/webp"},
    {"/look/home-night.webp","image/webp"},{"/look/home-morning.webp","image/webp"},{"/look/home-afternoon.webp","image/webp"},
    {"/look/sat.webp","image/webp"},
    {"/look/latin.woff2","font/woff2"},{"/look/bangla-500.woff2","font/woff2"},{"/look/bangla-700.woff2","font/woff2"},
    {"/look/taka.woff2","font/woff2"}
};
enum { LOOKS=sizeof look_files/sizeof *look_files };
#endif
