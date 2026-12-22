// Records what the ORIGINAL generators of FLACI produce for many compiler definitions.
// usage: node tests/generator/generate_fixtures.js <path to a FLACI checkout> tests/generator/fixtures.json
'use strict';
const fs = require('fs');
const [root, outFile] = process.argv.slice(2);
const flaci = require('./original.js')(root);

let seed = 4711;                                     // reproducible inputs
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) / 0x7fffffff);
const int = n => Math.floor(rnd() * n), pick = a => a[int(a.length)];
const regex = s => s.replace(/[-[\]/{}()*+?.\\^$|]/g, '\\$&');
const t = name => ({name, type: 't'}), nt = name => ({name, type: 'nt'});

// The constant runtime is stored only once.
const sample = flaci.lalr({lex: {rules: [{name: 'a', expression: 'a'}]}, bnf: [{name: 'S', rhs: [[[t('a')], '']]}]}).code;
const lexerStart = sample.indexOf('/* Jison generated lexer */');
const parserRuntime = sample.slice(sample.indexOf('parseError: function'), lexerStart);
const lexerRuntime = sample.slice(lexerStart, sample.indexOf('lexer.performAction = '));
const pack = code => code.replace(parserRuntime, () => '@PARSER@').replace(lexerRuntime, () => '@LEXER@');

const cases = [];
function record(kind, definition, inputs) {
  const c = {kind, definition: JSON.parse(JSON.stringify(definition)), inputs};
  try {
    const r = flaci.lalr(definition);
    Object.assign(c, {code: pack(r.code), log: r.log, conflicts: r.conflicts,
                      // the original omits the cells of a rule called error, but not its caption
                      table: definition.bnf.some(rule => rule.name === 'error') ? null : r.table,
                      results: inputs.map(input => flaci.run(r.code, input))});
  } catch (e) { c.error = String(e); }
  if (kind !== 'special') {                          // LL(1) output of odd names is not valid JavaScript
    try {
      const code = flaci.VCC2LL1Parser(JSON.stringify(definition));
      const empty = definition.lex.rules.some(r => { try { return new RegExp(r.expression).test(''); } catch (e) { return true; } });
      c.ll1 = {code, results: empty ? null : inputs.map(input => flaci.run(code, input))};
      if (empty) c.ll1 = null;                       // the original loops forever
    } catch (e) { c.ll1 = {error: String(e)}; }
  } else c.ll1 = null;
  cases.push(c);
}

function randomDefinition(kind) {
  const special = ["'", 'a"b', '<', '->', '|', '\\', '$', '$x', 'x\u00A0y', '=', '!', '#', '7', '42', 'ε', '/', '/*', 'yytext', '\u00A0'];
  const names = kind === 'special' ? special : ['a', 'b', 'c', 'Num', 'id'];
  const tokens = [];
  for (let n = 1 + int(5); n > 0; n--) { const x = pick(names); if (!tokens.includes(x)) tokens.push(x); }
  const rules = ['S', 'A', 'Bc', 'D-e', 'F'].slice(0, 1 + int(5));
  if (kind === 'special' && rnd() < 0.2) rules.push(pick(['1', 'error', 'x y', 'rule"1']));
  const actions = ['', '', '', '  ', '$$ = "(" + $1 + ")";', '$$ = [$1,$2].join("-");', 'return $1;', '$$ = $S + $S2;',
                   '$$ = $foo + $0;', '// comment', '$$ = {v: $1};', 'if($1 == "a") { $$ = $1; } else $$ = "$$$1";'];
  const useEOF = rnd() < 0.2;
  const bnf = rules.map((name, i) => {
    const rhs = [];
    for (let k = 1 + int(3); k > 0; k--) {
      const seq = [];
      for (let m = int(5); m > 0; m--) seq.push(rnd() < 0.4 ? nt(pick(rules)) : t(pick(tokens)));
      if (useEOF && i === 0) seq.push(t('EOF'));
      rhs.push([seq, kind === 'plain' ? '' : pick(actions)]);
    }
    return {name, rhs};
  });
  const lex = {rules: tokens.map(name => ({expression: name === 'Num' ? '[0-9]+' : name === 'id' ? '[x-z][a-z]*' : regex(name), name}))};
  if (rnd() < 0.6) lex.rules.push({expression: '[ \\t\\r\\n]', name: 'IGNORE'});
  if (rnd() < 0.2) lex.rules.push({expression: kind === 'special' ? 'q[/]/\\/' : 'q[/]\\/', name: 'unused'});
  const definition = {bnf, lex};
  if (rnd() < 0.3) definition.globalCode = 'var counter = 0;\nfunction next() { return ++counter; }';
  return definition;
}
function randomInputs(definition) {
  const text = {Num: '12', id: 'xab'}, inputs = [''];
  const names = definition.lex.rules.map(r => r.name).filter(n => n !== 'IGNORE');
  for (let k = 0; k < 5; k++) {
    let s = '';
    for (let m = int(7); m > 0; m--) { const n = pick(names); s += (text[n] || n) + pick(['', '', ' ', '\n']); }
    inputs.push(s);
  }
  for (let k = 0; k < 3; k++) inputs.push(derive(definition, text));
  return inputs.concat('?');
}
/// Random word of the grammar, so that successful parses are tested, too.
function derive(definition, text) {
  let budget = 60;
  const expand = name => {
    const rule = definition.bnf.find(r => r.name === name);
    if (!rule || --budget < 0) return '';
    const rhs = budget < 30 ? rule.rhs.reduce((a, b) => a[0].length <= b[0].length ? a : b) : pick(rule.rhs);
    return rhs[0].map(s => s.type === 'nt' ? expand(s.name) : s.name === 'EOF' ? '' : text[s.name] || s.name).join('');
  };
  return expand(definition.bnf[0].name);
}

