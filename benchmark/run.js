// Runs all measurements and prints a table.
// usage: node run.js <FLACI checkout with node_modules/electron> <flaci_benchmark> <installed flaci> <temporary directory>
'use strict';
const {spawnSync, spawn} = require('child_process'), fs = require('fs'), path = require('path');
const [root, bench, program, temp] = process.argv.slice(2).map(p => path.resolve(p));
const electron = path.join(root, 'node_modules/electron/dist/electron.exe'), profile = '--user-data-dir=' + path.join(temp, 'profile');
const workloads = path.join(temp, 'workloads.json');
spawnSync(process.execPath, [path.join(__dirname, 'workloads.js'), workloads]);
const median = a => a.slice().sort((x, y) => x - y)[a.length >> 1];
const range = a => `${median(a).toFixed(median(a) < 10 ? 2 : 0)} (${Math.min(...a).toFixed(median(a) < 10 ? 2 : 0)}–${Math.max(...a).toFixed(median(a) < 10 ? 2 : 0)})`;
function run(kind, mode, local) {
  const env = {...process.env, BENCH_START: String(Date.now())};
  if (local) env.BENCH_LOCAL = '1';
  const p = kind === 'cpp' ? spawnSync(bench, [mode, workloads], {env, encoding: 'utf8', maxBuffer: 1e8})
    : spawnSync(electron, [profile, path.join(__dirname, 'electron-bench.js'), root, mode, workloads], {env, encoding: 'utf8', maxBuffer: 1e8});
  const m = /RESULT (.*)/.exec(p.stdout);
  if (!m) throw new Error(kind + ' ' + mode + ': ' + p.status + p.stderr);
  return JSON.parse(m[1]);
}
const row = (...cells) => console.log('| ' + cells.join(' | ') + ' |');
function times(count, action) { action(); return Array.from({length: count}, action); } // the first run is dropped

row('Milliseconds, median (range)', 'C++', 'Electron'); row('---', '---', '---');
const startup = {cpp: [], shipped: [], local: []};
times(12, () => { startup.cpp.push(run('cpp', 'startup')); startup.shipped.push(run('el', 'startup')); startup.local.push(run('el', 'startup', true)); });
for (const list of Object.values(startup)) list.shift();
row('Start until the first page is visible', range(startup.cpp), range(startup.shipped));
row('… without the scripts from the internet', '', range(startup.local));
const modules = {cpp: times(7, () => run('cpp', 'modules')), el: times(7, () => run('el', 'modules'))};
for (const name of Object.keys(modules.cpp[0])) row('Open module ' + name, ...['cpp', 'el'].map(k => range(modules[k].map(r => r[name]))));

const algorithms = {cpp: [], el: []};
for (let i = 0; i < (process.argv[6] === 'fast' ? 1 : 7); i++) for (const k of ['cpp', 'el']) algorithms[k].push(run(k, 'algorithms'));
console.log(); row('Milliseconds', 'C++ first', 'Electron first', 'C++ repeated', 'Electron repeated', 'same result'); row(...Array(6).fill('---'));
algorithms.cpp[0].forEach((x, i) => {
  const v = (k, f) => { const m = median(algorithms[k].map(r => r[i][f])); return m.toFixed(m < 10 ? 2 : 0); };
  row(x.name, v('cpp', 'first'), v('el', 'first'), v('cpp', 'ms'), v('el', 'ms'), x.result === algorithms.el[0][i].result || x.result + ' / ' + algorithms.el[0][i].result);
});

// the real programs: memory and processor time of the whole process tree
const powershell = code => spawnSync('powershell', ['-NoProfile', '-Command', code], {encoding: 'utf8'}).stdout.trim();
const wait = ms => new Promise(done => setTimeout(done, ms));
const usage = pid => JSON.parse(powershell(`$all = Get-CimInstance Win32_Process; $ids = @(${pid}); do { $n = $ids.Count; $ids = @($ids + ($all | Where-Object { $ids -contains $_.ParentProcessId }).ProcessId | Where-Object { $_ } | Sort-Object -Unique) } while ($ids.Count -gt $n);` +
  `$p = Get-Process -Id $ids -ErrorAction SilentlyContinue; $w = Get-CimInstance Win32_PerfRawData_PerfProc_Process | Where-Object { $ids -contains $_.IDProcess };` +
  `@{count = @($p).Count; private = ($p | Measure-Object PrivateMemorySize64 -Sum).Sum / 1MB; working = ($w | Measure-Object WorkingSetPrivate -Sum).Sum / 1MB; cpu = ($p | Measure-Object CPU -Sum).Sum} | ConvertTo-Json -Compress`));
if (process.argv[6] !== 'fast') (async () => {
  const memory = {cpp: [], el: []};
  for (let i = 0; i < 3; i++) for (const k of ['cpp', 'el']) {
    const storage = path.join(temp, 'storage.json');
    fs.rmSync(storage, {force: true});
    const child = k === 'cpp' ? spawn(program, ['--storage', storage]) : spawn(electron, [profile, root]);
    await wait(10000); const a = usage(child.pid); await wait(20000); const b = usage(child.pid);
    memory[k].push({...b, idle: (b.cpu - a.cpu) / 20 * 1000});
    spawnSync('taskkill', ['/T', '/F', '/PID', String(child.pid)]);
    await wait(1000);
  }
  console.log(); row('Idle on the first page', 'C++', 'Electron'); row('---', '---', '---');
  for (const [name, f] of [['Processes', 'count'], ['Private working set (MB)', 'working'], ['Committed memory (MB)', 'private'], ['Processor time (ms per s)', 'idle']])
    row(name, ...['cpp', 'el'].map(k => range(memory[k].map(m => m[f]))));
})();
