// Runs the ORIGINAL T-diagram controller of FLACI on random diagrams and records its results.
// usage: node tests/compilers/generate_fixtures.js <path to a FLACI checkout> tests/compilers/fixtures.json
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const [root, outFile] = process.argv.slice(2);
const c = require('../generator/original.js')(root);

let seed = 4711; // reproducible inputs
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) / 0x7fffffff);
const int = n => Math.floor(rnd() * n), pick = a => a[int(a.length)];
const copy = x => JSON.parse(JSON.stringify(x));
const read = file => fs.readFileSync(path.join(root, file), 'utf8').replace(/\r\n/g, '\n').replace(/^\uFEFF/, '');

// --- environment of the controller ---
c.Math.random = rnd;
c.btoa = s => Buffer.from(s, 'latin1').toString('base64');
c.atob = s => Buffer.from(s, 'base64').toString('latin1');
const stored = {};
c.localStorage = {getItem: k => k in stored ? stored[k] : null, setItem: (k, v) => { stored[k] = String(v); }};
c.angular = {toJson: x => JSON.stringify(x, (k, v) => k.startsWith('$$') ? undefined : v)};
const timers = [];
c.setTimeout = f => { timers.push(f); };
const flush = () => { while (timers.length) timers.shift()(); };
c.waitOneSecond = () => {};
vm.runInContext("Date.prototype.toMysqlFormat = function () { return '2020-01-01 00:00:00'; };", c);
const trim = c.$.trim;
const query = () => ({css() {}, each() {}, hasClass: () => false, offset: () => ({left: 0, top: 0}), width: () => 2000,
                      height: () => 2000, scrollLeft: () => 0, scrollTop: () => 0});
c.$ = Object.assign(query, {trim});
vm.runInContext(read('views/kfgedit/kfgedit.js')
  .match(/function escapeJavaScriptString[\s\S]*?\n}\n/)[0], c);

const texts = JSON.parse(read('i18n/DE.json'));
const translate = (key, parameters = {}) => {
  // the key is misspelled in the translation files
  key = key.replace('LOGOUTPUTINTERPRETERVCC', 'LOGOUTPUTINTERPETERVCC');
  const text = key.split('.').reduce((o, k) => o && o[k], texts);
  return typeof text !== 'string' ? key : text.replace(/\{\{\s*(\w+)\s*\}\}/g, (_, n) => parameters[n] ?? '');
};
const q = {defer() {
  let state = 0, value, handlers = [];
  const settle = s => v => { if (!state) { state = s; value = v; handlers.splice(0).forEach(h => h()); } };
  const promise = {then(ok, failed) {
    const call = () => { const f = state === 1 ? ok : failed; if (f) f(value); };
    if (state) call(); else handlers.push(call);
    return promise;
  }};
  return {promise, resolve: settle(1), reject: settle(2)};
}};

// Obvious mistakes of the original that the port corrects.
let source = read('views/tdiag/tdiag.js');
const patch = (from, to) => {
  if (!source.includes(from)) throw new Error('not found: ' + from);
  source = source.split(from).join(to);
};
patch("{'NAME':e.Name}", "{'NAME':e.name}");
patch('if((db.written == "JS") && db.code != "")', 'if((db.written == "JS") && (db.code || db.preset))');
patch('if((db2.written == "JS") && db2.code != "")', 'if((db2.written == "JS") && (db2.code || db2.preset))');
patch('(compiler.Type == "interpreter" ?', '((ct ? ct.type : compiler.Type) == "interpreter" ?');
patch('self.selectElement(n); // select again', 'if(n.type != "comment") self.selectElement(n);');
patch('n.written = e.written;\n          n.code = e.code;\n        }\n        if(e.type == \'ea\')',
      'n.written = e.written;\n          n.code = e.code;\n          n.fromURL = e.fromURL;\n        }\n        if(e.type == \'ea\')');

// The generator replaces $1 in the string constant "return $1;" of the TDL compiler as well, so that all
// parsers built by it return true.
c.predefinedCompilers[0].JSON = JSON.stringify(JSON.parse(c.predefinedCompilers[0].JSON), (key, value) =>
  typeof value === 'string' ? value.replace('"return $1;"', '"return $"+"1;"') : value);

let controller;
c.app = {controller: (name, f) => { controller = f; }};
vm.runInContext(source, c);
const compact = o => JSON.stringify(o);
const definition = (rules, start, globalCode) => ({
  lex: {rules}, bnf: start, ...(globalCode ? {globalCode} : {})});
