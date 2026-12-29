// Compiles preview/pages.c and lets it write the customer pages into a folder.
// Needs a C compiler and SQLite, runs offline.
import path from "node:path";
import {execFileSync} from "node:child_process";
const c = (folder, names) => names.split(" ").map(name => folder + "/" + name + ".c");
export function drawPages(folder, ...what) {
  const program = path.join(folder, "pages");
  execFileSync(process.env.CC || "cc", ["-std=c11", "-D_DEFAULT_SOURCE", "-O1", ...c("backend", "billing storage registry"),
    ...c("policy", "leases portal portal_page portal_settings payment_note payqr claims words samples"), "preview/pages.c",
    process.env.SQLITE_LIB || "-lsqlite3", "-o", program], {cwd:path.join(import.meta.dirname, ".."), stdio:"inherit"});
  execFileSync(program, [folder, ...what]);
}
