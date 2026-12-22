// Packaged billing only. The writer refuses dated records while the router
// clock cannot be trusted. Explain that next to the customer directory.
const frameBody = panelBody;
panelBody = (route, data) => route === "clock" ? "-" :
  route.startsWith("backup-") ? data.frame : frameBody(route, data);

const clockWarning = node("div", ""), clockText = node("p", ""), clockCheck = node("button", "Check again");
clockWarning.id = "clock";
clockWarning.hidden = true;
clockText.setAttribute("role", "alert");
clockWarning.append(clockText, clockCheck);
byId("scope").after(clockWarning);

async function checkClock() {
  clockCheck.disabled = true;
  try {
    const {frame} = await post("clock", {});
    if (typeof frame !== "string" || !/^0[0-2][0-9a-f]{16}$/.test(frame)) throw new Error("Invalid clock reply");
    const day = at => String(parseInt(frame.slice(at,at+8),16)).replace(/(....)(..)(..)/, "$3/$2/$1");
    const state = frame[1];
    clockText.textContent = state === "0" ? "" : (state === "1" ?
      "The router clock is not set yet (it shows " + day(2) + "). The router gets the time from the internet." :
      "The router date " + day(2) + " is before the newest record " + day(10) + ". Check the router clock.") +
      " New payments and changes are paused. You can still view records and backups.";
    clockWarning.hidden = state === "0";
  } catch {
    if (!csrf) return;
    clockText.textContent = "The router clock could not be checked.";
    clockWarning.hidden = false;
  } finally { clockCheck.disabled = false; }
}
clockCheck.onclick = checkClock;

const sendPost = post;
post = async function clockPost(route, data) {
  try {
    const reply = await sendPost(route, data);
    // Runs after the sign-in handler has stored the new session.
    if (route === "login") {
      clockWarning.hidden = true;
      setTimeout(checkClock);
    }
    return reply;
  } catch (error) {
    if (error.status === 409 && csrf) checkClock();
    throw error;
  }
};