const t = name => ({name, type: 't'}), nt = name => ({name, type: 'nt'});
const definitions = {
  // a+a+… -> number of a
  localCount: definition([{name: 'plus', expression: '\\+'}, {name: 'a', expression: 'a'}, {name: 'IGNORE', expression: '\\s'}],
    [{name: 'S', rhs: [[[nt('S'), t('plus'), t('a')], '$$ = $1 + 1;'], [[t('a')], '$$ = 1;']]}]),
  // JavaScript generating compiler: digits -> program returning their sum
  localSum: definition([{name: 'd', expression: '[0-9]+'}, {name: 'IGNORE', expression: '[ \\n]+'}],
    [{name: 'P', rhs: [[[nt('L')], "$$ = 'return ' + $1 + ' + Number(input || 0);';"]]},
     {name: 'L', rhs: [[[t('d'), nt('R')], '$$ = $1 + $2;']]},
     {name: 'R', rhs: [[[t('d'), nt('R')], "$$ = '+' + $1 + $2;"], [[], "$$ = '';"]]}]),
  localArgument: definition([{name: 'w', expression: '[a-z]+'}],
    [{name: 'S', rhs: [[[t('w')], "$$ = twice($1) + (typeof argument == 'undefined' ? '-' : argument);"]]}],
    'function twice(x) { return x + x; }'),
  localConflict: definition([{name: 'a', expression: 'a'}],
    [{name: 'S', rhs: [[[nt('S'), nt('S')], ''], [[t('a')], '']]}]),
  localBroken: definition([{name: 'a', expression: 'a'}], [{name: 'S', rhs: [[[t('a')], '$$ = undefinedName;']]}]),
};
const compilers = Object.entries(definitions).map(([ID, d]) => ({
  ID, Name: ID.replace('local', 'C'), Type: ID === 'localCount' || ID === 'localArgument' ? 'interpreter' : 'compiler',
  InputLanguage: 'X', OutputLanguage: 'JS', Generator: 'LALR', LastInput: '', JSON: compact(d), Changed: '2020-01-01 00:00:00'}));
const dialogs = [];
const mdDialog = {show: options => { dialogs.push(options); return {then() {}}; }, hide() {}, cancel() {}, alert: x => x};
// requests to the server fail
const offline = () => ({success() { return {error: failed => { failed(); }}; }});
const createController = () => {
  stored.localCompilers = compact(compilers);
  const self = {}, login = {isOfflineMode: true, autoLogin: () => ({success() {}})};
  controller.call(self, {}, {}, {}, f => { timers.push(f); }, null, mdDialog, offline, null, null, {trustAsHtml: x => x}, q,
                  login, {instant: translate}, {});
  return self;
};
const openDiagram = elements => {
  const tdiag = createController();
  tdiag.openDiagram({ID: 'x', Name: 'x', JSON: compact(elements)});
  timers.length = 0;
  const diagram = tdiag.openTabs[0];
  diagram.redrawDiagram();
  return {tdiag, diagram};
};

const cases = [];
const record = (op, args, result) => cases.push({op, args, result: copy(result)});

// --- docking ---
const languages = ['JS', 'TDL', 'A', 'B'];
function randomElement(id, area) {
  const e = {id, type: pick(['compiler', 'compiler', 'compiler', 'interpreter', 'interpreter', 'program', 'program', 'ea', 'comment']),
             x: 50 * int(area), y: 50 * int(area), name: 'n' + id, source: ''};
  if (e.type === 'compiler' || e.type === 'interpreter') {
    Object.assign(e, {input: pick(languages), output: e.type === 'compiler' ? pick([...languages, '']) : '',
                      written: pick(languages), generator: 'LALR', code: pick(['', 'code'])});
    if (rnd() < 0.2) Object.assign(e, {source: e.type === 'compiler' ? 'vcc' : 'png', preset: true});
    else if (rnd() < 0.3) e.source = pick(['localCount', 'localSum', 'missing']);
  }
  if (e.type === 'program') Object.assign(e, {written: pick(languages), code: 'return 1;'});
  if (e.type === 'ea') e.code = 'x';
  return e;
}
/// Places elements preferably where they can dock.
function randomDiagram(count) {
  const offsets = [[-3, 1], [1, 1], [-2, -1], [2, -1], [-1, -2], [3, -2], [0, -2], [0, 3], [0, -3], [1, 0], [-1, 0],
                   [3, -1], [-1, -1], [2, 1], [-2, 1], [0, 2], [1, 2], [1, -2]];
  const elements = [];
  for (let id = 1; id <= count; id++) {
    const e = randomElement(id, 8);
    if (elements.length && rnd() < 0.85) {
      const other = pick(elements), offset = pick(offsets);
      e.x = other.x + 50 * offset[0];
      e.y = other.y + 50 * offset[1];
    }
    elements.push(e);
  }
  const x = Math.min(...elements.map(e => e.x)), y = Math.min(...elements.map(e => e.y));
  elements.forEach(e => { e.x -= x; e.y -= y; });
  return elements;
}
for (let i = 0; i < 1500; i++) {
  const elements = randomDiagram(2 + int(6));
  const {diagram} = openDiagram([]);
  diagram.elements = copy(elements);
  const added = rnd() < 0.5 ? pick(diagram.elements) : null;
  diagram.newElement = added;
  diagram.reconnectElements();
  record('reconnect', {elements, newElement: added ? added.id : 0},
         diagram.elements.map(e => ({...e})));
}
for (let i = 0; i < 300; i++) {
  const elements = randomDiagram(1 + int(6));
  if (rnd() < 0.2) elements[0].x = -30;
  const {diagram} = openDiagram(elements);
  record('load', {elements}, JSON.parse(diagram.toJSON()));
}

