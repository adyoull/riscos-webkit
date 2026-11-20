// nsparts: NavierStokes (Octane) function by function. The solver's own
// code (FluidField) is reused with its inner functions exposed; after 30
// warm-up frames, each part is timed over enough calls for Date.now's
// 10 ms steps not to matter. Run as: jsc nsparts  (base, navier-stokes beside it)
load('base');
load('navier-stokes');
var src = FluidField.toString().replace('this.setResolution(64, 64);',
  'this.parts = { addFields: addFields, advect: advect, lin_solve: lin_solve, lin_solve2: lin_solve2, ' +
  'project: project, set_bnd: set_bnd, diffuse2: diffuse2, queryUI: queryUI, ' +
  'arrays: function () { return [dens, dens_prev, u, u_prev, v, v_prev]; } };\n this.setResolution(64, 64);');
eval('FluidField = ' + src);
setupNavierStokes();
for (var i = 0; i < 30; i++) solver.update();
var p = solver.parts, a = p.arrays();
function t(name, n, f) {
  var s = Date.now();
  for (var i = 0; i < n; i++) f();
  var ms = Date.now() - s;
  print('NSP ' + name + ': ' + (ms * 1000 / n).toFixed(1) + ' us per call (' + n + ' calls, ' + ms + ' ms)');
}
for (var round = 1; round <= 2; round++) {
  t('update', 40, function () { solver.update(); });
  t('lin_solve', 25, function () { p.lin_solve(0, a[1], a[0], 1, 4); });
  t('project', 25, function () { p.project(a[2], a[4], a[3], a[5]); });
  t('advect', 200, function () { p.advect(1, a[3], a[2], a[2], a[4], 0.1); });
  t('addFields', 400, function () { p.addFields(a[0], a[1], 0.1); });
  t('diffuse2', 400, function () { p.diffuse2(a[3], a[2], a[5], a[4], 0.1); });
  t('queryUI', 400, function () { p.queryUI(a[1], a[3], a[5]); });
  t('set_bnd', 4000, function () { p.set_bnd(1, a[2]); });
}