for (let i = 0; i < 400; i++) {
  const kind = ['plain', 'actions', 'actions', 'special'][i % 4], definition = randomDefinition(kind);
  record(kind, definition, randomInputs(definition));
}

const expression = operators => ({
  lex: {rules: [{name: 'Num', expression: '[0-9]+(\\.[0-9]+)?'}, ...operators.map(o => ({name: o, expression: regex(o)})),
                {name: '(', expression: '\\('}, {name: ')', expression: '\\)'}, {name: 'IGNORE', expression: '\\s'}]},
  bnf: [{name: 'e', rhs: [...operators.map(o => [[nt('e'), t(o), nt('e')], `$$ = parseFloat($e1) ${o} parseFloat($e2);`]),
                          [[t('('), nt('e'), t(')')], '$$ = $2;'], [[t('Num')], '$$ = parseFloat($Num);']]}]});
for (const o of [['+'], ['+', '-'], ['+', '-', '*', '/']])
  record('plain2', expression(o), ['1+2', '2*(3+4)', '1 - 2 - 3', '1+', '(1', '1..2', '10/4', '1\n+\n\n+ 2', '1+1+1+1+1+1+1+1+1+1+x']);

const word = {name: 'w', expression: 'a'};
const S = rhs => [{name: 'S', rhs}];
record('edge', {lex: {rules: [word]}, bnf: []}, []);
record('edge', {lex: {rules: []}, bnf: S([[[], '']])}, ['', 'a']);
record('edge', {lex: {rules: [word]}, bnf: S([])}, ['']);
record('edge', {lex: {rules: [word]}, bnf: [{name: 'S', rhs: [[[nt('A'), t('w')], '']]}, {name: 'A', rhs: []}]}, ['a']);
record('edge', {lex: {rules: [word]}, bnf: [...S([[[t('w')], '']]), ...S([[[], '']])]}, ['', 'a']);
record('edge', {lex: {rules: [word]}, bnf: S([[[nt('missing'), t('w')], '']])}, ['a']);
record('edge', {lex: {rules: [word, {name: 'e', expression: ''}]}, bnf: S([[[t('w'), t('e')], ''], [[t('w')], '']])}, ['a', 'b']);
record('edge', {lex: {rules: [word]}, bnf: S([[[t('w'), t(''), t('w')], ''], [[t('w')], '']])}, ['a', 'aa']);
record('edge', {lex: {rules: [word]}, bnf: S([[[t('w'), nt('S')], ''], [[t('error')], ''], [[], '']])}, ['aa', 'ab']);
record('edge', {lex: {rules: [{name: 'w', expression: 'a('}]}, bnf: S([[[t('w')], '']])}, []);
record('edge', {lex: {rules: [word]}, bnf: S([[[t('w')], '$$ = (;']])}, []);
record('edge', {lex: {rules: [word]}, bnf: S([[[t('w')], 'throw "text";'], [[t('w'), t('w')], 'undefinedFunction($1);']])}, ['a', 'aa']);
record('special', {lex: {rules: [{name: 'w', expression: 'a/[/\\]/]\\/\n\\\n\r\u2028'}]}, bnf: S([[[t('w')], '']])}, ['a']);
record('edge', {lex: {rules: [{name: 'x', expression: '.'}]}, bnf: S([[[t('x')], '$$ = "\u00fc\u20ac\ud83d\ude00";']])}, ['\u00fc', '\ud83d\ude00']);
// two rules with equal right hand sides share their lookaheads in Jison
record('edge', {lex: {rules: 'abcd'.split('').map(x => ({name: x, expression: x}))}, bnf: [
  {name: 'S', rhs: [[[t('a'), nt('A'), t('c')], ''], [[t('b'), nt('B'), t('d')], '']]},
  {name: 'A', rhs: [[[t('d')], '']]}, {name: 'B', rhs: [[[t('d')], '']]}]}, ['adc', 'bdd', 'add']);
// not SLR, but LALR
record('edge', {lex: {rules: [{name: '=', expression: '='}, {name: '*', expression: '\\*'}, {name: 'id', expression: '\\w'}]}, bnf: [
  {name: 'S', rhs: [[[nt('L'), t('='), nt('R')], ''], [[nt('R')], '']]},
  {name: 'L', rhs: [[[t('*'), nt('R')], ''], [[t('id')], '']]}, {name: 'R', rhs: [[[nt('L')], '']]}]}, ['*x=y', '**x', 'x=']);

for (const p of flaci.predefinedCompilers)
  record('preset', JSON.parse(p.JSON), []);

fs.writeFileSync(outFile, JSON.stringify({parserRuntime, lexerRuntime}).slice(0, -1) + ',"cases":[\n'
  + cases.map(x => JSON.stringify(x)).join(',\n') + '\n]}\n');
const count = f => cases.filter(f).length;
console.log(cases.length + ' definitions, ' + count(c => c.error) + ' invalid, ' + count(c => c.conflicts) + ' with conflicts, '
  + count(c => c.ll1 && c.ll1.code) + ' LL(1), ' + cases.flatMap(c => c.results || []).length + ' parses, '
  + cases.flatMap(c => c.results || []).filter(r => r.error).length + ' of them with errors');
