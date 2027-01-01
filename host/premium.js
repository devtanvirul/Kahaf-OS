// Packaged billing only, last in the bundle. The accounts by state as one bar
// above the counts. The counts beside it carry the names and the numbers.
const stateBar = block("state-bar");
{
  const render = renderOverview, close = closeOverview;
  const parts = [["active", "Active"], ["grace", "Grace"], ["expired", "Expired"], ["free", "Free"], ["blocked", "Blocked"]];
  stateBar.hidden = true;
  stateBar.setAttribute("aria-hidden", "true");
  overviewTilesBox.before(stateBar);
  renderOverview = status => {
    render(status);
    const counts = parts.map(([key, name]) => [key, name, Number(overviewTiles.get(key).textContent) || 0]).filter(([, , count]) => count);
    stateBar.hidden = !counts.length;
    stateBar.replaceChildren(...counts.map(([key, name, count]) => {
      const part = node("i", "");
      part.className = key;
      part.title = name + " · " + count;
      part.style.flexGrow = count;
      return part;
    }));
  };
  closeOverview = () => { close(); stateBar.hidden = true; stateBar.replaceChildren(); };
}
