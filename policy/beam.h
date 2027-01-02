#ifndef KAHAF_BEAM_H
#define KAHAF_BEAM_H

/* The picture for an hour in Dhaka. Keep the hours of riverTime() in host/art.js. */
static inline const char *sky_name(int hour)
{
    return hour>=6 && hour<16 ? "morning" : hour>=16 && hour<19 ? "afternoon" : "night";
}

/* The picture over every customer page: a satellite sends the internet to a
 * dish, a line carries it to the house, and the house fills with Wi-Fi. Without
 * internet the waves are lost on the way. Pictures from /scene, movement from
 * CSS alone. host/art.js signalView() draws the same one for the panel. */
#define SIGNAL "<i></i><b><i></i><i></i><svg viewBox='0 0 430 380'><defs><linearGradient id=sg><stop offset=0 stop-color=#8ff6ea stop-opacity=.6 /><stop offset=1 stop-color=#8ff6ea stop-opacity=.06 /></linearGradient></defs>" \
    "<g transform='translate(262 108) rotate(157)'><path class=cone d='M6-3L140-36V36L6 3z'/><path class=rain d='M8-2Q70-20 138-20M10 0H138M8 2Q70 20 138 20'/>" \
    "<path class=wave d='M0-11A17 17 0 0 1 0 11'/><path class=wave d='M0-11A17 17 0 0 1 0 11'/><path class=wave d='M0-11A17 17 0 0 1 0 11'/><path class=wave d='M0-11A17 17 0 0 1 0 11'/></g>" \
    "<circle class=ping cx=126 cy=164 r=9 /><circle class=ping cx=126 cy=164 r=9 />" \
    "<path class=line d='M156 243C186 262 218 266 262 257'/><path class='line go' d='M156 243C186 262 218 266 262 257'/>" \
    "<g class=wifi><circle cx=345 cy=141 r=3.5 /><path d='M336 133A12.700 12.700 0 0 1 354 133'/><path d='M329 126A22.600 22.600 0 0 1 361 126'/><path d='M322 119A32.500 32.500 0 0 1 368 119'/></g></svg></b>"

#define SIGNAL_STYLE \
    ".sky i,.sky b,.sky svg{position:absolute;background:no-repeat}" \
    ".sky>i{inset:0 -34px;background-image:var(--air);background-size:auto 118%;background-position:84% 100%;animation:drift 38s ease-in-out infinite alternate}@keyframes drift{to{transform:translateX(-30px)}}" \
    ".sky b{left:50%;bottom:0;width:430px;height:380px;transform:translateX(-50%)}.sky svg{inset:0;width:100%;height:100%;overflow:visible}" \
    ".sky b i:first-child{inset:0;background-image:var(--home);background-size:100% 100%;-webkit-mask:linear-gradient(90deg,#0000,#000 6%,#000 94%,#0000);mask:linear-gradient(90deg,#0000,#000 6%,#000 94%,#0000)}" \
    ".sky b i:nth-child(2){left:46.500%;top:12.400%;width:28%;aspect-ratio:1/.62;background-image:var(--sat);background-size:100% 100%;animation:hover 6s ease-in-out infinite}@keyframes hover{50%{transform:translateY(-4px) rotate(1.4deg)}}" \
    ".cone{fill:url(#sg);stroke:#fff;stroke-width:1;stroke-opacity:.28;animation:glow 2.400s ease-in-out infinite}@keyframes glow{50%{opacity:.5}}" \
    ".rain,.wave,.line,.wifi path,.ping{fill:none;stroke:var(--sig);stroke-linecap:round}" \
    ".rain{stroke:#fff;stroke-width:3.400;stroke-dasharray:.1 17;animation:fall 1.100s linear infinite}@keyframes fall{to{stroke-dashoffset:-34.200}}" \
    ".wave{stroke-width:3;opacity:0;animation:send 2.800s linear infinite}.wave:nth-of-type(4){animation-delay:-.700s}.wave:nth-of-type(5){animation-delay:-1.400s}.wave:nth-of-type(6){animation-delay:-2.100s}" \
    "@keyframes send{0%{opacity:0;transform:translateX(10px) scale(.45)}16%,80%{opacity:1}100%{opacity:0;transform:translateX(132px) scale(2)}}" \
    ".ping{stroke-width:2;opacity:0;transform-box:fill-box;transform-origin:center;animation:ping 2.800s ease-out infinite}.ping+.ping{animation-delay:-1.400s}@keyframes ping{0%{opacity:.9;transform:scale(.5)}100%{opacity:0;transform:scale(3.200)}}" \
    ".line{stroke-width:3.500;opacity:.35}.go{stroke:#fff;stroke-width:4;opacity:1;stroke-dasharray:.1 22;animation:run 1.300s linear infinite}@keyframes run{to{stroke-dashoffset:-22.100}}" \
    ".wifi circle{fill:var(--sig)}.wifi path{stroke-width:4;animation:bars 2.100s infinite}.wifi path:nth-of-type(2){animation-delay:.300s}.wifi path:nth-of-type(3){animation-delay:.600s}@keyframes bars{0%,8%{opacity:.18}26%,78%{opacity:1}100%{opacity:.18}}" \
    ".off{--sig:#ff8f9b}.off .rain,.off .ping,.off .go{display:none}.off .cone{opacity:.25;animation:none}.off .wave{animation-name:lost}@keyframes lost{0%{opacity:0;transform:translateX(10px) scale(.45)}14%,34%{opacity:1}62%,100%{opacity:0;transform:translateX(84px) scale(1.350)}}" \
    ".off .line{stroke:#fff;opacity:.3;stroke-dasharray:5 8}.off .wifi{opacity:.75}.off .wifi path{opacity:.35;animation:none}" \
    ".sky:after{content:'';position:absolute;inset:0;background:linear-gradient(0deg,var(--fade) 14px,transparent 110px),linear-gradient(180deg,#04102480,transparent 90px)}"
#endif
