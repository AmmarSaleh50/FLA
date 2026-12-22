// Runs the ORIGINAL FLACI JavaScript on random inputs and records its results.
// usage: node tests/core/generate_fixtures.js <path to a FLACI checkout> tests/core/fixtures.json
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const [root, outFile] = process.argv.slice(2);

const context = vm.createContext({console: {log() {}, error() {}}, Math: Object.create(Math)});
context.window = context;
context.$ = {trim: s => (s == null ? '' : String(s)).trim()};
const load = file => vm.runInContext(fs.readFileSync(path.join(root, file), 'utf8'), context, {filename: file});
fs.readdirSync(path.join(root, 'libs/transformations')).filter(f => /\.js$/.test(f)).forEach(f => {
  if (!/_\.js$|_additionals|nka2kfg|Gramamr|optimizeNEA/.test(f)) load('libs/transformations/' + f);
});
['atocc.js', 'bnfparser.js', 're2nea.js', 're2kfg.js'].forEach(f => load('libs/jison/' + f));
vm.runInContext('function escapeRegExp(str){return str.replace(/[\\-\\[\\]\\/\\{\\}\\(\\)\\*\\+\\?\\.\\\\\\^\\$\\|]/g,"\\\\$&");}', context);
context.skipAutoLayout = true;

let seed = 12345;                                    // reproducible inputs
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) / 0x7fffffff);
const int = n => Math.floor(rnd() * n), pick = a => a[int(a.length)];
context.Math.random = rnd;

const cases = [];
const copy = x => JSON.parse(JSON.stringify(x));
function record(op, args, fn) {
  const input = copy(args);
  let result;
  try { result = fn(...copy(args)); }
  catch (e) { result = {error: String(e && e.message || e)}; }
  cases.push({op, args: input, result: result === undefined ? null : copy(result)});
}

function randomEA(type, states, symbols, density) {
  const a = {Alphabet: symbols, StackAlphabet: ['|'], States: []};
  for (let i = 0; i < states; i++)
    a.States.push({ID: i + 1, Name: 'q' + i, x: 100 * i, y: 50 * (i % 3), Radius: 30, Start: i === 0,
                   Final: rnd() < 0.35, Transitions: []});
  if (!a.States.some(s => s.Final)) pick(a.States).Final = true;
  const add = (s, t, l) => {
    let tr = s.Transitions.find(x => x.Target === t.ID);
    if (!tr) s.Transitions.push(tr = {Source: s.ID, Target: t.ID, x: 0, y: 0, Labels: []});
    if (!tr.Labels.includes(l)) tr.Labels.push(l);
  };
  for (const s of a.States) for (const c of symbols.concat(type === 'NEA' ? [''] : [])) {
    if (rnd() < density) add(s, pick(a.States), c);
    if (type === 'NEA' && rnd() < density / 2) add(s, pick(a.States), c);
  }
  return a;
}
function randomKA(states) {
  const a = {Alphabet: ['a', 'b'], StackAlphabet: ['$', 'A'], States: []};
  for (let i = 0; i < states; i++)
    a.States.push({ID: i + 1, Name: 'z' + i, x: 0, y: 0, Radius: 30, Start: i === 0, Final: i === states - 1, Transitions: []});
  for (const s of a.States) for (let n = 1 + int(2); n > 0; n--) {
    const loop = rnd() < 0.4, t = loop ? s : pick(a.States);
    if (s.Transitions.some(x => x.Target === t.ID)) continue;
    const push = []; for (let k = int(t === s ? 5 : 3); k > 0; k--) push.push(pick(a.StackAlphabet));
    s.Transitions.push({Source: s.ID, Target: t.ID, x: 0, y: 0, Labels: [[pick(a.StackAlphabet), pick(['a', 'b', '']), push]]});
  }
  return a;
}
function randomGrammar(regular) {
  const nts = ['S', 'A', 'Bc', 'D'].slice(0, 1 + int(4)), ts = ['a', 'b', 'c', "'x y'", '1', '->x'].slice(0, 2 + int(4));
  return nts.map(n => {
    const alts = [];
    for (let k = 1 + int(3); k > 0; k--) {
      if (rnd() < 0.15) { alts.push('EPSILON'); continue; }
      const seq = [];
      if (regular) { seq.push(pick(ts)); if (rnd() < 0.6) regular === 'left' ? seq.unshift(pick(nts)) : seq.push(pick(nts)); }
      else for (let m = 1 + int(4); m > 0; m--) seq.push(rnd() < 0.5 ? pick(nts) : pick(ts));
      alts.push(seq.join(' '));
    }
    return n + ' -> ' + alts.join(' | ');
  }).join('\n') + '\n';
}
function randomRegex(d) {
  if (d === 0) return pick(['a', 'b', 'c', '0', '[ab]', '[a-d]', '\\d', '\\w', '[x\\d]', '.', '\\+', ' ', '\\s', '-']);
  switch (int(6)) {
    case 0: return randomRegex(d - 1) + randomRegex(d - 1);
    case 1: return '(' + randomRegex(d - 1) + '|' + randomRegex(d - 1) + ')';
    case 2: return '(' + randomRegex(d - 1) + ')*';
    case 3: return '(' + randomRegex(d - 1) + ')+';
    case 4: return '(' + randomRegex(d - 1) + ')?';
    default: return '(' + randomRegex(d - 1) + '){1,3}';
  }
}

