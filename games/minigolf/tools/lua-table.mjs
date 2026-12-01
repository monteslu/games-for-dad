// lua-table.mjs: a tiny Lua table reader: enough for the literal tables levels.lua holds (numbers, strings, booleans, nested
// tables, `key = value` and positional entries). Anything else is an error, never a guess.
export function parseLua(text) {
  text = text.replace(/--[^\n]*/g, '');
  let i = text.indexOf('return');
  if (i < 0) throw new Error('no return in levels.lua');
  i += 6;
  const ws = () => { while (i < text.length && /\s/.test(text[i])) i++; };
  function value() {
    ws();
    const c = text[i];
    if (c === '{') return table();
    if (c === '"') {
      const j = text.indexOf('"', i + 1);
      const s = text.slice(i + 1, j);
      i = j + 1;
      return s;
    }
    const m = /^(-?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?|true|false)/.exec(text.slice(i));
    if (!m) throw new Error(`unexpected token at ${i}: ${text.slice(i, i + 30)}`);
    i += m[0].length;
    if (m[0] === 'true') return true;
    if (m[0] === 'false') return false;
    return Number(m[0]);
  }
  function table() {
    i++; // {
    const arr = [];
    const obj = {};
    let isObj = false;
    for (;;) {
      ws();
      if (text[i] === '}') { i++; break; }
      const m = /^([A-Za-z_][A-Za-z0-9_]*)\s*=/.exec(text.slice(i));
      if (m) {
        i += m[0].length;
        obj[m[1]] = value();
        isObj = true;
      } else {
        arr.push(value());
      }
      ws();
      if (text[i] === ',') i++;
    }
    if (isObj && arr.length) throw new Error('mixed table');
    return isObj ? obj : arr;
  }
  return value();
}

