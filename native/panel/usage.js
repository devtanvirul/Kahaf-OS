// Loaded only in the isolated report build, after transport.js.
const directoryBody = panelBody;
panelBody = function reportBody(route, data) {
  if (route !== "usage") return directoryBody(route, data);
  return [data.kind, data.owner, data.device, data.period, -data.offset, data.next].join(",");
};