const c = context, unwrap = r => r.result === 'OK' ? (r.automaton || (typeof r.grammar === 'string' ? r.grammar : r)) : {error: r.error || r.reason || 'FAILED'};
for (let i = 0; i < 150; i++) {
  const symbols = pick([['a', 'b'], ['0', '1'], ['b', 'a', 'x']]);
  const dea = randomEA('DEA', 1 + int(6), symbols, 0.7), nea = randomEA('NEA', 1 + int(5), symbols, 0.45);
  record('completeDEA', [dea], a => unwrap(c.completeDEA(a)));
  record('minimalDEA', [dea], a => unwrap(c.DEAtoMinimalDEA(c.completeDEA(a).automaton)));
  record('minimalDEACanonical', [dea], a => unwrap(c.DEAtoMinimalDEA(c.completeDEA(a).automaton, true)));
  for (const [op, f] of [['removeEpsilonNEA', c.removeEpsilonNEA], ['cleanupNEA', c.cleanupNEA], ['neaToDea', c.NEAtoDEA],
                         ['removeTrapStates', c.removeTrapStates], ['deleteUnusedStates', c.deleteUnusedStates]])
    record(op, [nea], a => unwrap(f(a)));
  record('eaToGrammar', [nea], a => c.ea2grammar(a, 'NEA').grammar);
  record('eaToRegex', [nea], a => c.ea2regex(a, 'NEA').regex);
  record('eaToRegex', [dea], a => c.ea2regex(a, 'DEA').regex);
  record('latex', [dea, 'DEA', 'My EA ' + i], (automaton, type, name) => c.automaton2latex({automaton, type, name}));
  record('combineEA', [dea, randomEA('DEA', 1 + int(4), pick([['a', 'b'], ['a', 'c']]), 0.8)], (x, y) => unwrap(c.combineEA(x, y)));
  if (i < 60) {
    const ka = randomKA(1 + int(3));
    record('build6', [ka], a => unwrap(c.build6from7tupleKA(a)));
    record('kaToGrammar', [ka], a => c.ka2grammar(a, 'NKA').grammar);
    record('latex', [ka, 'NKA', 'pda'], (automaton, type, name) => c.automaton2latex({automaton, type, name}));
  }
}
for (let i = 0; i < 400; i++) {
  const g = randomGrammar(i % 4 === 3 ? pick(['left', 'right']) : false);
  record('parseBNF', [g], t => c.parseBNF(t));
  record('bnfToText', [g], t => c.BNF2Text(c.parseBNF(t)));
  record('checkLL1', [g], t => c.checkLL1(t));
  record('cleanupGrammar', [g], t => unwrap(c.cleanupGrammar(t)));
  record('removeChainsGrammar', [g], t => unwrap(c.removeChainsGrammar(t)));
  record('removeEpsilonGrammar', [g], t => unwrap(c.removeEpsilonGrammar(t)));
  record('insertEpsilonGrammar', [g], t => unwrap(c.insertEpsilonGrammar(t)));
  record('convertGrammarToCNF', [g], t => unwrap(c.convertGrammarToCNF(t)));
  record('removeLeftRecursionGrammar', [g], t => unwrap(c.removeLeftRecursionGrammar(t)));
  record('leftFactorGrammar', [g], t => unwrap(c.leftFactorGrammar(t)));
  record('isGrammarRegular', [g], t => c.isGrammarRegular(t));
  record('cfgToNKA', [g], t => unwrap(c.convertContextFreeGrammar2NKA(t)));
  if (i % 4 === 3) {
    record('leftToRight', [g], t => c.leftRegular2rightRegular(t).grammar);
    record('regularToNEA', [g], t => unwrap(c.convertRegularGrammar2NEA(t)));
  }
}
for (const g of ['S -> a ... e | 1 ... 12', 'S -> ab ... cd', 'S - a', 'S -> a |', 'S ->', '', 'S -> "a" \'->\' \'|\'\nS -> x',
                 'S -> a b\n\n\nA -> S', 'S -> ASCII longer x', "S -> ' ' b", 'S -> a\nlonger line that does -> not | parse | |'])
  record('parseBNF', [g], t => c.parseBNF(t));
for (let i = 0; i < 250; i++) {
  const r = randomRegex(int(4));
  record('regexToNEA', [r], x => JSON.parse(new c.re2nea().parse(x)));
  record('regexToGrammar', [r], x => new c.re2kfg().parse(x));
}
for (const r of ['a|', '', '(a', '[a', 'a**', '[^a]', 'a{2,4}', 'x{0,2}', '\\w\\w'])
  { record('regexToNEA', [r], x => JSON.parse(new c.re2nea().parse(x))); record('regexToGrammar', [r], x => new c.re2kfg().parse(x)); }
fs.mkdirSync(path.dirname(outFile), {recursive: true});
fs.writeFileSync(outFile, '[\n' + cases.map(x => JSON.stringify(x)).join(',\n') + '\n]\n');
console.log(cases.length + ' cases, ' + cases.filter(x => x.result && x.result.error).length + ' with errors');
