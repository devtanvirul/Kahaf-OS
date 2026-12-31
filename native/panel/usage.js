// Loaded only in the isolated report build, after transport.js.
const directoryBody = panelBody;
panelBody = function reportBody(route, data) {
  if (route === "quote") return [data.owner, data.value, data.unit, data.basis].join(",");
  if (route === "billing") return data.owner + "," + data.before;
  if (route !== "usage" && route !== "usage-chart") return directoryBody(route, data);
  return [data.kind, data.owner, data.device, data.period, -data.offset, data.next].join(",");
};
