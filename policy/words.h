#ifndef KAHAF_WORDS_H
#define KAHAF_WORDS_H
#include <stdbool.h>
#include <stddef.h>

/* Every fixed word of the customer pages, with the standard text that applies
 * until the owner writes another one. A line is
 *   WORD(name, letters, can be hidden, group, sample page, label, standard text)
 * The number of a word is its place in this list and is stored in the file of
 * the owner: add new ones at the end only. {n}, {date}, {bill}, {from} and {to}
 * stand for the values of that place. Groups and samples: policy/samples.h. */
#define WORDS(WORD) \
WORD(CHIP_GRACE,24,0,G_DUE,S_GRACE,"State in the corner","অতিরিক্ত সময়") \
WORD(COUNTDOWN,40,0,G_DUE,S_SOON,"After the seconds that run down","সেকেন্ড পরে বন্ধ হবে") \
WORD(BTN_QR,40,0,G_DUE,S_SOON,"Button to the payment QR","QR দিয়ে বিল দিন") \
WORD(BTN_INFO,40,0,G_DUE,S_GRACE,"Button to the payment instructions","বিল পরিশোধের তথ্য") \
WORD(BTN_OK,40,0,G_DUE,S_GRACE,"Button that closes the page","বুঝেছি") \
WORD(LAST_TIME,40,0,G_DUE,S_GRACE,"Last day, name of the line","শেষ সময়") \
WORD(BILL_TOTAL,40,0,G_DUE,S_GRACE,"Bill, with days or older months","মোট বিল") \
WORD(BILL_MONTH,40,0,G_DUE,S_GRACE,"Bill of one month","মাসিক বিল") \
WORD(EXTRA,40,0,G_DUE,S_GRACE,"Price of the days after the due date","বাড়তি {n} দিনের বিল") \
WORD(CREDIT,40,0,G_DUE,S_GRACE,"Credit","জমা আছে") \
WORD(CHIP_ENDED,24,0,G_ENDED,S_ENDED,"State in the corner","মেয়াদ শেষ") \
WORD(ENDED_ON,40,0,G_ENDED,S_ENDED,"Last day, name of the line","মেয়াদ শেষ") \
WORD(PAY_TO,40,0,G_ENDED,S_ENDED,"Before the name under the QR","প্রাপক:") \
WORD(STEP1,90,0,G_ENDED,S_ENDED,"Step 1","এই পাতার স্ক্রিনশট নিন") \
WORD(STEP1_MORE,140,1,G_ENDED,S_ENDED,"Step 1, small line","অন্য ফোন থাকলে সরাসরি স্ক্যান করুন।") \
WORD(STEP2,90,0,G_ENDED,S_ENDED,"Step 2","বিকাশ, নগদ বা যেকোনো ব্যাংকের অ্যাপে QR স্ক্যান খুলুন") \
WORD(STEP2_MORE,140,1,G_ENDED,S_ENDED,"Step 2, small line","গ্যালারি থেকে স্ক্রিনশটটি বেছে নিন।") \
WORD(STEP3,90,0,G_ENDED,S_ENDED,"Step 3","{bill} লিখে টাকা পাঠান") \
WORD(STEP3_MORE,140,1,G_ENDED,S_ENDED,"Step 3, small line","আগে প্রাপকের নাম মিলিয়ে নিন।") \
WORD(BTN_SENT,40,0,G_ENDED,S_ENDED,"Button after the payment","টাকা পাঠিয়েছি") \
WORD(BTN_BILL,40,0,G_ENDED,S_ENDED,"Button to the parts of the bill","বিলের হিসাব দেখুন") \
WORD(STAYS,90,0,G_ENDED,S_ENDED,"Above the apps that stay open","মেয়াদ শেষেও এগুলো খোলা") \
WORD(APP_BKASH,24,0,G_ENDED,S_ENDED,"bKash in that list","বিকাশ") \
WORD(APP_NAGAD,24,0,G_ENDED,S_ENDED,"Nagad in that list","নগদ") \
WORD(APP_WHATSAPP,24,0,G_ENDED,S_ENDED,"WhatsApp in that list","WhatsApp লেখা") \
WORD(LEFT_DAYS,16,0,G_ON,S_ON,"Under the number of days","দিন") \
WORD(LEFT,40,1,G_ON,S_ON,"Beside the ring","বাকি আছে") \
WORD(LEFT_NONE,40,0,G_ON,S_LAST,"Beside the ring on the last day","আজই শেষ দিন") \
WORD(UNTIL,40,0,G_ON,S_ON,"Above the last day","মেয়াদ শেষ") \
WORD(CHIP_ON,24,0,G_ON,S_ON,"State in the corner","সক্রিয়") \
WORD(CHIP_FREE,24,0,G_ON,S_WELCOME,"State of a free customer","ফ্রি") \
WORD(ON,90,0,G_ON,S_ON,"Title","ইন্টারনেট চালু আছে") \
WORD(ON_TEXT,300,1,G_ON,S_ON,"Message","অনুমোদিত ডিভাইসে কোনো পোর্টাল দেখানো হবে না।") \
WORD(CUSTOMER,40,0,G_ON,S_ON,"Name of the customer line","গ্রাহক") \
WORD(MOBILE,40,0,G_ON,S_ON,"Name of the phone line","মোবাইল") \
WORD(CHIP_DONE,24,0,G_ON,S_DONE,"State after closing the reminder","চালু") \
WORD(DONE,140,0,G_ON,S_DONE,"Title after closing the reminder","ইন্টারনেট চালু আছে, এই পাতাটি বন্ধ করতে পারেন।") \
WORD(BTN_BACK,40,1,G_ON,S_DONE,"Button back to the bill","বিলের তথ্য দেখুন") \
WORD(TELL,90,0,G_SENT,S_FORM,"Form, title","টাকা পাঠিয়েছেন?") \
WORD(TELL_TEXT,300,1,G_SENT,S_FORM,"Form, message","নিচের ঘরগুলো পূরণ করে জমা দিন।") \
WORD(TELL_NAME,90,0,G_SENT,S_FORM,"Form, name","আপনার নাম") \
WORD(TELL_AMOUNT,90,0,G_SENT,S_FORM,"Form, amount","কত টাকা পাঠিয়েছেন") \
WORD(TELL_LAST,90,0,G_SENT,S_FORM,"Form, last digits","যে নম্বর থেকে পাঠিয়েছেন, তার শেষ ৪টি সংখ্যা") \
WORD(BTN_TELL,40,0,G_SENT,S_FORM,"Button of the form","জমা দিন") \
WORD(BTN_AGAIN_QR,40,0,G_SENT,S_FORM,"Button back to the QR","QR আবার দেখুন") \
WORD(NO_NAME,140,0,G_SENT,S_FORM_NAME,"Form, name missing","আপনার নাম লিখুন।") \
WORD(NO_AMOUNT,140,0,G_SENT,S_FORM_AMOUNT,"Form, amount missing","কত টাকা পাঠিয়েছেন, শুধু সংখ্যায় লিখুন।") \
WORD(NO_LAST,140,0,G_SENT,S_FORM_LAST,"Form, digits missing","নম্বরের শেষ ৪টি সংখ্যা লিখুন।") \
WORD(CHIP_WAIT,24,0,G_SENT,S_WAIT,"Checking, state in the corner","যাচাই চলছে") \
WORD(WAIT,90,0,G_SENT,S_WAIT,"Checking, title","ধন্যবাদ, আমরা জেনেছি") \
WORD(WAIT_ENDED,300,1,G_SENT,S_WAIT,"Checking, message without internet","টাকা মিলিয়ে দেখা হচ্ছে। টাকা মিললে ইন্টারনেট চালু হবে, পাতাটি নিজেই বদলাবে।") \
WORD(WAIT_GRACE,300,1,G_SENT,S_WAIT_ON,"Checking, message with internet","টাকা মিলিয়ে দেখা হচ্ছে। আপনার ইন্টারনেট চালুই আছে।") \
WORD(WAY1,40,0,G_SENT,S_WAIT,"Checking, first sign","আপনি জানিয়েছেন") \
WORD(WAY2,40,0,G_SENT,S_WAIT,"Checking, second sign","মিলিয়ে দেখা হচ্ছে") \
WORD(WAY3,40,0,G_SENT,S_WAIT,"Checking, third sign","ইন্টারনেট চালু") \
WORD(SENT_NAME,40,0,G_SENT,S_WAIT,"Checking, name","নাম") \
WORD(SENT_AMOUNT,40,0,G_SENT,S_WAIT,"Checking, amount","পাঠিয়েছেন") \
WORD(SENT_LAST,40,0,G_SENT,S_WAIT,"Checking, last digits","নম্বরের শেষ ৪ সংখ্যা") \
WORD(SENT_AT,40,0,G_SENT,S_WAIT,"Checking, time","জানানোর সময়") \
WORD(CHIP_MISSED,24,0,G_SENT,S_MISSED,"Not found, state in the corner","টাকা মেলেনি") \
WORD(MISSED,90,0,G_SENT,S_MISSED,"Not found, title","টাকা পাওয়া যায়নি") \
WORD(MISSED_TEXT,300,1,G_SENT,S_MISSED,"Not found, message","আপনার নামে এই টাকা এখনও মেলেনি। টাকা পাঠিয়ে থাকলে যোগাযোগ করুন।") \
WORD(PAID,90,0,G_SENT,S_PAID,"Paid, title","বিল পরিশোধ হয়েছে") \
WORD(PAID_TEXT,300,1,G_SENT,S_PAID,"Paid, message","ধন্যবাদ। আপনার ইন্টারনেট সংযোগ চালু আছে।") \
WORD(PAID_AMOUNT,40,0,G_SENT,S_PAID,"Paid, amount","জমা হয়েছে") \
WORD(PAID_DUE,40,0,G_SENT,S_PAID,"Paid, what is still due","বাকি") \
WORD(PAID_NONE,40,0,G_SENT,S_PAID,"Paid, nothing is due","নেই") \
WORD(PAID_UNTIL,40,0,G_SENT,S_PAID,"Paid, last day","মেয়াদ") \
WORD(CHIP_NEW,24,0,G_NEW,S_NEW,"State in the corner","অনিবন্ধিত") \
WORD(MAC,40,0,G_NEW,S_NEW,"Above the address of the device","আপনার ডিভাইসের MAC") \
WORD(MAC_PRIVATE,40,0,G_NEW,S_NEW,"Under a private address","Private MAC") \
WORD(MAC_DEVICE,40,0,G_NEW,S_BLOCKED,"Under the address of the device","Device MAC") \
WORD(NUMBER,40,0,G_NEW,S_NEW,"Above your phone number","যোগাযোগের নম্বর") \
WORD(BTN_AGAIN,40,1,G_NEW,S_NEW,"Button that loads the page again","আবার দেখুন") \
WORD(WELCOME,90,0,G_NEW,S_WELCOME,"Title after a right guest code","স্বাগতম! ইন্টারনেট চালু হয়েছে") \
WORD(WELCOME_TEXT,300,1,G_NEW,S_WELCOME,"Message after a right guest code","আপনার ডিভাইসটি যুক্ত হয়েছে। এই পাতাটি বন্ধ করতে পারেন।") \
WORD(BTN_GUEST,40,0,G_NEW,S_GUEST,"Button to the guest code","আপনি কি গেস্ট?") \
WORD(GUEST,90,0,G_NEW,S_GUEST,"Guest code, field","আপনার গেস্ট কোডটি লিখুন") \
WORD(BTN_JOIN,40,0,G_NEW,S_GUEST,"Button of the guest code","কোড দিয়ে চালু করুন") \
WORD(GUEST_NO,140,0,G_NEW,S_GUEST,"Guest code is wrong","কোডটি মেলেনি। আবার দেখে লিখুন।") \
WORD(GUEST_MANY,140,0,G_NEW,S_GUEST_FULL,"Guest code is used up","এই কোডে আর ডিভাইস যোগ করা যাবে না। অ্যাডমিনকে জানান।") \
WORD(GUEST_LATER,140,0,G_NEW,S_GUEST_WAIT,"Too many wrong codes","অনেকবার ভুল কোড দেওয়া হয়েছে। ১০ মিনিট পরে আবার চেষ্টা করুন।") \
WORD(CHIP_BLOCKED,24,0,G_BLOCKED,S_BLOCKED,"State in the corner","বন্ধ") \
WORD(BLOCKED,90,0,G_BLOCKED,S_BLOCKED,"Title","সংযোগ বন্ধ আছে") \
WORD(BLOCKED_TEXT,300,1,G_BLOCKED,S_BLOCKED,"Message","সংযোগ চালু করতে অ্যাডমিনের সঙ্গে যোগাযোগ করুন।") \
WORD(CHIP_MONTHS,24,0,G_LATER,S_MONTHS,"State in the corner","{n} মাস বাকি") \
WORD(LATER,90,0,G_LATER,S_MONTHS,"Title","আপনার {n} মাসের বিল বাকি") \
WORD(LATER_DATE,300,0,G_LATER,S_MONTHS_FAR,"Message, more than 3 days left","{date} তারিখের মধ্যে বিল পরিশোধ করুন।") \
WORD(LATER_DAYS,300,0,G_LATER,S_MONTHS,"Message, 1 to 3 days left","আগামী {n} দিনের মধ্যে বিল দিলে সংযোগ চালু থাকবে।") \
WORD(LATER_TODAY,300,0,G_LATER,S_MONTHS_LAST,"Message on the last day","আজকের মধ্যে বিল দিলে সংযোগ চালু থাকবে।") \
WORD(LATER_ENDED,90,0,G_LATER,S_MONTHS_ENDED,"Title after the last day","ইন্টারনেটের মেয়াদ শেষ") \
WORD(LATER_ENDED_TEXT,300,0,G_LATER,S_MONTHS_ENDED,"Message after the last day","{n} মাসের বিল দিলে সংযোগ আবার চালু হবে।") \
WORD(MONTH_ROW,60,0,G_LATER,S_MONTHS,"One month in the list","{from} থেকে {to}") \
WORD(MONTH_MORE,60,0,G_LATER,S_MONTHS_MANY,"Older months in one line","আরও {n} মাস") \
WORD(LATER_LAST,40,0,G_LATER,S_MONTHS,"Last day, name of the line","বিল দেওয়ার শেষ তারিখ") \
WORD(LATER_WAS,40,0,G_LATER,S_MONTHS_ENDED,"Last day that is over","মেয়াদ ছিল") \
WORD(BTN_CONTACT,40,1,G_BUTTONS,S_GRACE,"Button with your phone number","যোগাযোগ করুন") \
WORD(BTN_CALL,40,1,G_BUTTONS,S_NEW,"Button that calls you","কল করুন") \
WORD(BTN_WHATSAPP,40,0,G_BUTTONS,S_ENDED,"Button to WhatsApp","WhatsApp-এ লিখুন") \
WORD(NO_NOTICE,90,0,G_NOTES,S_NOTE,"Nothing to show, title","কোনো নোটিশ নেই") \
WORD(NO_NOTICE_TEXT,300,0,G_NOTES,S_NOTE,"Nothing to show, message","এই মুহূর্তে আপনার জন্য কোনো নোটিশ নেই।") \
WORD(REFUSED,90,0,G_NOTES,S_NOTE_REFUSED,"Request not understood, title","অনুরোধটি নেওয়া যায়নি") \
WORD(REFUSED_TEXT,300,0,G_NOTES,S_NOTE_REFUSED,"Request not understood, message","পাতাটি আবার খুলে চেষ্টা করুন।") \
WORD(STRANGE,90,0,G_NOTES,S_NOTE_STRANGE,"Address of another device, title","দেখানোর মতো তথ্য নেই") \
WORD(STRANGE_TEXT,300,0,G_NOTES,S_NOTE_STRANGE,"Address of another device, message","এই ডিভাইসের জন্য এখানে কোনো তথ্য নেই। ফোনের ওয়াই-ফাই একবার বন্ধ করে আবার চালু করুন। প্রয়োজনে নেটওয়ার্ক অ্যাডমিনের সঙ্গে যোগাযোগ করুন।") \
WORD(NOWHERE,90,0,G_NOTES,S_NOTE_NOWHERE,"No such page, title","পাতাটি পাওয়া যায়নি") \
WORD(NOWHERE_TEXT,300,0,G_NOTES,S_NOTE_NOWHERE,"No such page, message","ঠিকানাটি সঠিক নয়।") \
WORD(OLD,90,0,G_NOTES,S_NOTE_OLD,"Page is too old, title","পাতাটি পুরোনো হয়ে গেছে") \
WORD(OLD_TEXT,300,0,G_NOTES,S_NOTE_OLD,"Page is too old, message","বর্তমান তথ্য দেখতে পাতাটি আবার খুলুন।") \
WORD(BUSY,90,0,G_NOTES,S_NOTE_BUSY,"Router is busy, title","একটু পরে আবার চেষ্টা করুন") \
WORD(BUSY_TEXT,300,0,G_NOTES,S_NOTE_BUSY,"Router is busy, message","এই মুহূর্তে তথ্য দেখানো যাচ্ছে না। কিছুক্ষণ পরে পাতাটি আবার খুলুন।") \
WORD(BTN_OPEN,40,0,G_NOTES,S_NOTE,"Button that opens the portal again","আবার খুলুন") \
WORD(WHATSAPP_TO,300,1,G_LINK,S_ENDED,"Number or link","") \
WORD(WHATSAPP_ON,6,1,G_LINK,S_ENDED,"Pages with the button","") \
WORD(TELL_WAY,90,0,G_SENT,S_FORM,"Form, how it was sent","কীভাবে পাঠিয়েছেন") \
WORD(WAY_BANK,24,0,G_SENT,S_FORM,"Form, a bank","ব্যাংক") \
WORD(WAY_OTHER,24,0,G_SENT,S_FORM,"Form, another way","অন্য মাধ্যম") \
WORD(TELL_TX,90,0,G_SENT,S_FORM,"Form, transaction ID","ট্রানজ্যাকশন আইডি (থাকলে লিখুন)") \
WORD(SENT_TX,40,0,G_SENT,S_WAIT,"Checking, transaction ID","ট্রানজ্যাকশন আইডি")

