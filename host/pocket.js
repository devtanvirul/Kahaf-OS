// Packaged billing only. Inside the owner's Android app (mobile/README.md) each
// sign-in hands the app a key that only reads counts, for its notifications.
// The app catches the address below before anything leaves the phone. Browsers
// never get here.
if (/ KahafApp\/\d/.test(navigator.userAgent)) {
  const enterPocket = enter;
  enter = function enterInApp(token) {
    const shown = enterPocket(token);
    post("watch", {frame:"01"}).then(({key}) => {
      if (/^[0-9a-f]{112}$/.test(key)) location.href = "kahaf-app:watch/" + key;
    }).catch(() => { /* The app says so in its settings and asks again next time. */ });
    return shown;
  };
}
