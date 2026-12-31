// Copyright (C) 2026 Andrew Youll. BSD-2-Clause: see LICENSE.
// rxone: pattern ONLY of rxfuzz's run (same strings), with pattern and flags
// from VARIANTS[V] ("-" keeps them); marks each step. jsc rxone -- SEED COUNT ONLY V
// Differential regexp test: the same generated patterns and strings give
// the same results with the regexp JIT on and off. Prints one hash per
// block of 100 patterns (compare two runs' output), then a total.
// Usage: jsc rxfuzz -- SEED COUNT [VERBOSEBLOCK [FROM]]; VERBOSEBLOCK -2 prints
// each pattern (from FROM on) before trying it, to find one that crashes
var args = typeof arguments !== "undefined" ? arguments : [];
var seed = (args[0] | 0) || 12345, count = (args[1] | 0) || 3000, verbose = -1, from = 0;
var VARIANTS = [
  ["-", "-"],
  ["(?<n600>[\u00e0-\u00ff])", "imsuyd"], ["(?<n600>[\u00e0-\u00ff])", "gimsyd"],
  ["(?<n600>[\u00e0-\u00ff])", "gmsuyd"], ["(?<n600>[\u00e0-\u00ff])", "gimsud"],
  ["(?<n600>[\u00e0-\u00ff])", "gimsuy"], ["([\u00e0-\u00ff])", "gimsuyd"],
  ["[\u00e0-\u00ff]", "gimsuyd"], ["[\u00e0-\u00ff]", "iu"], ["[\u00e0-\u00ff]", "i"],
  ["[\u00e0-\u00ff]", "u"], ["[\u00e0-\u00ff]", ""], ["(?<n600>[a-z])", "gimsuyd"],
  ["(?<n600>[\u00e0-\u00ff])", ""], ["[\u00e0-\u00ff]", "y"], ["[\u00e0-\u00ff]", "iy"],
  ["[\u00e0-\u00ff]", "uy"], ["[\u00e0-\u00ff]", "iuy"], ["[\u00e0-\u00ff]", "d"], ["[\u00e0-\u00ff]", "id"]
];
var only = args[2] | 0, vsel = VARIANTS[args[3] | 0], osrc = vsel[0], oflags = vsel[1];
function mark(t) { print("M " + t); }
function rnd() { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed; }
function pick(a) { return a[rnd() % a.length]; }
var chars = ["a", "b", "c", "A", "B", "x", "y", "z", "0", "1", "9", " ", "-", "_", ".", "\n", "é", "ß", "İ", "K", "😀", "à"];
var atoms = ["a", "b", "c", "x", "[abc]", "[^ab]", "[a-z]", "[A-Z0-9]", "\\d", "\\D", "\\w", "\\W", "\\s", "\\S", ".", "\\b", "\\B", "^", "$", "é", "ß", "\\.", "-", "[\\s\\S]", "\\u0130", "[à-ÿ]", "k"];
function gen(d) {
  var n = 1 + rnd() % 4, s = "";
  for (var i = 0; i < n; i++) {
    var r = rnd() % 20, t;
    if (d < 3 && r < 3) t = "(" + gen(d + 1) + ")";
    else if (d < 3 && r < 4) t = "(?:" + gen(d + 1) + ")";
    else if (d < 3 && r < 5) t = "(?<n" + (rnd() % 1000) + ">" + gen(d + 1) + ")";
    else if (d < 3 && r < 6) t = "(?=" + gen(d + 1) + ")";
    else if (d < 3 && r < 7) t = "(?!" + gen(d + 1) + ")";
    else if (d < 3 && r < 8) t = "(?<=" + gen(d + 1) + ")";
    else if (d < 3 && r < 9) t = "(?<!" + gen(d + 1) + ")";
    else if (d < 3 && r < 10) t = gen(d + 1) + "|" + gen(d + 1);
    else if (r < 11) t = "\\" + (1 + rnd() % 2);
    else t = pick(atoms);
    if (t !== "^" && t !== "$" && t !== "\\b" && t !== "\\B" && rnd() % 3 == 0)
      t += pick(["*", "+", "?", "{2}", "{1,3}", "{0,}", "*?", "+?", "??", "{1,2}?"]);
    s += t;
  }
  return s;
}
function str() { var n = rnd() % 24, s = ""; for (var i = 0; i < n; i++) s += pick(chars); return s; }
function h(s) { var x = 0; for (var i = 0; i < s.length; i++) x = (x * 31 + s.charCodeAt(i)) | 0; return x; }
var total = 0, block = 0, bh = 0, made = 0, bad = 0;
for (var k = 0; k < count; k++) {
  var src = gen(0), flags = "";
  ["g", "i", "m", "s", "u", "y", "d"].forEach(function (f) { if (rnd() % 4 == 0) flags += f; });
  if (k !== only) { /* keep the generator in step: same strings as rxfuzz */
    if (true) { try { re = new RegExp(src, flags); } catch (e) { /* re stays the last one, as in rxfuzz */ }
      if (re) for (var j = 0; j < 12; j++) { var s0 = str(); if (rnd() % 4 == 0) s0 = s0; } }
    continue; }
  if (osrc !== undefined && osrc !== "-") src = osrc;
  if (oflags !== "-") flags = oflags;
  print("T " + k + " /" + src + "/" + flags);
  var re, out = "";
  try { re = new RegExp(src, flags); made++; } catch (e) { out = "E"; bad++; }
  if (re) {
    for (var j = 0; j < 12; j++) {
      var s = str(); if (rnd() % 4 == 0) s = s + s + s + s;
      mark(j + " exec " + JSON.stringify(s));
      try {
        re.lastIndex = 0;
        var m = re.exec(s);
        out += m ? JSON.stringify([m.index, m.slice(), m.groups || null, m.indices ? m.indices.slice() : null]) : "n";
        mark(j + " replace"); out += "|" + s.replace(re, "<$&>").length ; mark(j + " split"); out += "|" + JSON.stringify(s.split(re)).length;
        mark(j + " test"); re.lastIndex = 0; out += "|" + re.test(s);
        mark(j + " match"); if (flags.indexOf("g") >= 0) { var all = s.match(re); out += "|" + (all ? all.join(",") : "-"); }
      } catch (e) { out += "X" + e.name; }
    }
  }
  var v = h(src + "/" + flags + "=" + out);
  if (block === verbose) print("P " + k + " /" + src + "/" + flags + " " + v);
  bh = (bh * 33 + v) | 0; total = (total * 33 + v) | 0;
  if ((k + 1) % 100 == 0) { print("B " + block + " " + bh); block++; bh = 0; }
}
print("DONE " + JSON.stringify(out).length); print("RXFUZZ made " + made + " invalid " + bad + " total " + total);
