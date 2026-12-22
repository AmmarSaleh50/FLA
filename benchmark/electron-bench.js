// Measures the original. usage: electron electron-bench.js <FLACI checkout> startup|modules|algorithms <arguments>
'use strict';
const {app, BrowserWindow, session} = require('electron'), path = require('path'), fs = require('fs');
const args = process.argv.slice(process.argv.findIndex(a => a.endsWith('electron-bench.js')) + 1);
const [root, mode, extra] = args, started = Number(process.env.BENCH_START);
app.commandLine.appendSwitch('--no-sandbox'); // as main.js
app.whenReady().then(async () => {
  if (process.env.BENCH_LOCAL) // the two libraries from the internet
    session.defaultSession.webRequest.onBeforeRequest({urls: ['https://*/*']}, (d, done) => done({cancel: true}));
  const window = new BrowserWindow({width: 1200, height: 800, autoHideMenuBar: true, webPreferences: {
    nodeIntegration: false, contextIsolation: true, preload: path.join(root, 'preload.js'), webSecurity: false}});
  const js = code => window.webContents.executeJavaScript(code);
  window.loadFile(path.join(root, 'index.html'));
  await new Promise(done => window.webContents.once('dom-ready', done));
  const shown = `new Promise(done => { let last = -1; (function check() {
    const v = document.querySelector('[ng-view], ng-view, .ng-view') || document.body, size = v.querySelectorAll('*').length;
    if (size > 20 && size === last && !document.querySelector('.ng-enter, .ng-leave'))
      requestAnimationFrame(() => setTimeout(done)); else { last = size; requestAnimationFrame(check); } })(); })`;
  await js(shown + '.then(() => 1)');
  const total = Date.now() - started;
  const finish = result => { fs.writeSync(1, 'RESULT ' + JSON.stringify(result) + '\n'); app.exit(0); };
  if (mode === 'startup') return finish(total);
  if (mode === 'modules') {
    const result = {};
    for (const [name, route] of [['languages', '/languages'], ['regexp', '/regexp'], ['grammars', '/kfgedit'], ['automata', '/autoedit'], ['compilers', '/tdiag']])
      result[name] = await js(`(async () => { const t = performance.now(), $i = angular.element(document.body).injector();
        const root = $i.get('$rootScope'), loaded = new Promise(done => { const off = root.$on('$viewContentLoaded', () => { off(); done(); }); });
        $i.get('$location').path('${route}'); root.$apply(); await loaded;
        // the next frame shows the view; its fade-in animation is not waited for
        await new Promise(done => requestAnimationFrame(() => setTimeout(done))); return performance.now() - t; })()`);
    if (process.env.BENCH_PICTURE) fs.writeFileSync(process.env.BENCH_PICTURE, (await window.webContents.capturePage()).toPNG());
    return finish(result);
  }
  finish(await js(`(${algorithms})(${fs.readFileSync(extra, 'utf8')})`));
});

function algorithms(workloads) {
  window.skipAutoLayout = true;
  const copy = x => typeof x === 'string' ? x : JSON.parse(JSON.stringify(x));
  const generate = definition => {
    Jison.print = () => {};
    const j = VCC2JISON(JSON.stringify(definition)), parser = Jison.Generator(j, {type: 'lalr'});
    const code = parser.generate({moduleType: 'js', globalCode: j.globalCode});
    lrTable(parser);
    return code;
  };
  const ops = {
    neaToDea: a => NEAtoDEA(a).automaton, minimalDEA: a => DEAtoMinimalDEA(completeDEA(a).automaton).automaton,
    eaToRegex: a => ea2regex(a, 'DEA').regex, regexToNEA: r => JSON.parse(new re2nea().parse(r)),
    cnf: g => convertGrammarToCNF(g).grammar, checkLL1: g => checkLL1(g),
    earley: x => { const p = new Earley2(x.grammar, x.tokens); return p.parse(); },
    lalr: generate, parse: x => new Function('input', x.code + '\nreturn parser.parse(input);')(x.text)
  };
  const describe = r => r && r.States ? r.States.length + ' states' : typeof r === 'string' ? r.length + ' characters'
    : typeof r === 'object' ? 'object' : String(r);
  return workloads.map(({name, op, input}) => {
    try {
      if (op === 'parse') input = {code: generate(input.definition), text: input.text};
      if (op === 'earley') input = {tokens: input.tokens, grammar: parseBNF(input.rules)};
      const f = ops[op], own = copy(input), begin = performance.now(), value = f(own), first = performance.now() - begin;
      const result = describe(typeof value === 'string' ? value.replace(/\r\n/g, '\n') : value);
      const batch = n => { const inputs = Array.from({length: n}, () => copy(input)); const t = performance.now(); for (const i of inputs) f(i); return performance.now() - t; };
      let n = 1, time;
      while ((time = batch(n)) < 50 && n < 4096) n *= 2;            // this also lets the compiler of V8 optimise
      const samples = [];
      for (let i = 0; i < 15; i++) samples.push(batch(n) / n);
      samples.sort((a, b) => a - b);
      return {name, first, ms: samples[7], min: samples[0], max: samples[14], result};
    } catch (e) { return {name, error: String(e)}; }
  });
}
