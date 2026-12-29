// Shortens the scripts named after it, in place. Names at the top level stay,
// because later files of the panel replace functions of earlier ones.
import fs from "node:fs";
import vm from "node:vm";
import {minify} from "terser";
for (const file of process.argv.slice(2)) {
  const {code} = await minify(fs.readFileSync(file, "utf8"), {ecma:2020, compress:{passes:2, toplevel:false},
    mangle:{toplevel:false}, format:{comments:false}});
  new vm.Script(code, {filename:file});
  fs.writeFileSync(file, code + "\n");
}
