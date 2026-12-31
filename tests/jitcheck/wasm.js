// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// WebAssembly numeric and memory operations, each a function of its own
var WOPS = (function () {
  var I = 127, L = 126, F = 125, D = 124, r = [];
  function rng(a, b, params, res, n) { for (var o = a; o <= b; o++) r.push({ name: n + "." + o.toString(16), params, res, code: [o] }); }
  rng(0x45, 0x45, [I], I, "i32eqz"); rng(0x46, 0x4f, [I, I], I, "i32cmp"); rng(0x50, 0x50, [L], I, "i64eqz"); rng(0x51, 0x5a, [L, L], I, "i64cmp");
  rng(0x5b, 0x60, [F, F], I, "f32cmp"); rng(0x61, 0x66, [D, D], I, "f64cmp"); rng(0x67, 0x69, [I], I, "i32un"); rng(0x6a, 0x78, [I, I], I, "i32bin");
  rng(0x79, 0x7b, [L], L, "i64un"); rng(0x7c, 0x8a, [L, L], L, "i64bin"); rng(0x8b, 0x91, [F], F, "f32un"); rng(0x92, 0x98, [F, F], F, "f32bin");
  rng(0x99, 0x9f, [D], D, "f64un"); rng(0xa0, 0xa6, [D, D], D, "f64bin"); rng(0xa7, 0xa7, [L], I, "wrap");
  rng(0xa8, 0xa9, [F], I, "i32trf32"); rng(0xaa, 0xab, [D], I, "i32trf64"); rng(0xac, 0xad, [I], L, "i64ext"); rng(0xae, 0xaf, [F], L, "i64trf32"); rng(0xb0, 0xb1, [D], L, "i64trf64");
  rng(0xb2, 0xb3, [I], F, "f32i32"); rng(0xb4, 0xb5, [L], F, "f32i64"); rng(0xb6, 0xb6, [D], F, "demote"); rng(0xb7, 0xb8, [I], D, "f64i32"); rng(0xb9, 0xba, [L], D, "f64i64"); rng(0xbb, 0xbb, [F], D, "promote");
  rng(0xbc, 0xbc, [F], I, "rei32"); rng(0xbd, 0xbd, [D], L, "rei64"); rng(0xbe, 0xbe, [I], F, "ref32"); rng(0xbf, 0xbf, [L], D, "ref64"); rng(0xc0, 0xc1, [I], I, "i32sx"); rng(0xc2, 0xc4, [L], L, "i64sx");
  for (var k = 0; k < 8; k++) r.push({ name: "sat" + k, params: [[F, F, D, D][k & 3]], res: k < 4 ? I : L, code: [0xfc, k] });
  // store then load, at an odd address too
  [[I, 0x36, 0x28], [L, 0x37, 0x29], [F, 0x38, 0x2a], [D, 0x39, 0x2b], [I, 0x3a, 0x2c], [I, 0x3a, 0x2d], [I, 0x3b, 0x2e], [I, 0x3b, 0x2f], [L, 0x3c, 0x30], [L, 0x3c, 0x31], [L, 0x3d, 0x32], [L, 0x3d, 0x33], [L, 0x3e, 0x34], [L, 0x3e, 0x35]].forEach(function (m) {
    [0, 1, 7].forEach(function (off) { r.push({ name: "mem" + m[2].toString(16) + "+" + off, params: [m[0]], res: m[0], raw: [0x41, 16, 0x20, 0, m[1], 0, off, 0x41, 16, m[2], 0, off] }); });
  });
  [I, L, F, D].forEach(function (ty, n) { r.push({ name: "select" + n, params: [ty, ty], res: ty, raw: [0x20, 0, 0x20, 1, 0x20, 0, 0x20, 1, [0x4a, 0x55, 0x5e, 0x64][n], 0x1b] }); });
  // a loop with a 64-bit sum: s = sum(i*a + b), 100 times; and a br_table
  r.push({ name: "loop", params: [L, L], res: L, locals: [[1, L], [1, I]], raw: [3, 0x40, 0x20, 2, 0x20, 0, 0x20, 3, 0xac, 0x7e, 0x20, 1, 0x7c, 0x7c, 0x21, 2, 0x20, 3, 0x41, 1, 0x6a, 0x22, 3, 0x41, 0xe4, 0, 0x48, 0x0d, 0, 0x0b, 0x20, 2] });
  r.push({ name: "brtable", params: [I], res: I, raw: [2, 0x40, 2, 0x40, 2, 0x40, 0x20, 0, 0x0e, 2, 0, 1, 2, 0x0b, 0x41, 10, 0x0f, 0x0b, 0x41, 20, 0x0f, 0x0b, 0x41, 30] });
  r.push({ name: "grow", params: [I], res: I, raw: [0x20, 0, 0x41, 1, 0x71, 0x40, 0, 0x1a, 0x3f, 0, 0x41, 0, 0x4a] });
  r.push({ name: "fillcopy", params: [I], res: I, raw: [0x41, 0xc0, 0, 0x20, 0, 0x41, 9, 0xfc, 11, 0, 0x41, 0xd1, 0, 0x41, 0xc3, 0, 0x41, 5, 0xfc, 10, 0, 0, 0x41, 0xd2, 0, 0x28, 0, 0] });
  // 6 doubles and 4 i64s live across a call to itself-free arithmetic: spills
  r.push({ name: "manyf64", params: [D, D], res: D, raw: (function () { var c = []; for (var i = 0; i < 18; i++) c.push(0x20, i & 1, 0x20, 0, 0xa0); for (i = 0; i < 17; i++) c.push([0xa0, 0xa1, 0xa2][i % 3]); return c })() });
  r.push({ name: "manyi64", params: [L, L], res: L, raw: (function () { var c = []; for (var i = 0; i < 12; i++) c.push(0x20, i & 1, 0x20, 0, 0x7c); for (i = 0; i < 11; i++) c.push([0x7c, 0x7d, 0x7e, 0x85][i % 4]); return c })() });
  // branches and values from an i64 compare with a constant on either side
  function sl(n) { var a = [], b; n = BigInt(n); for (;;) { b = Number(n & 127n); n >>= 7n; if ((n === 0n && !(b & 64)) || (n === -1n && (b & 64))) { a.push(b); return a } a.push(b | 128) } }
  [0n, 1n, -1n, 1n << 32n, -(1n << 63n)].forEach(function (k) {
    for (var op = 0x51; op <= 0x5a; op++) [[0x20, 0, 0x42, ...sl(k), op], [0x42, ...sl(k), 0x20, 0, op]].forEach(function (c, side) {
      r.push({ name: "if" + side + " " + op.toString(16) + " " + k, params: [L], res: I, raw: [...c, 4, I, 0x41, 1, 5, 0x41, 2, 0x0b] });
      r.push({ name: "brif" + side + " " + op.toString(16) + " " + k, params: [L], res: I, raw: [2, 0x40, ...c, 0x0d, 0, 0x41, 1, 0x0f, 0x0b, 0x41, 2] });
      r.push({ name: "val" + side + " " + op.toString(16) + " " + k, params: [L], res: I, raw: c });
      r.push({ name: "sel" + side + " " + op.toString(16) + " " + k, params: [L, L], res: L, raw: [0x20, 0, 0x20, 1, ...c, 0x1b] });
    });
  });
  // the same for i32, f32 and f64 against 0
  for (var o2 = 0x46; o2 <= 0x4f; o2++) r.push({ name: "if32 " + o2.toString(16), params: [I], res: I, raw: [0x20, 0, 0x41, 0, o2, 4, I, 0x41, 1, 5, 0x41, 2, 0x0b] }, { name: "if32r " + o2.toString(16), params: [I], res: I, raw: [0x41, 0, 0x20, 0, o2, 4, I, 0x41, 1, 5, 0x41, 2, 0x0b] });
  for (o2 = 0; o2 < 6; o2++) r.push({ name: "iff32 " + o2, params: [F, F], res: I, raw: [0x20, 0, 0x20, 1, 0x5b + o2, 4, I, 0x41, 1, 5, 0x41, 2, 0x0b] }, { name: "iff64 " + o2, params: [D, D], res: I, raw: [0x20, 0, 0x20, 1, 0x61 + o2, 4, I, 0x41, 1, 5, 0x41, 2, 0x0b] });
  // select: a constant on one side or both, temporaries, and references
  var big = [0x42, ...sl(0x123456789abcdefn)], neg = [0x42, ...sl(-5n)], add = [0x20, 0, 0x20, 1, 0x7c], sub = [0x20, 0, 0x20, 1, 0x7d], cond = [0x20, 0, 0x20, 1, 0x53];
  [[big, [0x20, 1]], [[0x20, 0], big], [big, neg], [add, sub], [add, big], [neg, sub], [add, [0x20, 0]], [[0x20, 1], [0x20, 1]]].forEach(function (p, n) { r.push({ name: "seli64 " + n, params: [L, L], res: L, raw: [...p[0], ...p[1], ...cond, 0x1b, 0x20, 0, 0x85] }); });
  var R = 0x6f;
  r.push({ name: "selref null", params: [I, R], res: R, raw: [0x20, 1, 0xd0, R, 0x20, 0, 0x1c, 1, R] });
  r.push({ name: "selref null2", params: [I, R], res: R, raw: [0xd0, R, 0x20, 1, 0x20, 0, 0x1c, 1, R] });
  r.push({ name: "selref a", params: [R, R], res: R, raw: [0x20, 0, 0x20, 1, 0x20, 0, 0xd1, 0x1c, 1, R] });
  r.push({ name: "selref b", params: [R, R], res: R, raw: [0x20, 0, 0x20, 1, 0x20, 0, 0xd1, 0x45, 0x1c, 1, R] });
  // calls: 64-bit arguments and results, with 64-bit values alive across them
  var at = {}; r.forEach(function (o, i) { at[o.name] = i; });
  [["i64bin.7e", L], ["i64bin.7c", L], ["manyi64", L], ["loop", L]].forEach(function (c) { r.push({ name: "call " + c[0], params: [L, L], res: L, raw: [0x20, 0, 0x20, 1, 0x7d, 0x20, 0, 0x20, 1, 0x10, ...wleb(at[c[0]]), 0x20, 1, 0x20, 0, 0x10, ...wleb(at[c[0]]), 0x85, 0x7c] }); });
  r.push({ name: "call f64", params: [D, D], res: D, raw: [0x20, 0, 0x20, 1, 0xa1, 0x20, 0, 0x20, 1, 0x10, ...wleb(at["manyf64"]), 0xa0] });
  return r;
})();
function wleb(n) { var a = []; do { var b = n & 127; n >>>= 7; a.push(n ? b | 128 : b); } while (n); return a; }
function wmodule() {
  function sec(id, body) { return [id].concat(wleb(body.length), body); }
  function vec(xs) { return wleb(xs.length).concat.apply(wleb(xs.length), xs); }
  function str(s) { return wleb(s.length).concat(s.split("").map(c => c.charCodeAt(0))); }
  var types = [], funcs = [], exps = [[...str("m"), 2, 0]], codes = [];
  WOPS.forEach(function (o, i) {
    types.push([0x60, ...wleb(o.params.length), ...o.params, 1, o.res]); funcs.push(wleb(i)); exps.push([...str("f" + i), 0, ...wleb(i)]);
    var c = o.raw || [].concat.apply([], o.params.map((_, n) => [0x20, n])).concat(o.code), loc = (o.locals || []).map(l => l), b = [...vec(loc), ...c, 0x0b];
    codes.push([...wleb(b.length), ...b]);
  });
  return new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0, ...sec(1, vec(types)), ...sec(3, vec(funcs)), ...sec(5, [1, 1, 1, 64]), ...sec(7, vec(exps)), ...sec(10, vec(codes))]);
}
var WI = [0, 1, -1, 2, 3, 7, -7, 31, 32, 33, 255, -128, 65535, 0x7fffffff, -0x80000000, 0x12345678, -0x5a5a5a5b];
var WL = WI.map(BigInt).concat([1n << 32n, -(1n << 32n), (1n << 63n) - 1n, -(1n << 63n), 0x123456789abcdefn, -0x123456789abcdefn, 63n, 64n, 0x80000000n, 0xffffffffn, 1n << 53n, (1n << 53n) + 1n, 10000000000n]);
var WD = [0, -0, 1, -1, 0.5, -0.5, 1.5, 2.5, -2.5, 0.1, 1e10, -1e10, 1e20, 1e300, -1e300, 1e-300, NaN, Infinity, -Infinity, 2147483647, 2147483648, -2147483648, -2147483649, 4294967295, 4294967296, 9223372036854775807, -9223372036854775808, 18446744073709551615, 3.9999, -0.9999, 16777217];
function wrun(f, o) {
  var h = 0x811c9dc5, dom = o.params.map(p => p == 127 ? WI : p == 126 ? WL : WD), n = 0, detail = [];
  function put(v) { var s = typeof v === "number" ? (Object.is(v, -0) ? "-0" : v !== v ? "nan" : String(v)) : String(v); for (var i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619); h = Math.imul(h ^ 44, 16777619); n++; detail.push(s); }
  for (var a of dom[0]) { if (dom[1]) for (var b of dom[1]) { try { put(f(a, b)) } catch (e) { put("trap") } } else { try { put(f(a)) } catch (e) { put("trap") } } }
  return { h: h >>> 0, n, detail };
}
function runWasm(expected) {
  var bad = [], checks = 0, x;
  try { x = new WebAssembly.Instance(new WebAssembly.Module(wmodule())).exports; } catch (e) { return { bad: ["module: " + e], n: WOPS.length, checks: 0 }; }
  WOPS.forEach(function (o, i) {
    for (var round = 0; round < 3; round++) { var r = wrun(x["f" + i], o); checks += r.n; if (r.h !== expected[i]) { bad.push(o.name + " round " + round + ": " + r.detail.slice(0, 14).join(" ")); break; } }
  });
  return { bad, n: WOPS.length, checks };
}
