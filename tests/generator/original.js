// Loads the ORIGINAL compiler generators of FLACI into a node context.
'use strict';
const fs = require('fs'), path = require('path'), vm = require('vm');

module.exports = root => {
  const c = vm.createContext({console: {log() {}, error() {}}, Math: Object.create(Math)});
  c.window = c;
  c.$ = {trim: s => (s == null ? '' : String(s)).replace(/^[\s\uFEFF\xA0]+|[\s\uFEFF\xA0]+$/g, '')};
  const load = file => vm.runInContext(fs.readFileSync(path.join(root, file), 'utf8').replace(/\r\n/g, '\n'), c, {filename: file});
  ['jison/lexer', 'jison/util/typal', 'jison/util/set', 'jison', 'atocc', 'bnfparser']
    .forEach(f => load('libs/jison/' + f + '.js'));
  ['checkLL1Grammar', 'linkedBNF', 'LL1parser'].forEach(f => load('libs/transformations/' + f + '.js'));
  load('views/tdiag/predefined.js');
  vm.runInContext('function escapeRegExp(s){return s.replace(/[\\-\\[\\]\\/\\{\\}\\(\\)\\*\\+\\?\\.\\\\\\^\\$\\|]/g,"\\\\$&");}', c);

  /// What ACompiler.buildParser and run of tdiag.js do.
  c.lalr = definition => {
    let log = '';
    c.Jison.print = (...args) => { log += args.join('') + '\n'; };
    const j = c.VCC2JISON(JSON.stringify(definition));
    const parser = c.Jison.Generator(j, {type: 'lalr'});
    return {code: parser.generate({moduleType: 'js', globalCode: j.globalCode}), log,
            conflicts: parser.conflicts, table: c.lrTable(parser)};
  };
  c.run = (code, input) => {
    try {
      const value = vm.runInContext('(function(input){' + code + '\nreturn parser.parse(input);})', c)(input);
      return {value: typeof value === 'string' ? value : JSON.stringify(value) ?? 'undefined'};
    } catch (e) { return {error: String(e)}; }
  };
  return c;
};