// --- editing ---
for (let i = 0; i < 200; i++) {
  const elements = randomDiagram(2 + int(5)), {tdiag, diagram} = openDiagram(elements);
  const steps = [];
  for (let k = 0; k < 12; k++) {
    const step = {op: pick(['select', 'select', 'select', 'unselect', 'copy', 'delete', 'undo', 'redo', 'move'])};
    if (step.op === 'select') {
      if (!diagram.elements.length) continue;
      step.id = rnd() < 0.5 && diagram.currentSelected.length ? diagram.currentSelected[0].id : pick(diagram.elements).id;
      diagram.selectElement(diagram.getElementByID(step.id));
    }
    if (step.op === 'unselect') diagram.unselectElement();
    if (step.op === 'copy') { if (!diagram.currentSelected.length || diagram.elements.length > 14) continue; diagram.copyElements(diagram.currentSelected); }
    if (step.op === 'delete') { if (!diagram.currentSelected.length || rnd() < 0.5) continue; diagram.deleteElements(diagram.currentSelected); }
    if (step.op === 'undo') diagram.undo();
    if (step.op === 'redo') diagram.redo();
    if (step.op === 'move') {
      if (!diagram.currentSelected.length) continue;
      step.dx = 50 * int(4); step.dy = 50 * int(4);
      diagram.currentSelected.forEach(e => { e.x += step.dx; e.y += step.dy; });
      diagram.redrawDiagram();
      diagram.redrawDiagram();
      diagram.makeUndoStep();
    }
    flush();
    // ids of copied compilers are random
    step.elements = JSON.parse(diagram.toJSON()).map(e => {
      const compiler = tdiag.compilers.find(x => x.ID === e.source);
      return {...e, source: compiler ? compiler.Name : e.source};
    });
    step.selection = diagram.currentSelected.map(e => e.id);
    steps.push(copy(step));
  }
  record('edit', {elements}, steps);
}

// --- running ---
const element = (id, type, x, y, rest) => ({id, type, x: 50 * x, y: 50 * y, name: 'N' + id, source: '', code: '', ...rest});
const program = (id, x, y, written, code, name) => element(id, 'program', x, y, {written, code, ...(name ? {name} : {})});
const io = (id, x, y, code, name) => element(id, 'ea', x, y, {code, ...(name ? {name} : {})});
const vcc = (id, x, y) => element(id, 'compiler', x, y, {name: 'TDL-Compiler', input: 'TDL', output: 'JS', written: 'JS', source: 'vcc', preset: true});
const tdl = (id, type, x, y, id2, input, output, generator = 'LALR') =>
  element(id, type, x, y, {name: 'C', input, output, written: 'TDL', generator, source: id2});
const preset = (id, x, y, name, input) => element(id, 'interpreter', x, y, {input, output: '', written: 'JS', source: name, preset: true});
const generated = (id, type, x, y, input, output) => element(id, type, x, y, {input, output, written: 'JS', generator: 'LALR'});

function run(elements, selected) {
  const {tdiag, diagram} = openDiagram(elements);
  diagram.redrawDiagram();
  diagram.currentSelected = diagram.elements.filter(e => !selected || selected.includes(e.id));
  diagram.highlightRunElement = () => {};
  tdiag.runSelectedElements(diagram, diagram.currentSelected);
  flush();
  record('run', {elements, selected: selected || elements.map(e => e.id)},
         {log: diagram.runLog, code: diagram.elements.map(e => ({id: e.id, code: e.code ?? ''}))});
}
// program with input and output
for (const code of ['return input + "!";', 'return {a: [1, input]};', 'return 40 + 2;', 'throw new Error("no");', 'return missing;',
                    'return "\\u0001\\u0002<b>\'x\'</b>&";', 'return "<b>ä€</b>\\n\\t2";', 'return null;', 'return "a\\ud83d\\ude00b";', ';',
                    'return "is " + typeof argument;'])
  run([io(1, 0, 0, 'in\n"\'\\', 'E'), program(2, 1, 0, 'JS', code, 'P'), io(3, 2, 0, '', 'A')]);
