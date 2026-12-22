"use strict";
function panelBody(route, data) {
  switch (route) {
    case "login": return data.password;
    case "logout": case "status": return "-";
    case "customers": return data.after;
    case "devices": return data.owner + "," + data.after;
    default: throw new Error("Unsupported operation");
  }
}
