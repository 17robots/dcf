// Lightweight pure-JS DCF preview parser, schema validator & canonical formatter
// for the interactive home-page playground (zero dependencies).
(function () {
  "use strict";
  var dataEl = document.getElementById("dcf-play-data");
  var schemaEl = document.getElementById("dcf-play-schema");
  var outEl = document.getElementById("dcf-play-out");
  var termOut = document.getElementById("hero-term-out");
  var fmtBtn = document.getElementById("dcf-play-fmt");
  var resetBtn = document.getElementById("dcf-play-reset");
  var modeBtns = Array.prototype.slice.call(document.querySelectorAll("[data-play-mode]"));
  if (!dataEl || !schemaEl || !outEl) return;

  var defaultData = dataEl.value;
  var defaultSchema = schemaEl.value;
  var viewMode = "check";

  var DUR_UNITS = { ns: 1, us: 1e3, ms: 1e6, s: 1e9, m: 60e9, h: 3600e9, d: 86400e9 };
  var SIZE_UNITS = { B: 1, KiB: 1024, MiB: 1048576, GiB: 1073741824, TiB: 1099511627776 };
  var INT_BOUNDS = {
    i8: [-128, 127], i16: [-32768, 32767], i32: [-2147483648, 2147483647],
    i64: [-9007199254740991, 9007199254740991], int: [-9007199254740991, 9007199254740991],
    u8: [0, 255], u16: [0, 65535], u32: [0, 4294967295], u64: [0, 9007199254740991]
  };

  function editDist(a, b) {
    a = a.toLowerCase(); b = b.toLowerCase();
    var m = a.length, n = b.length;
    if (Math.abs(m - n) > 3) return 99;
    var dp = [];
    for (var i = 0; i <= m; i++) {
      dp[i] = [i];
      for (var j = 1; j <= n; j++) dp[i][j] = i === 0 ? j : 0;
    }
    for (var i2 = 1; i2 <= m; i2++) {
      for (var j2 = 1; j2 <= n; j2++) {
        var cost = a[i2 - 1] === b[j2 - 1] ? 0 : 1;
        var best = Math.min(dp[i2 - 1][j2] + 1, dp[i2][j2 - 1] + 1, dp[i2 - 1][j2 - 1] + cost);
        if (i2 > 1 && j2 > 1 && a[i2 - 1] === b[j2 - 2] && a[i2 - 2] === b[j2 - 1]) {
          best = Math.min(best, dp[i2 - 2][j2 - 2] + 1);
        }
        dp[i2][j2] = best;
      }
    }
    return dp[m][n];
  }

  function suggest(target, candidates) {
    var best = "", bestD = 4;
    for (var i = 0; i < candidates.length; i++) {
      var c = candidates[i];
      var lim = Math.max(target.length, c.length) <= 3 ? 1 : (Math.max(target.length, c.length) <= 6 ? 2 : 3);
      var d = editDist(target, c);
      if (d <= lim && d < bestD) { bestD = d; best = c; }
    }
    return best;
  }

  function tokenize(src) {
    var toks = [], i = 0, line = 1, col = 1;
    function push(type, val, l, c, raw) { toks.push({ type: type, val: val, line: l, col: c, raw: raw || val }); }
    while (i < src.length) {
      var ch = src[i];
      if (ch === " " || ch === "\t" || ch === "\r") { i++; col++; continue; }
      if (ch === "\n") { push("nl", "\n", line, col); i++; line++; col = 1; continue; }
      if (ch === "/" && src[i + 1] === "/") {
        while (i < src.length && src[i] !== "\n") { i++; col++; }
        continue;
      }
      var l0 = line, c0 = col;
      if (ch === "{" || ch === "}" || ch === "[" || ch === "]" || ch === "=" || ch === ":" || ch === "," || ch === "?" || ch === "|") {
        push(ch, ch, l0, c0); i++; col++; continue;
      }
      if (ch === '"') {
        i++; col++;
        var s = "", closed = false;
        while (i < src.length && src[i] !== "\n") {
          if (src[i] === "\\" && i + 1 < src.length) {
            var n = src[i + 1];
            s += n === "n" ? "\n" : n === "t" ? "\t" : n === "r" ? "\r" : n;
            i += 2; col += 2; continue;
          }
          if (src[i] === '"') { i++; col++; closed = true; break; }
          s += src[i]; i++; col++;
        }
        if (!closed) throw { line: l0, col: c0, msg: "unterminated string literal" };
        push("str", s, l0, c0, '"' + s + '"');
        continue;
      }
      var start = i;
      while (i < src.length && !/[\s{}\[\]=:,?|"]/.test(src[i])) {
        if (src[i] === "/" && src[i + 1] === "/") break;
        i++; col++;
      }
      var word = src.slice(start, i);
      push("word", word, l0, c0, word);
    }
    return toks;
  }

  function parseScalar(tok) {
    if (tok.type === "str") return { kind: "string", val: tok.val, text: tok.raw, line: tok.line, col: tok.col };
    var w = tok.val;
    if (w === "true" || w === "false") return { kind: "bool", val: w === "true", text: w, line: tok.line, col: tok.col };
    var dm = /^(\d+(?:_\d+)*)(ns|us|ms|s|m|h|d)$/.exec(w);
    if (dm) {
      var dn = Number(dm[1].replace(/_/g, "")) * DUR_UNITS[dm[2]];
      return { kind: "duration", val: dn, text: w, line: tok.line, col: tok.col };
    }
    var sm = /^(\d+(?:_\d+)*)(B|KiB|MiB|GiB|TiB)$/.exec(w);
    if (sm) {
      var sn = Number(sm[1].replace(/_/g, "")) * SIZE_UNITS[sm[2]];
      return { kind: "size", val: sn, text: w, line: tok.line, col: tok.col };
    }
    if (/^-?(?:0|[1-9][0-9_]*)$/.test(w)) {
      return { kind: "int", val: Number(w.replace(/_/g, "")), text: w, line: tok.line, col: tok.col };
    }
    if (/^-?(?:0|[1-9][0-9_]*)\.[0-9][0-9_]*$/.test(w)) {
      return { kind: "float", val: Number(w.replace(/_/g, "")), text: w, line: tok.line, col: tok.col };
    }
    return { kind: "string", val: w, text: w, line: tok.line, col: tok.col };
  }

  function parseData(src) {
    var toks = tokenize(src), pos = 0;
    function peek() { return toks[pos]; }
    function skipNl() { while (peek() && peek().type === "nl") pos++; }
    function parseVal() {
      skipNl();
      var t = peek();
      if (!t) throw { line: 1, col: 1, msg: "expected a value" };
      if (t.type === "{") { pos++; return parseTable("}", t.line, t.col); }
      if (t.type === "[") {
        pos++;
        var items = [];
        skipNl();
        while (peek() && peek().type !== "]") {
          items.push(parseVal());
          if (peek() && peek().type === ",") pos++;
          skipNl();
        }
        if (!peek() || peek().type !== "]") throw { line: t.line, col: t.col, msg: 'expected "]" to close list' };
        pos++;
        return { kind: "list", items: items, line: t.line, col: t.col };
      }
      if (t.type === "str" || t.type === "word") { pos++; return parseScalar(t); }
      throw { line: t.line, col: t.col, msg: 'unexpected token "' + t.val + '"' };
    }
    function setPath(tbl, segs, val, keyTok) {
      var cur = tbl;
      for (var s = 0; s < segs.length - 1; s++) {
        var k = segs[s];
        if (!cur.map[k]) {
          var sub = { kind: "table", entries: [], map: {}, line: keyTok.line, col: keyTok.col };
          cur.entries.push({ key: k, val: sub, line: keyTok.line, col: keyTok.col });
          cur.map[k] = sub;
        }
        cur = cur.map[k];
      }
      var leaf = segs[segs.length - 1];
      if (cur.map[leaf]) throw { line: keyTok.line, col: keyTok.col, msg: 'duplicate key "' + leaf + '"' };
      cur.entries.push({ key: leaf, val: val, line: keyTok.line, col: keyTok.col });
      cur.map[leaf] = val;
    }
    function parseTable(close, l0, c0) {
      var tbl = { kind: "table", entries: [], map: {}, line: l0, col: c0 };
      skipNl();
      while (peek() && (!close || peek().type !== close)) {
        var kt = peek();
        if (kt.type !== "word" && kt.type !== "str") throw { line: kt.line, col: kt.col, msg: "expected a key" };
        pos++;
        var segs = kt.type === "word" ? kt.val.split(".") : [kt.val];
        var next = peek();
        var val;
        if (next && next.type === "=") { pos++; val = parseVal(); }
        else if (next && next.type === "{") { pos++; val = parseTable("}", next.line, next.col); }
        else throw { line: kt.line, col: kt.col, msg: 'expected "=" or "{" after key "' + kt.val + '"' };
        setPath(tbl, segs, val, kt);
        if (peek() && peek().type === ",") pos++;
        skipNl();
      }
      if (close) {
        if (!peek() || peek().type !== close) throw { line: l0, col: c0, msg: 'expected "}" to close table' };
        pos++;
      }
      return tbl;
    }
    return parseTable(null, 1, 1);
  }

  function parseSchema(src) {
    var toks = tokenize(src), pos = 0, aliases = {};
    function peek() { return toks[pos]; }
    function skipNl() { while (peek() && peek().type === "nl") pos++; }
    function cloneRule(r) { return Object.assign({}, r); }
    function parseModifiers(rule) {
      while (peek() && peek().type === "word" && (peek().val === "min" || peek().val === "max" || peek().val === "format")) {
        var mod = peek().val; pos++;
        var arg = peek();
        if (!arg) throw { line: 1, col: 1, msg: mod + " requires an argument" };
        pos++;
        if (mod === "min") rule.min = parseScalar(arg);
        else if (mod === "max") rule.max = parseScalar(arg);
        else rule.format = arg.val;
      }
    }
    function parseType() {
      skipNl();
      var t = peek();
      if (!t) throw { line: 1, col: 1, msg: "expected a type" };
      if (t.type === "{") { pos++; return parseFields("}"); }
      if (t.type === "[") {
        pos++;
        var item = parseType();
        parseModifiers(item);
        skipNl();
        if (!peek() || peek().type !== "]") throw { line: t.line, col: t.col, msg: 'expected "]"' };
        pos++;
        return { kind: "list", item: item };
      }
      if (t.type === "word" && t.val === "map") {
        pos++;
        if (peek() && peek().type === "{") {
          pos++;
          var valT = parseType();
          parseModifiers(valT);
          skipNl();
          if (!peek() || peek().type !== "}") throw { line: t.line, col: t.col, msg: 'expected "}"' };
          pos++;
          return { kind: "map", value: valT };
        }
      }
      if (t.type === "word" || t.type === "str") {
        pos++;
        if (peek() && peek().type === "|") {
          var choices = [parseScalar(t)];
          while (peek() && peek().type === "|") {
            pos++; skipNl();
            var ct = peek();
            if (!ct) throw { line: t.line, col: t.col, msg: "expected choice value" };
            pos++;
            choices.push(parseScalar(ct));
          }
          return { kind: "choice", choices: choices };
        }
        if (aliases[t.val]) return cloneRule(aliases[t.val]);
        return { kind: t.val };
      }
      throw { line: t.line, col: t.col, msg: 'unexpected token "' + t.val + '"' };
    }
    function parseFields(close) {
      var fields = {}, order = [];
      skipNl();
      while (peek() && (!close || peek().type !== close)) {
        var t = peek();
        if (!close && t.type === "word" && t.val === "type" && toks[pos + 1] && toks[pos + 1].type === "word" && toks[pos + 2] && toks[pos + 2].type === "=") {
          pos++;
          var aname = peek().val; pos += 2;
          var ar = parseType();
          parseModifiers(ar);
          aliases[aname] = ar;
          skipNl();
          continue;
        }
        if (t.type !== "word" && t.type !== "str") throw { line: t.line, col: t.col, msg: "expected field name" };
        var fname = t.val; pos++;
        var opt = false;
        if (peek() && peek().type === "?") { opt = true; pos++; }
        if (!peek() || peek().type !== ":") throw { line: t.line, col: t.col, msg: 'expected ":" after "' + fname + '"' };
        pos++;
        var rule = parseType();
        if (peek() && peek().type === "=") {
          pos++;
          var defTok = peek();
          if (defTok) { pos++; rule.defaultVal = parseScalar(defTok); }
        }
        parseModifiers(rule);
        rule.optional = opt;
        rule.required = !opt && !rule.defaultVal;
        fields[fname] = rule;
        order.push(fname);
        if (peek() && peek().type === ",") pos++;
        skipNl();
      }
      if (close) {
        if (!peek() || peek().type !== close) throw { line: 1, col: 1, msg: 'expected "}"' };
        pos++;
      }
      return { kind: "table", fields: fields, order: order };
    }
    return parseFields(null);
  }

  function checkValue(v, rule, path, errs) {
    if (!rule || rule.kind === "any") return;
    if (rule.kind === "choice") {
      var ok = rule.choices.some(function (c) { return c.kind === v.kind && c.val === v.val; });
      if (!ok) {
        var names = rule.choices.map(function (c) { return c.kind === "string" ? '"' + c.val + '"' : c.text; });
        var got = v.kind === "string" ? '"' + v.val + '"' : v.text;
        var hint = v.kind === "string" ? suggest(String(v.val), rule.choices.map(function (c) { return String(c.val); })) : "";
        var msg = "expected one of " + names.join(", ") + ", got " + got + (hint ? ' — did you mean "' + hint + '"?' : "");
        errs.push({ line: v.line, col: v.col, path: path, msg: msg });
      }
      return;
    }
    if (rule.kind === "table") {
      if (v.kind !== "table") { errs.push({ line: v.line, col: v.col, path: path, msg: "expected table, found " + v.kind }); return; }
      for (var i = 0; i < v.entries.length; i++) {
        var e = v.entries[i], p = path ? path + "." + e.key : e.key;
        if (!rule.fields[e.key]) {
          var khint = suggest(e.key, rule.order);
          errs.push({ line: e.line, col: e.col, path: p, msg: 'no rule for key "' + e.key + '"' + (khint ? ' — did you mean "' + khint + '"?' : "") });
        } else {
          checkValue(e.val, rule.fields[e.key], p, errs);
        }
      }
      for (var j = 0; j < rule.order.length; j++) {
        var rk = rule.order[j];
        if (rule.fields[rk].required && !v.map[rk]) {
          errs.push({ line: v.line, col: v.col, path: path, msg: 'missing required key "' + rk + '"' });
        }
      }
      return;
    }
    if (rule.kind === "list") {
      if (v.kind !== "list") { errs.push({ line: v.line, col: v.col, path: path, msg: "expected list, found " + v.kind }); return; }
      for (var li = 0; li < v.items.length; li++) checkValue(v.items[li], rule.item, path + "[" + li + "]", errs);
      return;
    }
    if (rule.kind === "map") {
      if (v.kind !== "table") { errs.push({ line: v.line, col: v.col, path: path, msg: "expected map, found " + v.kind }); return; }
      for (var mi = 0; mi < v.entries.length; mi++) checkValue(v.entries[mi].val, rule.value, path ? path + "." + v.entries[mi].key : v.entries[mi].key, errs);
      return;
    }
    if (INT_BOUNDS[rule.kind]) {
      if (v.kind !== "int") { errs.push({ line: v.line, col: v.col, path: path, msg: "expected " + rule.kind + ", found " + v.kind }); return; }
      var b = INT_BOUNDS[rule.kind];
      if (v.val < b[0] || v.val > b[1]) {
        errs.push({ line: v.line, col: v.col, path: path, msg: v.text + " is out of range for " + rule.kind });
        return;
      }
      if (rule.min && v.val < rule.min.val) errs.push({ line: v.line, col: v.col, path: path, msg: "the value is below the minimum " + rule.min.text });
      if (rule.max && v.val > rule.max.val) errs.push({ line: v.line, col: v.col, path: path, msg: "the value is above the maximum " + rule.max.text });
      return;
    }
    if (rule.kind === "string") {
      if (v.kind !== "string") { errs.push({ line: v.line, col: v.col, path: path, msg: "expected string, found " + v.kind }); return; }
      if (rule.min && v.val.length < rule.min.val) errs.push({ line: v.line, col: v.col, path: path, msg: "the length is below the minimum " + rule.min.text });
      if (rule.max && v.val.length > rule.max.val) errs.push({ line: v.line, col: v.col, path: path, msg: "the length is above the maximum " + rule.max.text });
      return;
    }
    if (rule.kind === "duration" || rule.kind === "size" || rule.kind === "bool") {
      if (v.kind !== rule.kind) { errs.push({ line: v.line, col: v.col, path: path, msg: "expected " + rule.kind + ", found " + v.kind }); return; }
      if (rule.min && v.val < rule.min.val) errs.push({ line: v.line, col: v.col, path: path, msg: "the value is below the minimum " + rule.min.text });
      if (rule.max && v.val > rule.max.val) errs.push({ line: v.line, col: v.col, path: path, msg: "the value is above the maximum " + rule.max.text });
    }
  }

  function toJs(v) {
    if (v.kind === "table") {
      var o = {};
      v.entries.forEach(function (e) { o[e.key] = toJs(e.val); });
      return o;
    }
    if (v.kind === "list") return v.items.map(toJs);
    return v.val;
  }

  function formatDcf(v, indent) {
    var pad = new Array(indent + 1).join(" ");
    if (v.kind === "table") {
      return v.entries.map(function (e) {
        if (e.val.kind === "table") {
          return pad + e.key + " {\n" + formatDcf(e.val, indent + 2) + "\n" + pad + "}";
        }
        return pad + e.key + " = " + formatDcf(e.val, indent);
      }).join("\n");
    }
    if (v.kind === "list") {
      if (v.items.length === 0) return "[]";
      if (v.items.some(function (it) { return it.kind === "table"; })) {
        return "[\n" + v.items.map(function (it) {
          if (it.kind === "table") {
            return pad + "  { " + it.entries.map(function (e) { return e.key + " = " + formatDcf(e.val, indent + 2); }).join(", ") + " }";
          }
          return pad + "  " + formatDcf(it, indent + 2);
        }).join("\n") + "\n" + pad + "]";
      }
      return "[" + v.items.map(function (it) { return formatDcf(it, indent); }).join(", ") + "]";
    }
    if (v.kind === "string") {
      return /^[A-Za-z_\/.][A-Za-z0-9_\/.:@-]*$/.test(v.val) && v.val !== "true" && v.val !== "false" ? v.val : JSON.stringify(v.val);
    }
    return v.text;
  }

  function snippet(src, line, col) {
    var lines = src.split("\n");
    var txt = lines[line - 1] || "";
    if (!txt) return "";
    var ln = String(line);
    var sp = new Array(Math.max(0, col - 1) + 1).join(" ");
    return "\n " + ln + " | " + txt + "\n " + new Array(ln.length + 1).join(" ") + " | " + sp + "^";
  }

  function evaluate() {
    var dSrc = dataEl.value, sSrc = schemaEl.value;
    var tree, schema;
    try {
      tree = parseData(dSrc);
    } catch (e) {
      outEl.className = "play-out err";
      outEl.textContent = "app.dcf:" + (e.line || 1) + ":" + (e.col || 1) + ": " + (e.msg || String(e)) + snippet(dSrc, e.line || 1, e.col || 1);
      if (termOut) termOut.textContent = "1 syntax error";
      return;
    }
    if (viewMode === "json") {
      outEl.className = "play-out ok";
      outEl.textContent = JSON.stringify(toJs(tree), null, 2);
      if (termOut) termOut.textContent = "JSON preview ready";
      return;
    }
    try {
      schema = sSrc.trim() ? parseSchema(sSrc) : null;
    } catch (e2) {
      outEl.className = "play-out err";
      outEl.textContent = "app.schema.dcf:" + (e2.line || 1) + ":" + (e2.col || 1) + ": " + (e2.msg || String(e2)) + snippet(sSrc, e2.line || 1, e2.col || 1);
      if (termOut) termOut.textContent = "1 schema error";
      return;
    }
    var errs = [];
    if (schema) checkValue(tree, schema, "", errs);
    if (errs.length === 0) {
      outEl.className = "play-out ok";
      outEl.textContent = "ok (0 errors) — try introducing a typo like `hrot = localhost` or `port = 99999`!";
      if (termOut) termOut.textContent = "ok (0 errors)";
    } else {
      outEl.className = "play-out err";
      outEl.textContent = errs.map(function (er) {
        var p = er.path ? er.path + ": " : "";
        return "app.dcf:" + er.line + ":" + er.col + ": " + p + er.msg + snippet(dSrc, er.line, er.col);
      }).join("\n");
      if (termOut) termOut.textContent = errs.length + (errs.length === 1 ? " error" : " errors");
    }
  }

  dataEl.addEventListener("input", evaluate);
  schemaEl.addEventListener("input", evaluate);
  modeBtns.forEach(function (btn) {
    btn.addEventListener("click", function () {
      viewMode = btn.getAttribute("data-play-mode");
      modeBtns.forEach(function (b) { b.classList.toggle("active", b === btn); });
      evaluate();
    });
  });
  if (fmtBtn) {
    fmtBtn.addEventListener("click", function () {
      try {
        var tree = parseData(dataEl.value);
        dataEl.value = formatDcf(tree, 0) + "\n";
        evaluate();
      } catch (e) {
        evaluate();
      }
    });
  }
  if (resetBtn) {
    resetBtn.addEventListener("click", function () {
      dataEl.value = defaultData;
      schemaEl.value = defaultSchema;
      evaluate();
    });
  }
  evaluate();
})();
