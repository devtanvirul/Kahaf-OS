// Packaged billing only. The daily chart in two-hour parts, from the measured
// hours that the collector keeps for eight days. Returns nothing when the
// router has none for that day, so the caller shows the daily total instead.
async function usageHours(owner, back, day) {
  if (back > 7) return null;
  let frame;
  try {
    ({frame} = await post("usage-hours", {frame:BigInt(owner).toString(16).padStart(16, "0") + back.toString(16).padStart(2, "0")}));
  } catch (error) {
    if (error.status === 404 || error.status === 400) return null;
    throw error;
  }
  if (typeof frame !== "string" || !/^[0-9a-f]{396}$/.test(frame)) throw new Error("Invalid hours");
  const at = (from, size) => BigInt("0x" + frame.slice(2 * from, 2 * (from + size)));
  const counted = Number(at(4, 2));
  // Midnight can pass between the two requests.
  if (Number(at(0, 4)) !== day.first || !counted) return null;
  const local = new Date(Date.now() + 21600000), today = Number(local.toISOString().slice(0, 10).replaceAll("-", ""));
  const name = hour => (hour % 12 || 12) + (hour % 24 < 12 ? " AM" : " PM");
  let sum = 0n;
  const rows = Array.from({length:12}, (_, i) => {
    const up = at(6 + 16 * i, 8), down = at(14 + 16 * i, 8);
    sum += up + down;
    return {recorded:counted >> i & 1, elapsed:day.first < today || 2 * i <= local.getUTCHours() ? 1 : 0,
      up:up.toString(), down:down.toString(), total:(up + down).toString(),
      label:name(2 * i) + " – " + name(2 * i + 2), short:(2 * i % 12 || 12) + (i < 6 ? "a" : "p")};
  });
  const chart = trafficChart(rows, 4, false), rest = BigInt(day.total) - sum;
  chart.append(node("p", "Two-hour parts, Dhaka time. Saved every half hour" +
    (rest > 0n ? ", so " + usageGB(rest) + " of this day is not in a part." : ".")));
  return chart;
}
