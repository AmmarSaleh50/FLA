// Writes the inputs both programs are measured with. usage: node workloads.js workloads.json
'use strict';
const fs = require('fs'), path = require('path');
let seed = 4711;
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) / 0x7fffffff);
const automaton = (alphabet, count, final, edges) => {
  const states = [];
  for (let i = 0; i < count; i++)
    states.push({ID: i + 1, Name: 'q' + i, x: 100 * i, y: 0, Radius: 30, Start: i === 0, Final: final(i), Transitions: []});
  for (const [from, to, label] of edges) {
    let t = states[from].Transitions.find(x => x.Target === to + 1);
    if (!t) states[from].Transitions.push(t = {Source: from + 1, Target: to + 1, x: 0, y: 0, Labels: []});
    t.Labels.push(label);
  }
  return {Alphabet: alphabet, StackAlphabet: ['|'], States: states};
};
// "the k-th symbol from the end is a": the DFA has 2^k states
const k = 7, last = [[0, 0, 'a'], [0, 0, 'b'], [0, 1, 'a']];
for (let i = 1; i < k; i++) last.push([i, i + 1, 'a'], [i, i + 1, 'b']);
const random = n => {
  const edges = [];
  for (let i = 0; i < n; i++) for (const c of ['a', 'b']) edges.push([i, Math.floor(rnd() * n), c]);
  return automaton(['a', 'b'], n, i => i % 3 === 1, edges);
};
const ring = automaton(['a', 'b'], 5, i => i === 4, [0, 1, 2, 3, 4].flatMap(i => [[i, (i + 1) % 5, 'a'], [i, i, 'b']]));
let grammar = 'S -> E0\n';
for (let i = 0; i < 12; i++) grammar += `E${i} -> E${i} op${i} E${i + 1} | E${i + 1}\n`;
grammar += 'E12 -> ( E0 ) | id | num | EPSILON\n';
let ll1 = '';
for (let i = 0; i < 15; i++) ll1 += `N${i} -> N${i + 1} R${i}\nR${i} -> op${i} N${i + 1} R${i} | EPSILON\n`;
ll1 += 'N15 -> ( N0 ) | id\n';
const presets = JSON.parse(fs.readFileSync(path.join(__dirname, '../tests/generator/fixtures.json'))).cases
  .filter(c => c.kind === 'preset').map(c => c.definition).sort((a, b) => b.bnf.length - a.bnf.length);
const nt = name => ({name, type: 'nt'}), t = name => ({name, type: 't'});
const calculator = {globalCode: '', lex: {rules: [{expression: '[0-9]+', name: 'num'}, {expression: '\\+', name: '+'},
  {expression: '\\*', name: '*'}, {expression: '\\(', name: '('}, {expression: '\\)', name: ')'}]}, bnf: [
  {name: 'E', rhs: [[[nt('E'), t('+'), nt('T')], '$$ = ($1 + $3) % 1000003;'], [[nt('T')], '$$ = $1;']]},
  {name: 'T', rhs: [[[nt('T'), t('*'), nt('F')], '$$ = ($1 * $3) % 1000003;'], [[nt('F')], '$$ = $1;']]},
  {name: 'F', rhs: [[[t('('), nt('E'), t(')')], '$$ = $2;'], [[t('num')], '$$ = Number($1);']]}]};
const operators = {globalCode: '', lex: {rules: [{expression: 'x', name: 'x'}]}, bnf: [{name: 'P', rhs: [[[t('x')], ''], [[t('('), nt('L0'), t(')')], '']]}]};
for (let i = 14; i >= 0; i--) {
  const next = nt(i === 14 ? 'P' : 'L' + (i + 1));
  operators.lex.rules.push({expression: 'o' + i + ';', name: 'o' + i});
  operators.bnf.unshift({name: 'L' + i, rhs: [[[nt('L' + i), t('o' + i), next], ''], [[next], '']]});
}
operators.lex.rules.push({expression: '\\(', name: '('}, {expression: '\\)', name: ')'});
const term = n => Array.from({length: n}, (_, i) => i % 5 === 4 ? `(${i}+7)` : String(i * 37 % 991)).join('+3*');
const tokens = [];
for (let i = 0; i < 25; i++) { if (i) tokens.push(i % 2 ? '+' : '*'); tokens.push('id'); }
fs.writeFileSync(process.argv[2], JSON.stringify([
  {name: 'NFA to DFA (128 states)', op: 'neaToDea', input: automaton(['a', 'b'], k + 1, i => i === k, last)},
  {name: 'Minimise DFA (40 states)', op: 'minimalDEA', input: random(40)},
  {name: 'Automaton to regular expression (5 states)', op: 'eaToRegex', input: ring},
  {name: 'Regular expression to NFA', op: 'regexToNEA', input: '((a|b)*c(0|1)+){1,3}(x|[a-d])*'.repeat(3)},
  {name: 'Grammar to Chomsky normal form', op: 'cnf', input: grammar},
  {name: 'LL(1) check (31 rules)', op: 'checkLL1', input: ll1},
  {name: 'Earley parse (49 tokens)', op: 'earley', input: {tokens, rules: 'E -> E + T | T\nT -> T * F | F\nF -> id\n'}},
  {name: 'Generate LALR(1) parser, small', op: 'lalr', input: calculator},
  {name: 'Generate LALR(1) parser, largest preset', op: 'lalr', input: presets[0]},
  {name: 'Generate LALR(1) parser, 15 operator levels', op: 'lalr', input: operators},
  {name: 'Run generated parser, 10 terms', op: 'parse', input: {definition: calculator, text: term(10)}},
  {name: 'Run generated parser, 5000 terms', op: 'parse', input: {definition: calculator, text: term(5000)}}
]));
