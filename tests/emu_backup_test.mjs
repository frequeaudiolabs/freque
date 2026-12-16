// SPDX-License-Identifier: GPL-3.0-only
// The emulator's archive through web/fm1backup.js: out of one instance, into a fresh one, and the same again.
//   cc -O1 -w -Ibuild/gen -Ifirmware/src -o build/bkpipe tests/emu_backup_pipe.c -lm && node tests/emu_backup_test.mjs
import { spawn } from "node:child_process";
import { createInterface } from "node:readline";
import { captureBackup, restoreBackup, BACKUP_IDS } from "../web/fm1backup.js";
function emu() {
  const p = spawn("build/bkpipe"), q = [];
  createInterface({ input: p.stdout }).on("line", (l) => q.shift()(l.trim() ? l.trim().split(" ").map(Number) : []));
  const ask = (s) => new Promise((r) => { q.push(r); p.stdin.write(s + "\n"); });
  return { ask, request: ([cmd, args]) => ask([cmd, ...args].join(" ")), end: () => p.stdin.end() };
}
const only = BACKUP_IDS.filter((id) => id !== 1 && id < 32);
const a = emu(), b = emu();
await a.ask("S");
const one = await captureBackup(a.request, "t");
const empty = await captureBackup(b.request, "t");
await restoreBackup(b.request, one, () => {}, only);
const two = await captureBackup(b.request, "t");
const diff = only.filter((id) => { const f = (x) => x.objects.find((o) => o.id === id).data; return f(one) !== f(two); });
const changed = only.filter((id) => { const f = (x) => x.objects.find((o) => o.id === id).data; return f(one) !== f(empty); });
console.log("sizes", one.objects.filter((o) => o.size).map((o) => `${o.id}:${o.size}`).join(" "));
console.log("carried", changed.join(" "), "| differs after restore:", diff.join(" ") || "none");
// and again and again on top of a song: every pattern of the file intact. The firmware may keep the outgoing tracks'
// steps in free pattern places (bank_restore): those must not pile up
const recs = (x) => only.filter((id) => id >= 16).flatMap((id) => {
  const d = Buffer.from(x.objects.find((o) => o.id === id).data, "base64");
  return [0, 1, 2, 3].map((k) => { const r = d.subarray(k * 888, (k + 1) * 888); return r.some((v) => v) ? r.toString("base64") : null; });
});
const want = recs(one), extra = [];
let lost = 0;
for (let n = 0; n < 4; n++) {
  await restoreBackup(b.request, one, () => {}, only);
  const got = recs(await captureBackup(b.request, "t"));
  lost += want.filter((r, i) => r && r !== got[i]).length;
  extra.push(got.filter((r, i) => r && !want[i]).length);
}
console.log("patterns in the file:", want.filter(Boolean).length, "| lost or changed:", lost, "| extra per round:", extra.join(" "));
a.end(); b.end();
process.exit(diff.length || lost || extra[3] > extra[1] || !changed.length ? 1 : 0);
