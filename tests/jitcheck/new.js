// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// Megamorphic property access, Map and Set for...of, and u/v regular expressions
function runNew(expected) {
  var lastText = "", got = [], bad = [], checks = 0, id = 0;
  var seed = 12345; function rnd(n) { seed = (Math.imul(seed, 1103515245) + 12345) >>> 0; return (seed >>> 8) % n; }
  function hash() { var h = 0x811c9dc5 | 0; return { put: function (v) { var s = typeof v === "symbol" ? "sym" : Object.is(v, -0) ? "-0" : String(v); for (var i = 0; i < s.length; i++) h = Math.imul(h ^ s.charCodeAt(i), 16777619); h = Math.imul(h ^ 44, 16777619); checks++; }, get: function () { return h >>> 0; } }; }
  function test(name, f) { var h = hash(); try { f(h.put); } catch (e) { h.put("threw " + e.name); name += " " + e; } got.push(h.get()); if (expected && expected[id] !== h.get()) bad.push(name + " " + lastText); id++; }

  // ---- property access: 40 shapes, own / inherited / missing / getters, out of line storage
  var S = Symbol("s"), names = ["a", "b", "c", "d", "e", "alpha", "beta", "x1", "y2", "zz"];
  function shapes(n, extra) {
    var out = [];
    for (var i = 0; i < n; i++) {
      var proto = i % 3 === 0 ? Object.prototype : { inherited: i, common: "p" + i, a: -i }, o = Object.create(proto);
      for (var j = 0; j <= i % 23; j++) o["pad" + i + "_" + j] = j + 0.5;
      names.forEach(function (k, m) { if ((i + m) % 4) o[k] = (m & 1) ? i * m + 0.25 : (m & 2) ? k + i : i * 1000 + m; });
      if (i % 5) o[S] = i; if (i % 7 === 0) delete o.c; if (i % 11 === 0) { delete o["pad" + i + "_0"]; o.late = i; }
      if (extra) extra(o, i); out.push(o);
    }
    return out;
  }
  ["a", "b", "zz", "common", "inherited", "nothing", "late", "toString", "alpha"].forEach(function (k) {
    var get = new Function("o", "return o." + k), has = new Function("o", "return '" + k + "' in o"), put = new Function("o", "v", "o." + k + " = v; return o." + k);
    test("get " + k, function (p) { var os = shapes(40); for (var r = 0; r < 60; r++) for (var i = 0; i < 40; i++) { var v = get(os[i]); p(typeof v === "function" ? "fn" : v); } p(get("text") === undefined); p(typeof get(5)); });
    test("in " + k, function (p) { var os = shapes(40); for (var r = 0; r < 60; r++) for (var i = 0; i < 40; i++) p(has(os[i])); });
    test("put " + k, function (p) { for (var r = 0; r < 25; r++) { var os = shapes(40); for (var i = 0; i < 40; i++) { p(put(os[i], i + r)); p(put(os[i], "s" + i)); p(Object.keys(os[i]).length); p(os[i].hasOwnProperty(k)); } } });
  });
  test("get by val", function (p) { function g(o, k) { return o[k]; } var os = shapes(40), ks = names.concat(["common", "none", S, "inherited"]); for (var r = 0; r < 12; r++) for (var i = 0; i < 40; i++) for (var j = 0; j < ks.length; j++) p(g(os[i], ks[j])); p(g(os[3], "al" + "pha".slice(0))); p(g([1, 2, 3], 1)); p(g("abc", 1)); p(g(os[1], ["a"])); });
  test("in by val", function (p) { function g(o, k) { return k in o; } var os = shapes(40), ks = names.concat(["common", "none", S]); for (var r = 0; r < 12; r++) for (var i = 0; i < 40; i++) for (var j = 0; j < ks.length; j++) p(g(os[i], ks[j])); p(g([1, 2], 1)); p(g([1, 2], 5)); });
  test("put by val", function (p) { function s(o, k, v) { o[k] = v; } for (var r = 0; r < 10; r++) { var os = shapes(40); for (var i = 0; i < 40; i++) for (var j = 0; j < names.length; j++) { s(os[i], names[j], r * i + j + (j & 1 ? 0.5 : 0)); p(os[i][names[j]]); } os.forEach(function (o) { p(Object.keys(o).join()); }); } });
  test("changes seen", function (p) { function g(o) { return o.a; } function n(o) { return "gone" in o; } var os = shapes(40), P = { gone: 1 }; for (var r = 0; r < 60; r++) { for (var i = 0; i < 40; i++) { p(g(os[i])); p(n(os[i])); } if (r === 20) Object.prototype.gone = 1; if (r === 30) delete Object.prototype.gone; if (r === 35) os.forEach(function (o, i) { if (i & 1) delete o.a; }); if (r === 40) os.forEach(function (o, i) { if (i % 4 === 1) Object.setPrototypeOf(o, { a: "new" + i }); }); if (r === 45) os.forEach(function (o, i) { if (i % 4 === 2) Object.defineProperty(o, "a", { get: function () { return "got" + i; }, configurable: true }); }); if (r === 50) os.forEach(function (o, i) { if (i % 4 === 3) Object.getPrototypeOf(o).a = "up" + i; }); if (r === 50) delete Object.prototype.a; } });
  test("getters", function (p) { function g(o) { return o.gt; } var os = shapes(40, function (o, i) { Object.defineProperty(o, "gt", { get: function () { return this.pad ? 1 : i + "g"; }, configurable: true }); }); for (var r = 0; r < 60; r++) for (var i = 0; i < 40; i++) p(g(os[i])); });
  test("frozen and read-only", function (p) { "use strict"; function s(o, v) { o.a = v; return o.a; } var os = shapes(40, function (o, i) { if (i % 6 === 1) Object.freeze(o); if (i % 6 === 2) Object.defineProperty(o, "a", { value: "ro", writable: false }); if (i % 6 === 3) Object.defineProperty(Object.getPrototypeOf(o) === Object.prototype ? o : Object.getPrototypeOf(o), "a", { set: function (v) { this.hidden = v; }, get: function () { return this.hidden; }, configurable: true }); }); for (var r = 0; r < 50; r++) for (var i = 0; i < 40; i++) { try { p(s(os[i], r + i)); } catch (e) { p(e.name); } } });
  test("many shapes", function (p) { function g(o) { return o.k; } function s(o, v) { o.k = v; } for (var r = 0; r < 3; r++) for (var i = 0; i < 3000; i++) { var o = {}; o["q" + i] = 1; if (i & 1) o.k = i; p(g(o)); s(o, i + 0.5); p(g(o)); } });

  // ---- Map and Set for...of
  function sumKeys(m) { var t = 0; for (var k of m.keys()) t += typeof k === "number" ? k : String(k).length; return t; }
  function sumVals(m) { var t = ""; for (var v of m.values()) t = (t + v).slice(-40); return t; }
  function pairs(m) { var t = 0; for (var e of m) t = (Math.imul(t, 31) + String(e[0]).length + (+e[1] || 7)) | 0; return t; }
  function pairs2(m) { var t = 0; for (var [k, v] of m.entries()) t = (Math.imul(t, 31) + String(k).length + (+v || 7)) | 0; return t; }
  function setSum(s) { var t = 0; for (var x of s) t = (t * 3 + (+x || 5)) % 1000003; return t; }
  function setPairs(s) { var t = 0; for (var [a, b] of s.entries()) t += a === b ? 1 : 1000; return t; }
  function brk(m) { var n = 0; for (var [k] of m) { if (++n > 3) break; } return n; }
  test("maps", function (p) {
    var ms = [new Map(), new Map([[1, 2]]), new Map([["a", 1], [NaN, 2], [0, 3], [undefined, 4], [null, 5], [S.toString(), 6]])], big = new Map(), i;
    for (i = 0; i < 300; i++) big.set(i % 3 ? i : "k" + i, i % 2 ? i * 1.5 : i); for (i = 0; i < 300; i += 7) big.delete(i % 3 ? i : "k" + i); ms.push(big);
    for (var r = 0; r < 800; r++) ms.forEach(function (m) { p(sumKeys(m)); p(sumVals(m)); p(pairs(m)); p(pairs2(m)); p(brk(m)); });
  });
  test("sets", function (p) { var ss = [new Set(), new Set([5]), new Set("hello world"), new Set([1.5, "x", null, undefined, NaN, -0, true])], big = new Set(), i; for (i = 0; i < 500; i++) big.add(i * 0.5); for (i = 0; i < 500; i += 3) big.delete(i * 0.5); ss.push(big); for (var r = 0; r < 800; r++) ss.forEach(function (s) { p(setSum(s)); p(setPairs(s)); }); });
  test("changed while iterating", function (p) {
    function grow(m) { var seen = []; for (var [k, v] of m) { seen.push(k); if (k < 60) m.set(k + 20, v + 1); if (k % 5 === 0) m.delete(k); if (k === 33) m.delete(34); } return seen.join(); }
    function clr(s) { var n = 0; for (var x of s) { n += x; if (x === 7) { s.clear(); s.add(100); s.add(200); } } return n; }
    for (var r = 0; r < 300; r++) { var m = new Map(), s = new Set(); for (var i = 0; i < 30; i++) { m.set(i, i); s.add(i); } p(grow(m)); p(m.size); p(clr(s)); p(s.size); }
  });
  test("iterator kept open", function (p) { function step(it) { var n = it.next(); return n.done ? "done" : n.value; } for (var r = 0; r < 300; r++) { var m = new Map(), it = m.values(); if (r & 1) m.set(1, "one"); p(step(it)); m.set(2, "two"); p(step(it)); p(step(it)); var s = new Set([1]), si = s[Symbol.iterator](); p(step(si)); s.add(2); p(step(si)); p(step(si)); s.add(3); p(step(si)); } });
  test("mixed", function (p) { function all(c) { var t = ""; for (var x of c) t += x + ";"; return t; } var cs = [new Map([[1, 2], [3, 4]]), new Set([1, "b"]), [1, 2, 3], "str\u{1F600}", new Map([[1, 2]]).keys(), { [Symbol.iterator]: function* () { yield 1; yield "z"; } }]; for (var r = 0; r < 600; r++) for (var i = 0; i < cs.length; i++) p(all(cs[i])); });
  test("react-like", function (p) { function forEachMap(m, f) { m.forEach(f); } for (var r = 0; r < 300; r++) { var m = new Map(), out = []; for (var i = 0; i < 12; i++) m.set("k" + i, { i: i }); forEachMap(m, function (v, k) { out.push(k + v.i); if (v.i % 3 === 0) m.delete(k); }); for (var [k, v] of m) out.push(k + v.i); p(out.join()); } });

  // ---- u and v regular expressions
  var cs = ["a", "b", "z", "A", "\u00e9", "\u00c9", "\u0416", "\u0436", "\u4e2d", "\uffff", "\ud7ff", "\ue000", "\u{1F600}", "\u{1F601}", "\u{1F64F}", "\u{10000}", "\u{10FFFF}", "\u{1D400}", "\ud83d", "\ude00", "\udbff", "\udfff", "\ud800", "\udc00", " ", "\n", "0", "_", "\u2019"];
  function text(n) { var t = ""; while (n--) t += cs[rnd(cs.length)]; return t; }
  function esc(c) { var n = c.codePointAt(0); return rnd(2) || n < 32 ? "\\u{" + n.toString(16) + "}" : c; }
  function atom(d) {
    switch (rnd(d ? 13 : 9)) {
    case 0: case 1: return esc(cs[rnd(cs.length)]);
    case 2: return ".";
    case 3: return "[" + (rnd(3) ? "" : "^") + esc(cs[rnd(12)]) + esc(cs[rnd(cs.length)]) + "]";
    case 4: return "[" + (rnd(3) ? "" : "^") + ["a-z", "\\u{1F600}-\\u{1F64F}", "\\u{10000}-\\u{10FFFF}", "\\u4e00-\\u{1F601}", "\\ud800-\\udbff", "\\udc00-\\udfff", "\\u{1F600}\\u{1F601}", "\\s\\S"][rnd(8)] + "]";
    case 5: return ["\\w", "\\W", "\\d", "\\D", "\\s", "\\S", "\\b", "\\B"][rnd(8)];
    case 6: return ["^", "$"][rnd(2)];
    case 7: return "[\\u{1F600}-\\u{1F64F}]"; case 8: return "[^a]";
    case 9: return "(" + alt(d - 1) + ")"; case 10: return "(?:" + alt(d - 1) + ")"; case 11: return "(?=" + alt(d - 1) + ")"; default: return "(" + alt(d - 1) + ")\\1";
    }
  }
  function quant(a) { if (/^\((?!\?=)/.test(a)) return a + ["", "", "", "?", "{1,2}", "??"][rnd(6)]; if (/^(\^|\$|\\b|\\B|\(\?=)/.test(a)) return a; return a + ["", "", "", "*", "+", "?", "*?", "+?", "{2}", "{1,3}", "??", "{0,2}?"][rnd(12)]; }
  function alt(d) { var t = "", n = 1 + rnd(3); while (n--) t += quant(atom(d)); return rnd(5) ? t : t + "|" + quant(atom(0)); }
  for (var b = 0; b < 60; b++) (function (b) { var list = []; for (var i = 0; i < 50; i++) { var src = alt(2), g = 0; src = src.replace(/\\1/g, function () { return ""; }) === src ? src : src; list.push([src, ["u", "gu", "iu", "su", "mu", "yu", "v", "giu"][rnd(8)], [text(6), text(10), text(16), text(3)]]); }
    list.forEach(function (x) { var first = ""; test("/" + x[0] + "/" + x[1], function (q) { var p = function (v) { if (first.length < 60) first += v + ","; q(v); }; var re; try { re = new RegExp(x[0], x[1]); } catch (e) { p(e.name); return; } x[2].forEach(function (t) { for (var r = 0; r < 3; r++) { re.lastIndex = 0; var m = re.exec(t); if (m) { p(m.index); for (var k = 0; k < m.length; k++) p(m[k]); p(re.lastIndex); } else p("no"); } p(re.test(t)); }); lastText = JSON.stringify(x[2]) + " -> " + JSON.stringify(first); }); }); })(b);
  test("regexp uses", function (p) { var t = "a\u{1F600}b \u{1F601}\u{1F602}x\u2019 caf\u00e9 \u{1D400}\u{1D401} 12"; for (var r = 0; r < 60; r++) { p(t.replace(/[\u{1F600}-\u{1F64F}]/gu, "E")); p(t.match(/./gu).length); p(t.split(/ /u).join("|")); p(t.replace(/(\S)(\s)/gu, "$2$1")); p([...t.matchAll(/[^\x00-\x7f]+/gu)].map(function (m) { return m.index + m[0]; }).join()); p(/^\S+ [^a-z]+x/u.test(t)); p(/\bcaf\u00c9/iu.exec(t).index); } });
  // matches that take no characters, and lastIndex between the halves of a pair
  ["\\B", "\\b", "(?:)", "$|\\B", "^|\\B", "\\B|xyz", "xyz|\\B", "ab|\\B|cde", "abc|\\b", "(\\B)\\1", "(\\B|[\\s\\S]{2})\\1", "(?=\\W)", "(?!\\w)", "(?!^)", "(?<=\\W)", "(?<!\\w)", "a*?\\B", "(?:a|)\\B", "a?$", "\\B(?=.)", ".??\\B", "(.??)\\B\\1", "[^a]*?$", "(?=(.))\\B", "x{0}\\B", "\\B\\B", "$", "z|$"].forEach(function (src) {
    ["u", "gu", "yu", "giu", "gv", "gmu", "gyu", "g"].forEach(function (f) { test("empty /" + src + "/" + f, function (p) {
      for (var i = 0; i < 12; i++) { var t = text(1 + rnd(9)), re = new RegExp(src, f); lastText = JSON.stringify(t);
        for (var li = 0; li <= t.length; li++) if (!/y/.test(f) || !/[\ud800-\udbff]$/.test(t.slice(0, li)) || !/^[\udc00-\udfff]/.test(t.slice(li))) for (var r = 0; r < 2; r++) { re.lastIndex = li; var m = re.exec(t); p(m ? m.index + "," + m.join() : "no"); p(re.lastIndex); re.lastIndex = li; p(re.test(t)); p(re.lastIndex); }
        if (/g/.test(f) && !/y/.test(f)) { re.lastIndex = 0; for (var n = 0, m; n < 40 && (m = re.exec(t)); n++) { p(m.index); if (m.index === re.lastIndex) re.lastIndex++; } p(n); }
        re.lastIndex = 0; p(t.replace(re, "<$&>")); p(t.search(re)); p(t.split(re).join("|")); if (/g/.test(f)) { p((t.match(re) || []).length); p([...t.matchAll(re)].map(function (m) { return m.index; }).join()); } }
    }); });
  });
  return { bad: bad, n: got.length, checks: checks, got: got };
}