run([program(1, 0, 0, 'JS', 'return 1;')]);
run([program(1, 0, 0, 'A', 'x')]);
run([program(1, 0, 0, 'JS', 'return "b";'), program(2, 3, 0, 'JS', 'return "c";'), program(3, 0, 5, 'JS', 'return "d";')]);
// definition -> TDL compiler -> executable compiler, then: program -> compiler -> program -> output
const sumChain = (generator, text) => [
  tdl(1, 'compiler', 0, 0, 'localSum', 'X', 'JS', generator), vcc(2, 2, 1), generated(3, 'compiler', 4, 0, 'X', 'JS'),
  program(4, 3, -1 + 0, 'X', text, 'P'), program(5, 7, -1, 'JS', '', 'Q'), io(6, 6, -1, '5', 'E'), io(7, 8, -1, '', 'A')]
  .map(e => ({...e, y: e.y + 50}));
for (const generator of ['LALR', 'LL1']) for (const text of ['1 2 3', '7', '', 'x', '1 x', '10 20']) run(sumChain(generator, text));
run(sumChain('LALR', '1 2'), [2]);
run(sumChain('LALR', '1 2'), [3]);
for (const id of ['localCount', 'localConflict', 'localBroken', 'localArgument']) for (const generator of ['LALR', 'LL1']) for (const text of ['a', 'a+a+a', 'b'])
  run([tdl(1, 'compiler', 0, 1, id, 'X', 'Y', generator), vcc(2, 2, 2), generated(3, 'compiler', 4, 1, 'X', 'Y'),
       program(4, 3, 0, 'X', text, 'P'), program(5, 7, 0, 'Y', '', 'Q')]);
// generated interpreter: definition -> TDL compiler -> interpreter below a program with input
for (const id of ['localCount', 'localArgument']) for (const text of ['a', 'a+a+a', 'zz', '?'])
  run([tdl(1, 'interpreter', 0, 0, id, 'X', ''), vcc(2, 1, 2), generated(3, 'interpreter', 4, 0, 'X', ''),
       program(4, 4, -2, 'X', text, 'P'), io(5, 3, -2, 'arg "1"', 'E'), io(6, 5, -2, '', 'A')].map(e => ({...e, y: e.y + 100})));
// predefined interpreters
for (const text of ['(+ 1 2)', '(define (f n) (if (= n 0) 1 (* n (f (- n 1))))) (f 5)', '(string-append input "!")', '(car', "(map (lambda (x) (* x x)) '(1 2 3))"])
  for (const selected of [null, [4]])
    run([preset(1, 1, 2, 'schemejs', 'SCM'), io(2, 0, 0, 'abc', 'E'), io(3, 2, 0, '', 'A'), program(4, 1, 0, 'SCM', text, 'P')], selected);
run([preset(1, 1, 2, 'png', 'PNG'), io(3, 2, 0, '', 'A'), program(4, 1, 0, 'PNG', '\x89PNG\r\n\x1a\nabc', 'P')]);
run([preset(1, 1, 2, 'pdf', 'PDF'), io(3, 2, 0, '', 'A'), program(4, 1, 0, 'PDF', '%PDF', 'P')]);
// an interpreter below an interpreter
run([generated(1, 'interpreter', 0, 5, 'Y', ''), element(2, 'interpreter', 0, 2, {input: 'X', output: '', written: 'Y', code: 'text'}),
     program(3, 0, 0, 'X', 'word', 'P')].map(e => e.id === 1 ? {...e, code: 'var parser = {parse: function (s) { return s + "/" + argument; }};'} : e));
// compiler written in JavaScript by the user
for (const code of ['var parser = {parse: function (s) { return s.toUpperCase(); }};', 'syntax error', 'var parser = {parse: function () { throw "x"; }};'])
  run([program(1, 0, 0, 'X', 'abc', 'P'), element(2, 'compiler', 1, 1, {input: 'X', output: 'Y', written: 'JS', code}), program(3, 4, 0, 'Y', '', 'Q')]);

fs.writeFileSync(outFile, JSON.stringify({compilers, cases}));
console.log(cases.length + ' cases', cases.reduce((n, x) => (n[x.op] = (n[x.op] || 0) + 1, n), {}));
if (process.env.SHOW) cases.filter(x => x.op === 'run').forEach(x => console.log('----', x.args.elements.map(e => e.code || e.source).join(' | ').slice(0, 150), '\n' + x.result.log.slice(0, 600)));
