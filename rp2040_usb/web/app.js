/* Editor enhancement (ES5). Progressive: if this fails to load or run, the
 * page is still a working textarea + Save form. Adds a live preview pane and
 * a small "unsaved changes" indicator, plus Ctrl/Cmd+S to save. */
(function () {
  "use strict";

  var src = document.getElementById("src");
  var preview = document.getElementById("preview");
  var status = document.getElementById("status");
  if (!src || !preview) return;

  var saved = src.value;
  var timer = null;

  function renderNow() {
    if (typeof window.renderMarkdown === "function") {
      preview.innerHTML = window.renderMarkdown(src.value);
    } else {
      /* fallback: show as preformatted text */
      preview.textContent = src.value;
    }
  }

  function markDirty() {
    if (!status) return;
    status.textContent = (src.value !== saved) ? "unsaved changes" : "";
  }

  function onInput() {
    if (timer) clearTimeout(timer);
    timer = setTimeout(renderNow, 150);
    markDirty();
  }

  if (src.addEventListener) {
    src.addEventListener("input", onInput, false);
    src.addEventListener("keyup", onInput, false); /* older browsers */
  } else if (src.attachEvent) {
    src.attachEvent("onkeyup", onInput);
  }

  /* Ctrl/Cmd+S submits the form instead of triggering the browser save. */
  document.addEventListener && document.addEventListener("keydown", function (e) {
    if ((e.ctrlKey || e.metaKey) && (e.key === "s" || e.keyCode === 83)) {
      if (e.preventDefault) e.preventDefault();
      var form = src.form;
      if (form) form.submit();
    }
  }, false);

  /* --- formatting toolbar --------------------------------------------------
   * Built in JS and inserted at runtime, so when JavaScript is off (e-reader
   * browsers) no dead buttons appear and plain typing still works (FR-7/FR-8). */
  function applyChange() { renderNow(); markDirty(); }

  function selRange() {
    var s = src.selectionStart, e = src.selectionEnd;
    if (typeof s !== "number") { s = e = src.value.length; }
    return [s, e];
  }
  function setSel(s, e) {
    src.focus();
    if (src.setSelectionRange) src.setSelectionRange(s, e);
  }

  /* wrap the selection (or a placeholder) with before/after markers */
  function wrap(before, after, placeholder) {
    var r = selRange(), s = r[0], e = r[1], v = src.value;
    var mid = v.slice(s, e) || placeholder || "";
    src.value = v.slice(0, s) + before + mid + after + v.slice(e);
    setSel(s + before.length, s + before.length + mid.length);
    applyChange();
  }

  /* prefix every line the selection touches (headings, quotes, lists) */
  function linePrefix(prefix) {
    var r = selRange(), s = r[0], e = r[1], v = src.value;
    var ls = v.lastIndexOf("\n", s - 1) + 1;
    var block = v.slice(ls, e);
    var out = block === "" ? prefix : block.replace(/^/gm, prefix);
    src.value = v.slice(0, ls) + out + v.slice(e);
    setSel(ls, ls + out.length);
    applyChange();
  }

  /* drop a block (e.g. a rule) onto its own line */
  function insertBlock(text) {
    var r = selRange(), s = r[0], v = src.value;
    var pre = (s > 0 && v.charAt(s - 1) !== "\n") ? "\n" : "";
    var ins = pre + text + "\n";
    src.value = v.slice(0, s) + ins + v.slice(s);
    setSel(s + ins.length, s + ins.length);
    applyChange();
  }

  /* fenced code block around the selection */
  function fenced() {
    var r = selRange(), s = r[0], e = r[1], v = src.value;
    var mid = v.slice(s, e) || "code";
    var pre = (s > 0 && v.charAt(s - 1) !== "\n") ? "\n" : "";
    var block = pre + "```\n" + mid + "\n```\n";
    src.value = v.slice(0, s) + block + v.slice(e);
    var cs = s + pre.length + 4;   /* just after the opening fence + newline */
    setSel(cs, cs + mid.length);
    applyChange();
  }

  var BUTTONS = [
    ["H",      "Heading",         function () { linePrefix("# "); }],
    ["B",      "Bold",            function () { wrap("**", "**", "bold"); }],
    ["I",      "Italic",          function () { wrap("*", "*", "italic"); }],
    ["`",      "Inline code",     function () { wrap("`", "`", "code"); }],
    ["{ }",    "Code block",      fenced],
    ["“", "Quote",           function () { linePrefix("> "); }],
    ["•", "Bullet list",     function () { linePrefix("- "); }],
    ["1.",     "Numbered list",   function () { linePrefix("1. "); }],
    ["link",   "Link",            function () { wrap("[", "](https://)", "text"); }],
    ["—", "Horizontal rule", function () { insertBlock("---"); }]
  ];

  var bar = document.createElement("div");
  bar.className = "toolbar";
  bar.setAttribute("role", "toolbar");
  bar.setAttribute("aria-label", "Markdown formatting");
  for (var bi = 0; bi < BUTTONS.length; bi++) {
    (function (def) {
      var b = document.createElement("button");
      b.type = "button";
      b.className = "tbtn";
      b.appendChild(document.createTextNode(def[0]));
      b.title = def[1];
      b.setAttribute("aria-label", def[1]);
      b.onclick = function () { def[2](); return false; };
      bar.appendChild(b);
    })(BUTTONS[bi]);
  }
  var panes = src.parentNode;   /* .panes */
  if (panes && panes.parentNode) panes.parentNode.insertBefore(bar, panes);

  renderNow();
  markDirty();
})();
