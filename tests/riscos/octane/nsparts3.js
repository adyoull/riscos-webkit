// nsparts3: what project()'s own call to lin_solve costs. Two copies of the
// solver: A as written, B with project's "lin_solve(0, p, div, 1, 4 );" removed.
// A - B is that call; lin_solve called from here is timed too.
load('base');
load('navier-stokes');
var parts = 'this.parts = { lin_solve: lin_solve, project: project, arrays: function () { return [dens, dens_prev, u, u_prev, v, v_prev]; } };\n this.setResolution(64, 64);';
var srcA = FluidField.toString().replace('this.setResolution(64, 64);', parts);
var srcB = srcA.replace('lin_solve(0, p, div, 1, 4 );', '/* removed */');
if (srcB == srcA) throw new Error('call not found');
var FA = eval('(' + srcA + ')'), FB = eval('(' + srcB + ')');
function make(F) {
  var s = new F(null);
  s.setResolution(128, 128); s.setIterations(20);
  s.setDisplayFunction(function () {}); s.setUICallback(prepareFrame); s.reset();
  for (var i = 0; i < 30; i++) s.update();
  return s;
}
var A = make(FA), B = make(FB);
var pa = A.parts, aa = pa.arrays(), pb = B.parts, ab = pb.arrays();
function t(name, n, f) {
  var s = Date.now();
  for (var i = 0; i < n; i++) f();
  var ms = Date.now() - s;
  print('NSP3 ' + name + ': ' + (ms * 1000 / n).toFixed(1) + ' us per call (' + n + ' calls, ' + ms + ' ms)');
}
for (var round = 1; round <= 3; round++) {
  t('A project', 25, function () { pa.project(aa[2], aa[4], aa[3], aa[5]); });
  t('B project without lin_solve', 25, function () { pb.project(ab[2], ab[4], ab[3], ab[5]); });
  t('A lin_solve(0, u_prev, v_prev, 1, 4) from here', 25, function () { pa.lin_solve(0, aa[3], aa[5], 1, 4); });
}