enum Word { W_NONE,
#define WORD(name,...) W_##name,
    WORDS(WORD)
#undef WORD
    W_COUNT };

/* The own words of the owner, one private file in the state directory, for the
 * same reason as the payment QR in policy/payqr.h. After the mark come the
 * changed words in rising order: number (1), bytes (2), text. No bytes hide a
 * word that can be hidden. The number of an unknown word is left out, so the
 * file of a newer package can be read. This is data, never HTML or a format.
 *
 * WHATSAPP_TO is the number or link behind the WhatsApp button. Without one it
 * is the support phone. WHATSAPP_ON holds the pages with the button, letters of
 * WHATSAPP_PAGES: bill due, expired, internet on, payment sent, new device,
 * blocked. Without it the button follows the apps that stay open after expiry. */
#define WHATSAPP_PAGES "gdosnb"
enum { WORDS_MAX=16384 };
typedef struct {
    const char *text[W_COUNT]; /* the standard one or an own one, empty when hidden */
    bool own[W_COUNT];
    bool marks;                /* for the samples of the panel, see samples.h */
    char store[WORDS_MAX+W_COUNT];
} Words;

/* Behind a word in a sample: this sign, which no text of the owner needs. */
#define WORD_ENDS "\xef\xa3\xbf"
const char *word_standard(enum Word word);
/* False if this is no such file. Then every word is the standard one. */
bool words_decode(const unsigned char *data,size_t size,Words *out);
/* As payqr_read and payqr_save. */
bool words_read(Words *out);
int words_save(const unsigned char *data,size_t size); /* hold store_guard */
#endif
