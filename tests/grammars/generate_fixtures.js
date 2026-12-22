// Records tokens, derivation trees, their layout and all derivation steps of the ORIGINAL grammar editor.
// usage: node tests/grammars/generate_fixtures.js <path to a FLACI checkout> tests/grammars/fixtures.json
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');
const [root, outFile] = process.argv.slice(2);
const c = require('../generator/original.js')(root);
for (const file of ['libs/earley/earley2.js', 'libs/JSTreeGraph/JSTreeGraph.js'])
  vm.runInContext(fs.readFileSync(path.join(root, file), 'utf8'), c, {filename: file});

// the body of AGrammar.refreshDerivationTree, drawing replaced by the layout alone
const controller = fs.readFileSync(path.join(root, 'views/kfgedit/kfgedit.js'), 'utf8');
const start = controller.indexOf('self.refreshDerivationTree = function(){');
const end = controller.indexOf('self.derivationTreeIndex = 0;', start);
vm.runInContext(`function installRefresh(self) { ${controller.slice(start, end)} }
  var document = {getElementById: function() { return null; }};
  DrawTree = function(options) { PrepareNode(options.RootNode); PerformLayoutH(options.RootNode); };`, c);

let seed = 4711;
const rnd = () => ((seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff) / 0x7fffffff);
const int = n => Math.floor(rnd() * n), pick = a => a[int(a.length)];
c.Math.random = rnd;

const plain = x => JSON.parse(JSON.stringify(x));
const name = content => ['EPSILON', '&epsilon;', ''].includes(String(content)) ? '' : String(content);
const asText = t => t.Nodes.length ? [name(t.Content), t.Nodes.map(asText)] : name(t.Content);
const flat = (t, f, out = []) => { out.push(f(t)); t.Nodes.forEach(n => flat(n, f, out)); return out; };
const form = html => html.replace(/<span class="(n?t)">(.*?)<\/span>/g, '$1:$2').replace(/&nbsp;/g, '').trim();

function derivations(grammar, tree) {
  const result = {};
  for (const right of [false, true]) {
    const self = {ID: 0, terminals: grammar.terminals, nonterminals: grammar.nonterminals, rightDerivation: right,
                  derivationTrees: [tree], derivationTreeIndex: 0, derivationTreeStep: -1};
    c.installRefresh(self);
    self.refreshDerivationTree();                      // the complete tree is always shown first
    const list = self.derivationList.map(e => [form(e.current), form(e.rule)]);
    const steps = [];
    do {
      self.derivationTreeStep++;
      self.refreshDerivationTree();
      steps.push([self.derivationTreeStep, self.derivationList.length, form(self.derivationList.at(-1).current),
                  flat(tree, t => /invisible/.test(t.Class) ? 0 : 1).join('')]);
    } while (self.derivationTreeStep >= 0);
    result[right ? 'right' : 'left'] = {list, steps};
  }
  result.layout = flat(tree, t => [t.Left, t.Top]);
  return result;
}

const cases = [];
function record(text, word) {
  const grammar = c.parseBNF(text), entry = {text, word};
  cases.push(entry);
  let generated;
  try {
    const parser = c.Jison.Generator(c.VCC2JISON(JSON.stringify(grammar)), {type: 'lalr'});
    const runner = parser.createParser(), tokens = [];
    generated = parser.generate({moduleType: 'js', globalCode: ''});
    const lexer = runner.lexer.setInput(word.replace(/ /g, '\u00A0'));
    for (;;) {
      const token = runner.terminals_[lexer.lex()];
      if (!token || token === 'EOF') break;
      tokens.push(token);
    }
    entry.tokens = tokens;
  } catch (e) { entry.error = e.message; return; }
  const earley = new c.Earley2(grammar, entry.tokens);
  entry.success = earley.parse();
  if (!entry.success) return;
  try {
    const trees = plain(earley.getDerivationTrees());
    entry.count = trees.length;
    entry.trees = trees.slice(0, 40).map(asText);
    Object.assign(entry, derivations(grammar, trees[trees.length >> 1]));
  } catch (e) {
    if (!/call stack/i.test(String(e))) throw e;
    entry.tooMany = true;
    c.runInput = word.replace(/ /g, '\u00A0');
    const r = c.run(generated, c.runInput);
    if (r.error) entry.lalrError = r.error; else entry.lalr = asText(JSON.parse(r.value));
  }
}

const fixed = [
  ['E -> E + E | E * E | ( E ) | id', ['id+id*id', 'id+id*id+id*id', '(id)', '', 'id + id', 'id-', 'id+']],
  ['S -> S S | a | EPSILON', ['a', 'aa', '']],
  ['S -> S | a', ['a']],
  ['S -> A S B | EPSILON\nA -> a | EPSILON\nB -> b', ['ab', 'aabb', 'b', '', 'a']],
  ["S -> 'x y' S | 'x' | ' ' S", ['x yx', ' x', 'x y x', 'x\tx']],
  ['S -> ASCII S | EPSILON', ['a!', 'a b']],
  ['S -> b S | ASCII S | EPSILON', ['abab']],
  ['S -> A S | A\nA -> a ... c', ['abc', 'abd']],
  ['S -> S S S | S S | a', ['aaaa', 'aaaaaa']],
  ['Start -> EPSILON', ['', 'x']],
  ['S -> a EPSILON S | EPSILON b', ['aab']],
  ['S -> a\nS -> b S', ['bba']],
  ['Stmt -> if Expr then Stmt | if Expr then Stmt else Stmt | x\nExpr -> y',
    ['if y then if y then x else x', 'if y then x\n\nelse ?', 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa', 'ifythen ifythen ifythenxelsexy?zz']],
];
for (const [text, words] of fixed) words.forEach(word => record(text, word));

for (let i = 0; i < 1200; i++) {
  const nts = ['S', 'A', 'Bc'].slice(0, 1 + int(3)), ts = ['a', 'b', 'ab', "'c d'"].slice(0, 2 + int(3));
  const text = nts.map(n => n + ' -> ' + Array.from({length: 1 + int(3)}, () => i % 2 && rnd() < 0.2 ? 'EPSILON'
    : Array.from({length: 1 + int(3)}, () => rnd() < 0.45 ? pick(nts) : pick(ts)).join(' ')).join(' | ')).join('\n') + '\n';
  let word = Array.from({length: int(6)}, () => pick(ts).replace(/'/g, '')).join('');
  if (rnd() < 0.85) try { word = c.generateGrammarRandomWord(c.parseBNF(text).bnf).join('').replace(/\u00A0/g, ' '); } catch (e) { /* endless recursion */ }
  if (word.length <= 9) record(text, word);
}
fs.writeFileSync(outFile, '[\n' + cases.map(x => JSON.stringify(x)).join(',\n') + '\n]\n');
const count = f => cases.filter(f).length;
console.log(`${cases.length} cases: ${count(x => x.trees)} with trees (${count(x => x.count > 1)} ambiguous), `
  + `${count(x => x.tooMany)} infinite (${count(x => x.lalr !== undefined)} with LALR tree), `
  + `${count(x => x.success === false)} rejected, ${count(x => x.error)} lexical errors`);
