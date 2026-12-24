// Packaged billing only. Part of the Network page: the owner's own Wi-Fi on the
// management network, without plan or limit. Frames, cards, the dialog and the
// question to keep a change are those of wifi.js.
const homeBlock = document.createElement("div"), homeStatus = node("p", ""), homeList = document.createElement("div");
const homeBands = {2: "2.4 GHz", 5: "5 GHz"};
let homeFirst = null;
const homeAdd = iconButton("plus", "Add personal Wi-Fi", () => editWifi({revision:homeFirst.revision, bands:homeFirst.free, name:"",
  enabled:true, security:1, hasKey:false, isolated:false}, true));

{
  homeBlock.id = "home";
  homeBlock.hidden = true;
  homeStatus.setAttribute("role", "status");
  homeList.className = "nearby-list";
  homeBlock.append(node("h2", "Personal Wi-Fi"), homeStatus, homeList, homeAdd,
    node("p", "For you and your family: internet without a plan or limit, and the way to this panel. It is never billed."));
  wifi.append(homeBlock);
}

async function loadHome(message = "") {
  if (!csrf) return;
  const session = generation;
  try {
    const found = await wifiRows(30, session);
    if (!found) return;
    homeFirst = found.first;
    // Without the gate the part above says so.
    homeBlock.hidden = homeFirst.result === 6;
    homeList.replaceChildren(...found.rows.map(row => wifiCard(row, true)));
    homeAdd.hidden = !homeFirst.free.length;
    homeAdd.disabled = homeFirst.left > 0;
    homeStatus.textContent = message || wifiResults[homeFirst.result];
  } catch {
    if (session !== generation) return;
    homeBlock.hidden = false;
    homeAdd.hidden = true;
    homeList.replaceChildren();
    homeStatus.textContent = "Could not read your personal Wi-Fi.";
  }
}

function closeHome() {
  homeFirst = null;
  homeBlock.hidden = homeAdd.hidden = true;
  homeStatus.textContent = "";
  homeList.replaceChildren();
}
