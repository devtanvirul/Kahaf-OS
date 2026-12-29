/* Made by tests/landscape.py --write from host/art.js and host/style.css. */
#ifndef KAHAF_LANDSCAPE_H
#define KAHAF_LANDSCAPE_H
static inline const char *river_palette(int hour)
{
    if (hour>=6 && hour<16) return ":root{--sky:#75c9fc;--haze:#b6e7ff;--sun:#ffe488;--phase:#ffe488;--light:#fff9d5;--city:#4786ae;--lit:#b3e9fe;--water:#36b6c9;--bridge:#fff0cb}";
    if (hour>=16 && hour<19) return ":root{--sky:#7460af;--haze:#f49c85;--sun:#ffdc76;--phase:#ffdc76;--light:#ffcb8e;--city:#513e77;--lit:#ffca6b;--water:#a36298;--bridge:#ffe594}";
    return ":root{--sky:#122e5c;--haze:#214477;--sun:#ffce76;--phase:#122e5c;--light:#98b6df;--city:#0c2040;--lit:#ffbd61;--water:#19416e;--bridge:#ffbf64}";
}
static const char *const landscape[]={
    "<svg class=sky viewBox='0 0 760 200' preserveAspectRatio='xMaxYMid slice' aria-hidden=true><path fill='var(--sky)' d='M0 0H760V200H0Z'/><path fi",
    "ll='var(--haze)' d='M0 117L379 61 545 68 760 41V200H0Z'/><path fill='var(--sun)' d='M523 50a22 22 0 1 1-44 0 22 22 0 1 1 44 0'/><path fill='var(",
    "--phase)' d='M501 28a22 22 0 0 1 21 28q-32 2-21-28Z'/><path fill='var(--light)' d='M172 53h31l9-5h21l3 5h17v3h-81ZM234 27h28v2h-28ZM356 37h25l5-",
    "4h15l6 4h16v2h-67ZM502 61h41l7-3h20v6h-68ZM318 61h29v2h-29ZM585 19l1 3 3 1-3 1-1 3-1-3-3-1 3-1ZM540 22h3v3h-3ZM451 15h2v2h-2ZM337 23h3v3h-3Z'/><",
    "path fill='var(--city)' d='M420 52q7-2 10 3 4-7 12-6-9 3-12 10-3-5-10-7m25-16q4-1 7 2 4-5 10-3-6 1-10 6-3-4-7-5'/><path fill='var(--city)' d='M0",
    " 98q55-39 173-14l26 4 93 10V82h21v9h14V72h10v-4h10v18h14V61h20v21h8V71h12v14h33V69h17v23h16V78h23v9h22V61h7V49h3v12h5v26h10V69h23v17h89V65h19v24",
    "h15V60h21v23h11V67h34v43H0Z'/><path fill='var(--lit)' d='M366 66h9v3h-9Zm0 7h9v3h-9Zm-35 4h7v3h-7Zm0 7h7v3h-7Zm108-10h7v3h-7Zm35 9h10v3h-10Zm71-",
    "9h9v3h-9Zm0 7h9v3h-9Zm145-15h8v4h-8Zm0 9h8v4h-8Z'/><path fill='var(--water)' d='M0 105H760V200H0Z'/><path fill='var(--light)' d='M130 120h60v3h-",
    "60Zm56 17h36v2h-36Zm81 20h25v2h-25ZM347 117h27v2h-27Zm48 10h33v2h-33Zm25 5h35v2h-35Zm45-17h66v3h-66Zm14 6h25v3h-25Zm11 7h21v2h-21Zm-23 8h33v2h-3",
    "3Zm7 6h37v2h-37Zm-3 8h10v2h-10Zm57-30h22v3h-22Z'/><path fill='#122742' d='M200 126q47 6 100-2l-15 12h-70ZM249 68h2v61h-2Z'/><path fill='#ffaf61'",
    " d='M208 122l37-50v50Z'/><path fill='#fff1d9' d='M254 84q28 10 34 36l-34 3Z'/><path fill='var(--lit)' d='M218 140h58v2h-58Zm17 6h24v2h-24Z'/><pa",
    "th fill='var(--bridge)' d='M310 101H565v4H310ZM409 112l6-50h3l4 50Zm21 0-6-50h3l8 50Zm-84-11 70-39-57 39h3l54-37-65 37Zm151 0-71-39 55 39h-3l-51",
    "-37 65 37ZM385 101l31-38-16 38h-2l15-33-26 33Zm71 0-30-38 15 38h2l-14-33 25 33ZM375 105h5v7h-5Zm90 0h5v7h-5Zm67 0h5v7h-5Z'/><path fill='#0c203e'",
    " d='M0 149l192 43 568-33v41H0ZM270 165l490-39v4l-490 39Zm0 14 490-36v3l-490 36ZM270 165h5v23h-5ZM359 156h5v35h-5Zm97-7h5v31h-5Zm55-6h5v32h-5Z'/>",
    "<path fill='#071a37' d='M0 0H207q-9 18-29 12-7 17-24 12l-12 14q-21 72-2 151H0ZM760 0v173h-19l-2-75q-7-62-50-75l-7 2 4-5q-15 3-17-11l-14 2 7-11Zm",
    "-65 18 39 31-15-27-15 2 3-6Z'/><path fill='#14335a' d='M457 200l303-46v46Z'/><path fill='#0a1733' d='M724 170V61l-7-29-6-1 14-9v-6h4v6l14 9-7 1-",
    "6 29v109Z'/><path fill='var(--sun)' d='M720 34h13l-4 20h-5Z'/><path fill='#061631' d='M550 110H703V170H550ZM539 136h174v5H539Zm0 2h7v62h-7Zm168 ",
    "0h7v62h-7ZM554 166h6v30h-6Zm140 0h6v33h-6Z'/><path fill='#bc6646' d='M554 113H699v9H554Zm0 12H699v9H554Zm0 12H699v9H554ZM545 155H708v8H545Z'/><p",
    "ath fill='#ffb66a' d='M554 113H699v2H554ZM545 154H708v2H545Z'/><path fill='#06162e' d='M571 139l17-31 27 3q21 54-3 51h-33l4-17Zm54 20 2-42 47-3q",
    "17 19 5 46Z'/><path fill='#ffac70' d='M586 81l9 2 10 9-10 12-11-10ZM650 87h12l5 9-16 10-9-8Z'/><path fill='#03b9af' d='M569 139l-9-9 4-25q1-6 19",
    "-12l13 7 8-6q14 2 18 16l2 22-10 9-11-11Z'/><path fill='#047b88' d='M563 133l18-18 3-12-1 21 24-8 5-12 3 19 7 8-6 13-16-15Z'/><path fill='#ff8036",
    "' d='M625 137l2-31q3-8 16-12 9 14 23-1 17 5 19 16l3 20-10 12-16-9-21 9Z'/><path fill='#d05030' d='M630 119l7-6 3 8 17 4 12-16v10l16 11-6 8-22-5-",
    "25 6Z'/><path fill='#081832' d='M578 78q-4-20 14-20 20-1 17 18l-9 1-14 9ZM638 77q-8-15 9-15 9-9 21 3 7 7 0 19Z'/><path fill='#ffb177' d='M585 73",
    "q5 1 9-5l12 5q1 23-13 17-8-3-8-17ZM640 74l16-6 7 7q1 11-11 15-10 3-12-16Z'/><path fill='#10203c' d='M587 79q9 12 16 5-6 14-16-1ZM643 84q8 5 17-5",
    "-2 10-9 12-5 0-8-7ZM590 76q2 2 5 0-2 4-5 0Zm10 1q2 2 5 0-2 4-5 0Zm42 0q2 2 5 0-2 4-5 0Zm10-1q2 2 5 0-2 4-5 0ZM594 82q3 2 7 0-3 5-7 0Zm51 0q4 2 7",
    "-1-2 5-7 1Z'/><path fill='#64769c' d='M580 81q-4-23 14-22-15 3-12 22ZM576 72h8v12h-8Z'/><path fill='#09152b' d='M592 105l13 1-2 17h-14ZM642 105h",
    "12l3 17h-13Z'/><path fill='#ffb177' d='M578 121l11-9 7 1-4 7-10 6Zm36 0-10-9-6 3 4 6 9 5Zm17-1 10-9 7 2-5 8-10 5Zm36 2-13-11-5 4 5 6 9 6Z'/><pat",
    "h fill='#0b203d' d='M633 140l26 44 12-6-23-43Z'/><path fill='#fff1de' d='M657 184l13-8 13 11q-6 9-22 5Z'/><path fill='#182e50' d='M555 171l39-46",
    "q12-7 20 9l-19 65h-17l10-46-24 27ZM625 142q3-18 14-14l15 17 12-14q13-11 13 10l-35 53-15-7 13-26Z'/><path fill='#0a1933' d='M589 151l11-12-7 17-1",
    "1 40h-6Zm48 31 28-47-14 11-16-15 10 28Z'/><path fill='#ffac70' d='M557 169l10 8-10 11-13-8Zm75 11 14 8-7 11-17-6Z'/><path fill='#fff1de' d='M544",
    " 177l16 9-3 8q-8 2-25-12Zm36 13h15v10h-30q-3-5 15-10Zm42-3 18 9-2 4h-27q-4-5 11-13Z'/><path fill='#06264a' d='M647 42a24 24 0 1 1-48 0 24 24 0 1",
    " 1 48 0'/><path fill='#67f7df' d='M604 38q19-18 38 0l-4 4q-15-14-30 0Zm7 7q12-12 24 0l-4 4q-8-8-16 0Zm16 9a4 4 0 1 1-8 0 4 4 0 1 1 8 0'/></svg>"
};
#endif
