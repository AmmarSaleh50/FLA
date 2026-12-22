// Runs the ORIGINAL AutoEditController of FLACI on random automata and records its results.
// usage: node tests/automata/generate_fixtures.js <path to a FLACI checkout> tests/automata/automata.json
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm'), crypto = require('crypto');
const [root, outFile] = process.argv.slice(2);

let seed = 4711;                                     // reproducible inputs
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) / 0x7fffffff);
const int = n => Math.floor(rnd() * n), pick = a => a[int(a.length)];
const copy = x => JSON.parse(JSON.stringify(x));

// --- the controller with just enough of angular, jQuery and the browser -------------------------------
let messages = [];                                   // texts shown to the user
let created = [];                                    // automata created by an upload
const never = {then() { return never; }, finally() { return never; }};
const $mdDialog = {
  alert: o => ({...o, kind: 'alert'}), confirm: o => ({...o, kind: 'confirm'}),
  show(d) { messages.push(d.htmlContent); return never; },
};
const translate = {instant: (key, p) => p ? key + ' ' + JSON.stringify(p) : key};

/// Minimal XML document for the import of AtoCC files.
function parseXML(text) {
  const document = {name: '', attributes: {}, children: []}, stack = [document];
  for (const m of text.matchAll(/<(\/?)([A-Z]+)((?:\s+[a-z]+="[^"]*")*)\s*(\/?)>/g)) {
    if (m[1]) { stack.pop(); continue; }
    const node = {name: m[2], attributes: {}, children: []};
    for (const a of m[3].matchAll(/([a-z]+)="([^"]*)"/g)) node.attributes[a[1]] = a[2];
    stack.at(-1).children.push(node);
    if (!m[4]) stack.push(node);
  }
  return document;
}
const descendants = node => node.children.flatMap(c => [c, ...descendants(c)]);
const wrap = nodes => ({
  find: name => wrap(nodes.flatMap(descendants).filter(n => n.name === name)),
  each(fn) { nodes.forEach(n => fn.call(n)); },
  attr: name => nodes[0].attributes[name],
});
const $ = x => x && x.children ? wrap([x]) : {
  on() {}, is: () => false, width: () => 0, height: () => 0, scrollLeft: () => 0, scrollTop: () => 0, val() {}};
$.parseXML = parseXML;
$.trim = s => String(s).trim();

let controller;
const storage = {};
const context = vm.createContext({
  console: {log() {}, error() {}}, Math: Object.create(Math), $, document: {},
  localStorage: {getItem: k => storage[k], setItem(k, v) { storage[k] = v; }},
  angular: {toJson: x => JSON.stringify(x)}, moment: () => ({fromNow: () => ''}),
  waitOneSecond() {}, setTimeout() {}, app: {controller(name, fn) { controller = fn; }},
  FileReader: class { readAsText(file) { this.onload({target: {result: file.text}}); } },
});
context.window = context;
context.Math.random = rnd;
context.skipAutoLayout = true;
vm.runInContext('Date.prototype.toMysqlFormat = function(){ return ""; };', context);
const load = file => vm.runInContext(fs.readFileSync(path.join(root, file), 'utf8'), context, {filename: file});
load('libs/transformations/autoLayoutAutomaton.js');
load('views/autoedit/autoedit.js');

const deferred = () => ({resolve() {}, reject() {}, promise: {then() {}}});
const userLogin = {isOfflineMode: true, autoLogin: () => ({success() {}})};
const self = {};
controller.call(self, {$apply(fn) { fn(); }}, {path() {}}, {}, () => {}, () => {}, $mdDialog, () => {}, () => false, {},
                {show() {}, simple: () => ({content() {}})}, {}, {defer: deferred}, userLogin, translate);

let nextId = 0;
function open(automaton, type) {
  messages = [];
  self.openTabs = [];
  self.openAutomaton({ID: 'x' + nextId++, Name: 'x', Type: type, JSON: JSON.stringify(automaton)});
  return self.openTabs[0];
}

// --- recording ----------------------------------------------------------------------------------------
const cases = [];
function record(op, type, automaton, extra, fn) {
  const input = copy(automaton);
  let result;
  try { result = fn(); }
  catch (e) { result = {error: e instanceof RangeError || /call stack/.test(e.message) ? 'overflow' : String(e.message)}; }
  cases.push({op, type, automaton: input, ...extra, result: copy(result)});
}
const content = a => JSON.parse(a.toJSON());

/// Long traces are stored as number of items and hash.
const compact = lines => lines.length <= 8 ? lines
  : {count: lines.length, md5: crypto.createHash('md5').update(lines.join('\n')).digest('hex')};

function recordCheck(type, automaton) {
  record('check', type, automaton, {}, () => {
    const a = open(automaton, type);
    a.checkAutomaton(true);
    return {correct: a.correct, message: messages[0] || '',
            states: a.automaton.States.map(s => ({error: s.hasError, transitions:
              s.Transitions.map(t => ({error: t.hasError, labels: t.hasLabelErrors}))}))};
  });
}
function recordGeometry(type, automaton) {
  record('geometry', type, automaton, {}, () => open(automaton, type).automaton.States.map(s => s.Transitions.map(t => ({
    path: t.pathPoints, arrow: t.arrowPoints, text: t.textPoint, align: t.textAlign, valign: t.textVAlign}))));
}
function recordSimulation(type, automaton, input) {
  record('simulate', type, automaton, {input}, () => {
    const a = open(automaton, type);
    a.performSimulation(input.slice());
    const incomplete = !a.simulationTrace;
    if (incomplete) return {correct: false};
    return {correct: true, messages, traces: a.simulationTrace.map(trace => ({
      accept: !!trace.accept, items: compact(trace.items.map(i => [
        i.state.ID, (i.input || []).join('°'), (i.stack || []).join('°'), (i.output || []).join('°'),
        type === 'TM' ? i.pointer : 0, type === 'TM' ? i.lastPointer : 0,
        i.transition ? i.state.Transitions.indexOf(i.transition) : -1, i.transition ? i.label : -1].join('|')))}))};
  });
}

/// A random sequence of editing steps; undefined entries are skipped on both sides.
function recordEditing(type, automaton) {
  const steps = [];
  for (let n = 3 + int(12); n > 0; n--) {
    const ids = [1, 2, 3, 4, 5, 6];
    steps.push(pick([
      () => ['addState', 10 * int(80), 10 * int(60)],
      () => ['addTransition', pick(ids), pick(ids)],
      () => ['addTransition', pick(ids), pick(ids)],
      () => ['removeState', pick(ids)],
      () => ['removeTransition', pick(ids), int(3)],
      () => ['rename', pick(ids), pick(['q0', 'x', 'a', 'b', 'ab', 'zz'])],
      () => ['start', pick(ids)],
      () => ['toggle', pick(ids), int(3), pick(automaton.Alphabet.concat(type === 'NEA' ? [''] : []))],
      () => ['addLabel', pick(ids), int(3)],
      () => ['removeLabel', pick(ids), int(3), int(3)],
      () => ['undo'], () => ['undo'], () => ['redo']])());
  }
  record('edit', type, automaton, {steps}, () => {
    const a = open(automaton, type), plain = ['DEA', 'NEA', 'MOORE'].includes(type);
    a.makeUndoStep();
    // one undo step per action, the original records intermediate states of compound actions as well
    const real = a.makeUndoStep;
    const atomic = fn => { a.makeUndoStep = () => {}; fn(); a.makeUndoStep = real; a.makeUndoStep(); };
    for (const [op, id, x, y] of steps) {
      const state = a.States[id], transition = state && state.Transitions[x];
      if (op === 'undo') a.undo();
      else if (op === 'redo') a.redo();
      else if (op === 'addState') atomic(() => a.addState({x: id, y: x}));
      else if (!state) continue;
      else if (op === 'addTransition') { if (a.States[x]) atomic(() => a.addTransition(state, a.States[x])); }
      else if (op === 'removeState') { if (a.automaton.States.length > 1) atomic(() => a.removeState(state)); }
      else if (op === 'rename') atomic(() => { state.Name = x; a.changeStateName(state); });
      else if (op === 'start') atomic(() => { state.Start = true; a.changeStartState(state); });
      else if (!transition) continue;
      else if (op === 'removeTransition') atomic(() => a.removeTransition(transition));
      else if (op === 'toggle') { if (plain) atomic(() => { a.isLabelChooseOpen = true; a.toggleLabelChoose(transition, y); }); }
      else if (op === 'addLabel') { if (!plain) atomic(() => a.addFirstLabel(transition)); }
      else if (op === 'removeLabel') { if (!plain && transition.Labels[y]) atomic(() => a.removeLabel(transition, transition.Labels[y])); }
    }
    const result = content(a);
    result.canUndo = a.historyPointer > 0;
    result.canRedo = a.historyPointer < a.history.length - 1;
    return result;
  });
}

// --- random automata ------------------------------------------------------------------------------------
const TYPES = ['DEA', 'NEA', 'MEALY', 'MOORE', 'DKA', 'NKA', 'TM'];
function randomAutomaton(type, {correct = false, stale = false} = {}) {
  const alphabet = pick([['a', 'b'], ['0', '1'], ['a', 'b', 'c'], ['x', 'long']]);
  const stack = type === 'TM' ? ['$'].concat(alphabet) : pick([['$', 'A'], ['|'], ['0', 'x', 'y']]);
  const a = {Alphabet: alphabet, StackAlphabet: stack, States: [], simulationInput: [], lastInputs: [],
             allowPartial: rnd() < 0.5};
  const count = 1 + int(5);
  for (let i = 0; i < count; i++) {
    const s = {ID: i + 1, Name: 'q' + i, x: 10 * int(90), y: 10 * int(70), Radius: 30, Start: i === 0,
               Final: rnd() < 0.4, Transitions: []};
    if (type === 'MOORE') s.Output = pick(stack.concat(['']));
    a.States.push(s);
  }
  if (!a.States.some(s => s.Final)) pick(a.States).Final = true;
  const add = (s, t, label) => {
    let tr = s.Transitions.find(x => x.Target === t.ID);
    if (!tr) s.Transitions.push(tr = {Source: s.ID, Target: t.ID, x: 10 * (int(21) - 10), y: s === t ? 10 * (int(31) - 15) : 0, Labels: []});
    if (!tr.Labels.some(l => JSON.stringify(l) === JSON.stringify(label))) tr.Labels.push(label);
  };
  const word = n => Array.from({length: int(n)}, () => pick(stack));
  for (const s of a.States) {
    const target = () => pick(a.States);
    if (type === 'DEA' || type === 'MOORE' || type === 'MEALY') {
      for (const c of alphabet) {
        if (a.allowPartial || !correct ? rnd() < 0.2 : false) continue;
        const label = () => type === 'MEALY' ? [c, pick(stack.concat(['']))] : c;
        add(s, target(), label());
        if (!correct && rnd() < 0.1) add(s, target(), label());
      }
    } else if (type === 'NEA') {
      for (const c of alphabet.concat(['']))
        for (let n = int(3); n > 0; n--) add(s, target(), c);
    } else if (type === 'TM') {
      for (const c of stack)
        if (rnd() < 0.8) add(s, target(), [c, pick(stack), pick(['L', 'R', 'R', 'N'])]);
    } else if (type === 'DKA') {
      for (const top of stack) {
        if (rnd() < 0.25) add(s, target(), [top, '', word(3)]);
        else for (const c of alphabet) if (rnd() < 0.8) add(s, target(), [top, c, word(4)]);
      }
      if (!correct && rnd() < 0.2) add(s, target(), [pick(stack), pick(alphabet.concat([''])), word(3)]);
    } else {
      for (let n = int(5); n > 0; n--) add(s, target(), [pick(stack), pick(alphabet.concat([''])), word(4)]);
    }
    s.Transitions.forEach(t => { if (['DEA', 'NEA', 'MOORE'].includes(type)) t.Labels.sort(); });
    if (!correct && rnd() < 0.05) { const t = pick(s.Transitions); if (t) t.Labels = []; }
  }
  if (stale) {                                       // symbols missing in the alphabets
    if (type === 'MEALY') a.StackAlphabet = a.StackAlphabet.slice(1);
    else if (type === 'MOORE') a.StackAlphabet = a.StackAlphabet.slice(1);
    else if (rnd() < 0.5) a.Alphabet = a.Alphabet.slice(1);
    else a.StackAlphabet = a.StackAlphabet.slice(0, 1);
    a.simulationInput = randomInput(alphabet, 8);
    a.lastInputs = [randomInput(alphabet, 4), randomInput(alphabet, 6)];
  }
  return a;
}
const randomInput = (alphabet, n) => Array.from({length: int(n)}, () => pick(alphabet));

function randomXml(type) {
  const a = randomAutomaton(type, {correct: true}), q = JSON.stringify;
  const items = list => list.map(x => `<ITEM value=${q(x)}/>`).join('');
  const eps = s => s === '' ? 'EPSILON' : s;
  const label = l => typeof l === 'string' ? `<LABEL read=${q(eps(l))}/>` : type === 'MEALY'
    ? `<LABEL read=${q(l[0])} output=${q(l[1])}/>` : type === 'TM'
    ? `<LABEL read=${q(l[0])} write=${q(l[1])} direction=${q({L: 'LEFT', R: 'RIGHT', N: 'NONE'}[l[2]])}/>`
    : `<LABEL topofstack=${q(l[0])} read=${q(eps(l[1]))} write=${q(eps(l[2].join('')))}/>`;
  const second = type === 'TM' ? ['TAPEALPHABET', 'TAPEINITIALCHAR'] : ['STACKALPHABET', 'STACKINITIALCHAR'];
  return `<?xml version="1.0" encoding="UTF-8"?>\n<AUTOMATON><TYPE value=${q(pick([type, type, type, type, 'OTHER']))}/>`
    + `<ALPHABET>${items(a.Alphabet)}</ALPHABET>`
    + (type === 'DEA' || type === 'NEA' ? '' : `<${second[0]}>${items(a.StackAlphabet)}</${second[0]}>`
       + `<${second[1]} value=${q(pick(a.StackAlphabet))}/>`)
    + a.States.map(s => `<STATE name=${q(s.Name)} finalstate="${s.Final}"${s.Output ? ` output=${q(s.Output)}` : ''}>`
       + s.Transitions.map(t => `<TRANSITION target=${q(rnd() < 0.01 ? 'nowhere' : 'q' + (t.Target - 1))}>${t.Labels.map(label).join('')}</TRANSITION>`).join('') + '</STATE>').join('')
    + `<INITIALSTATE value="q0"/><LAYOUT><STATELAYOUT name="q0"><LEFT value="3"/></STATELAYOUT><SIMULATIONINPUT><INPUT value="abab"/>`
    + `<INPUT value="10"/></SIMULATIONINPUT></LAYOUT></AUTOMATON>`;
}

for (const type of TYPES) {
  for (let i = 0; i < 60; i++) {
    const automaton = randomAutomaton(type);
    recordCheck(type, automaton);
    if (i < 15) recordGeometry(type, automaton);
    recordEditing(type, automaton);
    const stale = randomAutomaton(type, {stale: true});
    record('load', type, stale, {}, () => content(open(stale, type)));
  }
  for (let i = 0; i < 80; i++) {
    const automaton = randomAutomaton(type, {correct: true});
    for (let k = 0; k < 4; k++) recordSimulation(type, automaton, randomInput(automaton.Alphabet, 9));
  }
  for (let i = 0; i < 20; i++) {
    const xml = randomXml(type);
    record('xml', type, {}, {xml}, () => {
      messages = [];
      storage.localAutomatons = '[]';
      self.uploadAutomaton({files: [{name: 'x.xml', text: xml}]});
      const all = JSON.parse(storage.localAutomatons);
      return all.length ? {type: all[0].Type, automaton: JSON.parse(all[0].JSON)} : {error: messages[0]};
    });
  }
}
fs.writeFileSync(outFile, '[\n' + cases.map(x => JSON.stringify(x)).join(',\n') + '\n]\n');
const count = {};
for (const c of cases) {
  const key = c.op + (c.result.error ? ' error ' + c.result.error : '');
  count[key] = (count[key] || 0) + 1;
}
console.log(cases.length + ' cases', count);
