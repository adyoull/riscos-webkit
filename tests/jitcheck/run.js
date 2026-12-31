// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// Tail calls from one module into another, out to JavaScript, and through a
// table; the caller's own module must be in force afterwards.
function runTail(expected) {
  function un(b) { var s = atob(b), a = new Uint8Array(s.length); for (var i = 0; i < a.length; i++) a[i] = s.charCodeAt(i); return a; }
  var bad = [], checks = 0, got = [], js = { }, throwing = false, grow = 0, A, calls = 0;
  var W = v => typeof v === "bigint" ? BigInt.asIntN(64, v) : v;
  function put(v) { var s = typeof v === "number" ? (v !== v ? "nan" : Object.is(v, -0) ? "-0" : String(v)) : String(v); for (var i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619); h = Math.imul(h ^ 44, 16777619); }
  var h = 0;
  TCC.forEach(function (c, k) { js["f" + k] = function () {
    calls++; if (throwing) throw new Error("x" + k);
    for (var i = 0; i < arguments.length; i++) put(arguments[i]);
    if (grow > 0) { grow--; A.mem.grow(1); }
    var r = c[1].map(function (t, i) { return t === "i64" ? BigInt(h >>> i) * 4294967311n : t === "i32" ? (h >> i) | 0 : t === "f32" ? Math.fround((h >> i) / 8) : (h >> i) / 3; });
    return c[1].length ? c[1].length === 1 ? r[0] : r : undefined;
  }; });
  js.end = function (a, b) { return BigInt.asIntN(64, a * 3n + BigInt(b)); };
  try {
    var b = new WebAssembly.Instance(new WebAssembly.Module(un(TCB))).exports;
    A = new WebAssembly.Instance(new WebAssembly.Module(un(TCA)), { js: js, b: b }).exports; b.tab.set(0, A.ping);
  } catch (e) { return { bad: ["module: " + e], n: TCC.length, checks: 0, got: got }; }
  var vi = [0, 1, -1, 123456789, -2147483648, 77], vl = [0n, 1n, -1n, 0x123456789abcdefn, -0x7000000000000001n, 4294967296n], vf = [0, 1.5, -2.25, 1048576.5, -0.125, 3], vd = [0, 0.1, -1e10, 1e300, 1 / 3, -7];
  var id = 0;
  function check(name, f) { h = 0x811c9dc5 | 0; var why = ""; try { put(f()); } catch (e) { why = String(e); put("threw " + (e instanceof WebAssembly.RuntimeError ? "trap" : e.message)); } put(A.g.value); put(b.g.value); checks++; got.push(h >>> 0); if (expected && expected[id] !== h >>> 0) bad.push(name + " " + why); id++; }
  for (var round = 0; round < 6; round++) TCC.forEach(function (c, k) {
    var args = c[2].map(function (t, i) { var x = (i * 5 + round + k) % 6; return t === "i32" ? vi[x] : t === "f32" ? vf[x] : t === "f64" ? vd[x] : vl[x]; });
    if (round === 3 && k % 40 === 1) grow = 1;
    check(c[0] + " " + k + " round " + round, function () { return A["o" + k].apply(null, args); });
    if (/js/.test(c[0])) { throwing = true;
      check("catch " + k + " round " + round, function () { return A["x" + k].apply(null, args); });
      check("throw " + k + " round " + round, function () { return A["o" + k].apply(null, args); });
      throwing = false; }
  });
  [0, 1, 2, 3, 10, 1001, 200000].forEach(function (n) { check("chain " + n, function () { return A.chain(n); }); check("chainjs " + n, function () { return A.chainjs(n); }); });
  return { bad: bad, n: TCC.length, checks: checks, got: got };
}
