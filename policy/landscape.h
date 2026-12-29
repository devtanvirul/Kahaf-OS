/* Made by tests/landscape.py --write from host/art.js and host/style.css. */
#ifndef KAHAF_LANDSCAPE_H
#define KAHAF_LANDSCAPE_H
static inline const char *river_palette(int hour)
{
    if (hour>=6 && hour<16) return ":root{--sky:#8ad4ff;--haze:#aee3ff;--mist:#d3f1ff;--sun:#ffd64f;--halo:#c4ebff;--cloud:#ffffff;--city:#5b9fc4;--lit:#d9f5ff;--far:#4cc4d6;--glint:#a5e8ee;--wave:#0b7f9b;--deep:#0b4666;--bridge:#fff6dc;--on:#0b2239;--star:#0000;--moon:#0000}";
    if (hour>=16 && hour<19) return ":root{--sky:#ffb27d;--haze:#ffc58f;--mist:#ffdcab;--sun:#ff6b3d;--halo:#ffa36b;--cloud:#ffe6c4;--city:#a2557a;--lit:#ffd27a;--far:#ee8a6c;--glint:#ffc39b;--wave:#a8416f;--deep:#642a68;--bridge:#fff0cb;--on:#2c0f33;--star:#0000;--moon:#0000}";
    return ":root{--sky:#0d1f45;--haze:#13305f;--mist:#1b4176;--sun:#ffe6a8;--halo:#17386b;--cloud:#24497f;--city:#071634;--lit:#ffc765;--far:#1d4d80;--glint:#5f93c4;--wave:#2873a6;--deep:#0f4170;--bridge:#ffcf7a;--on:#ffffff;--star:#dcebff;--moon:#13305f}";
}
#define BOAT "<svg viewBox='196 62 108 80' aria-hidden=true><path fill='#122742' d='M200 126q47 6 100-2l-15 12h-70ZM249 68h2v61h-2Z'/><path fill='#ffaf61' d='M208 122l37-50v50Z'/><path fill='#fff1d9' d='M254 84q28 10 34 36l-34 3Z'/></svg>"
static const char *const landscape[]={
    "<svg class=sky viewBox='0 0 1600 350' preserveAspectRatio='xMidYMin slice' aria-hidden=true><path fill='var(--sky)' d='M0 0H1600V167H0Z'/><path ",
    "stroke='var(--star)' stroke-width='2.4' stroke-linecap='round' d='M0 8h0M137.5 69.8h0M275 24.2h0M412.5 86h0M550 40.3h0M687.5 102.1h0M825 56.5h0M",
    "962.5 10.8h0M1100 72.6h0M1237.5 27h0M1375 88.8h0M1512.5 43.2h0M50 105h0M187.5 59.3h0M325 13.7h0M462.5 75.5h0M600 29.8h0M737.5 91.6h0M875 46h0M10",
    "12.5 107.8h0M1150 62.2h0M1287.5 16.5h0M1425 78.3h0M1562.5 32.7h0M100 94.5h0M237.5 48.8h0M375 110.6h0M512.5 65h0M650 19.4h0M787.5 81.2h0M925 35.5",
    "h0M1062.5 97.3h0M1200 51.7h0M1337.5 113.5h0M1475 67.8h0M12.5 22.2h0M150 84h0M287.5 38.4h0M425 100.2h0M562.5 54.5h0M700 8.9h0M837.5 70.7h0M975 25",
    "h0M1112.5 86.8h0M1250 41.2h0M1387.5 103h0M1525 57.4h0M62.5 11.7h0M200 73.5h0M337.5 27.9h0M475 89.7h0M612.5 44h0M750 105.8h0M887.5 60.2h0M1025 14",
    ".6h0M1162.5 76.4h0M1300 30.7h0M1437.5 92.5h0M1575 46.9h0M112.5 108.7h0'/><path fill='var(--haze)' d='M0 98Q400 66.4 800 91.6T1600 72.7V167H0Z'/>",
    "<circle cx='694' cy='104' r='45' fill='var(--halo)'/><circle cx='694' cy='104' r='30' fill='var(--sun)'/><circle cx='706.6' cy='98' r='25.8' fil",
    "l='var(--moon)'/><path fill='var(--cloud)' transform='translate(806 62) scale(0.6)' d='M0 24a8 8 0 0 1 0-16h22a16 16 0 0 1 30-3 11 11 0 0 1 16 5",
    "h20a7 7 0 0 1 0 14z'/><path fill='var(--cloud)' transform='translate(420 60) scale(1.1)' d='M0 24a8 8 0 0 1 0-16h22a16 16 0 0 1 30-3 11 11 0 0 1",
    " 16 5h20a7 7 0 0 1 0 14z'/><path fill='var(--cloud)' transform='translate(1130 78) scale(1.2)' d='M0 24a8 8 0 0 1 0-16h22a16 16 0 0 1 30-3 11 11",
    " 0 0 1 16 5h20a7 7 0 0 1 0 14z'/><path fill='var(--mist)' d='M0 129.6Q480 98 992 126.4T1600 113.8V167H0Z'/><g id=t transform='translate(-579.7 3",
    "8) scale(1.143)'><path fill='var(--city)' d='M0 98q55-39 173-14l26 4 93 10V82h21v9h14V72h10v-4h10v18h14V61h20v21h8V71h12v14h33V69h17v23h16V78h23",
    "v9h22V61h7V49h3v12h5v26h10V69h23v17h89V65h19v24h15V60h21v23h11V67h34v43H0Z'/><path fill='var(--lit)' d='M366 66h9v3h-9Zm0 7h9v3h-9Zm-35 4h7v3h-7",
    "Zm0 7h7v3h-7Zm108-10h7v3h-7Zm35 9h10v3h-10Zm71-9h9v3h-9Zm0 7h9v3h-9Zm145-15h8v4h-8Zm0 9h8v4h-8Z'/></g><use href=#t x='850.3'/><use href=#t x='17",
    "00.6'/><path fill='var(--far)' d='M0 158H1600V350H0Z'/><g transform='translate(270.6 41.4) scale(1.143)'><path fill='var(--bridge)' d='M310 101H",
    "565v4H310ZM409 112l6-50h3l4 50Zm21 0-6-50h3l8 50Zm-84-11 70-39-57 39h3l54-37-65 37Zm151 0-71-39 55 39h-3l-51-37 65 37ZM385 101l31-38-16 38h-2l15",
    "-33-26 33Zm71 0-30-38 15 38h2l-14-33 25 33ZM375 105h5v7h-5Zm90 0h5v7h-5Zm67 0h5v7h-5Z'/></g><path stroke='var(--glint)' stroke-width='3' stroke-",
    "linecap='round' d='M648 174h92M672 185h70M660 196h40M160 180h50M384 192h34M1376 178h44'/><path fill='var(--wave)' d='M0 226q200 -12 400 0t400 0 ",
    "400 0 400 0V350H0Z'/><g><g transform='translate(521 154.8) scale(0.62)'><path fill='#122742' d='M200 126q47 6 100-2l-15 12h-70ZM249 68h2v61h-2Z'",
    "/><path fill='#ffaf61' d='M208 122l37-50v50Z'/><path fill='#fff1d9' d='M254 84q28 10 34 36l-34 3Z'/></g></g><path fill='var(--deep)' d='M0 326q2",
    "00 10 400 0t400 0 400 0 400 0V350H0Z'/><g transform='translate(426.4 104) scale(0.74)'><path fill='#061631' d='M550 110H703V170H550ZM539 136h174",
    "v5H539Zm0 2h7v62h-7Zm168 0h7v62h-7ZM554 166h6v30h-6Zm140 0h6v33h-6Z'/><path fill='#bc6646' d='M554 113H699v9H554Zm0 12H699v9H554Zm0 12H699v9H554",
    "ZM545 155H708v8H545Z'/><path fill='#ffb66a' d='M554 113H699v2H554ZM545 154H708v2H545Z'/><path fill='#06162e' d='M571 139l17-31 27 3q21 54-3 51h-",
    "33l4-17Zm54 20 2-42 47-3q17 19 5 46Z'/><path fill='#ffac70' d='M586 81l9 2 10 9-10 12-11-10ZM650 87h12l5 9-16 10-9-8Z'/><path fill='#03b9af' d='",
    "M569 139l-9-9 4-25q1-6 19-12l13 7 8-6q14 2 18 16l2 22-10 9-11-11Z'/><path fill='#047b88' d='M563 133l18-18 3-12-1 21 24-8 5-12 3 19 7 8-6 13-16-",
    "15Z'/><path fill='#ff8036' d='M625 137l2-31q3-8 16-12 9 14 23-1 17 5 19 16l3 20-10 12-16-9-21 9Z'/><path fill='#d05030' d='M630 119l7-6 3 8 17 4",
    " 12-16v10l16 11-6 8-22-5-25 6Z'/><path fill='#081832' d='M578 78q-4-20 14-20 20-1 17 18l-9 1-14 9ZM638 77q-8-15 9-15 9-9 21 3 7 7 0 19Z'/><path ",
    "fill='#ffb177' d='M585 73q5 1 9-5l12 5q1 23-13 17-8-3-8-17ZM640 74l16-6 7 7q1 11-11 15-10 3-12-16Z'/><path fill='#10203c' d='M587 79q9 12 16 5-6",
    " 14-16-1ZM643 84q8 5 17-5-2 10-9 12-5 0-8-7ZM590 76q2 2 5 0-2 4-5 0Zm10 1q2 2 5 0-2 4-5 0Zm42 0q2 2 5 0-2 4-5 0Zm10-1q2 2 5 0-2 4-5 0ZM594 82q3 ",
    "2 7 0-3 5-7 0Zm51 0q4 2 7-1-2 5-7 1Z'/><path fill='#64769c' d='M580 81q-4-23 14-22-15 3-12 22ZM576 72h8v12h-8Z'/><path fill='#09152b' d='M592 10",
    "5l13 1-2 17h-14ZM642 105h12l3 17h-13Z'/><path fill='#ffb177' d='M578 121l11-9 7 1-4 7-10 6Zm36 0-10-9-6 3 4 6 9 5Zm17-1 10-9 7 2-5 8-10 5Zm36 2-",
    "13-11-5 4 5 6 9 6Z'/><path fill='#0b203d' d='M633 140l26 44 12-6-23-43Z'/><path fill='#fff1de' d='M657 184l13-8 13 11q-6 9-22 5Z'/><path fill='#",
    "182e50' d='M555 171l39-46q12-7 20 9l-19 65h-17l10-46-24 27ZM625 142q3-18 14-14l15 17 12-14q13-11 13 10l-35 53-15-7 13-26Z'/><path fill='#0a1933'",
    " d='M589 151l11-12-7 17-11 40h-6Zm48 31 28-47-14 11-16-15 10 28Z'/><path fill='#ffac70' d='M557 169l10 8-10 11-13-8Zm75 11 14 8-7 11-17-6Z'/><pa",
    "th fill='#fff1de' d='M544 177l16 9-3 8q-8 2-25-12Zm36 13h15v10h-30q-3-5 15-10Zm42-3 18 9-2 4h-27q-4-5 11-13Z'/><path fill='#06264a' d='M647 42a2",
    "4 24 0 1 1-48 0 24 24 0 1 1 48 0'/><path fill='#67f7df' d='M604 38q19-18 38 0l-4 4q-15-14-30 0Zm7 7q12-12 24 0l-4 4q-8-8-16 0Zm16 9a4 4 0 1 1-8 ",
    "0 4 4 0 1 1 8 0'/></g></svg>"
};
#endif
