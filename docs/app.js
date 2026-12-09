/* Energetic Z tutorial — static, dependency-free lesson app. */
(function () {
  "use strict";

  var course = window.EZ_COURSE;
  if (!course || !Array.isArray(course.lessons)) return;

  var lessons = course.lessons;
  var bySlug = new Map();
  lessons.forEach(function (lesson) { bySlug.set(lesson.slug, lesson); });

  var contentEl = document.getElementById("content");
  var navEl = document.getElementById("lesson-nav");
  var searchEl = document.getElementById("search");
  var progressCount = document.getElementById("progress-count");
  var progressFill = document.getElementById("progress-fill");
  var progressBar = document.getElementById("progress-bar");
  var progressNote = document.getElementById("progress-note");
  var themeToggle = document.getElementById("theme-toggle");
  var themeMeta = document.querySelector('meta[name="theme-color"]');
  var printBtn = document.getElementById("print-btn");
  var menuToggle = document.getElementById("menu-toggle");
  var overlay = document.getElementById("overlay");
  var root = document.documentElement;

  var STORAGE_KEY = "ez-course-complete-v1";
  var current = null;
  var loadToken = 0;
  var mdCache = new Map();
  var initialLoad = true;
  var reduceMotion = window.matchMedia && window.matchMedia("(prefers-reduced-motion: reduce)").matches;

  var completed = new Set();
  try {
    var saved = JSON.parse(localStorage.getItem(STORAGE_KEY) || "[]");
    if (Array.isArray(saved)) {
      saved.forEach(function (slug) {
        if (bySlug.has(slug)) completed.add(slug);
      });
    }
  } catch (_) {
    completed = new Set();
  }

  function escapeHtml(value) {
    return String(value)
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#39;");
  }

  function pad(n) {
    return n < 10 ? "0" + n : String(n);
  }

  function slugify(value) {
    return String(value).toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
  }

  function saveCompleted() {
    try {
      localStorage.setItem(STORAGE_KEY, JSON.stringify(Array.from(completed)));
    } catch (_) {
      /* Storage can be unavailable in private modes; progress is optional. */
    }
  }

  function updateProgress() {
    var total = lessons.length;
    var done = completed.size;
    var pct = total ? Math.round((done / total) * 100) : 0;

    progressCount.textContent = done + " / " + total;
    progressFill.style.width = pct + "%";
    progressBar.style.width = pct + "%";

    if (done === 0) {
      progressNote.textContent = "Pick a lesson and start typing.";
    } else if (done === total) {
      progressNote.textContent = "Course complete. Go build something.";
    } else {
      var left = total - done;
      progressNote.textContent = left + (left === 1 ? " lesson" : " lessons") + " left.";
    }
  }

  function renderNav(filter) {
    var query = String(filter || "").trim().toLowerCase();
    var html = "";
    var lastGroup = null;
    var visible = 0;

    lessons.forEach(function (lesson, index) {
      var haystack = (lesson.title + " " + lesson.blurb + " " + lesson.group).toLowerCase();
      if (query && haystack.indexOf(query) === -1) return;

      if (lesson.group !== lastGroup) {
        if (lastGroup !== null) html += "</div>";
        html += '<div class="nav-group"><div class="nav-label">' + escapeHtml(lesson.group) + "</div>";
        lastGroup = lesson.group;
      }

      var classes = ["nav-link"];
      if (current && current.slug === lesson.slug) classes.push("active");
      if (completed.has(lesson.slug)) classes.push("done");

      html += '<a class="' + classes.join(" ") + '" href="#/' + encodeURIComponent(lesson.slug) + '">' +
        '<span class="nav-num">' + pad(index + 1) + "</span>" +
        '<span class="nav-title">' + escapeHtml(lesson.title) + "</span>" +
        '<span class="nav-check" aria-label="completed">✓</span>' +
        "</a>";
      visible++;
    });

    if (lastGroup !== null) html += "</div>";
    if (!visible) html = '<p class="nav-empty">No lessons match “' + escapeHtml(filter || "") + "”.</p>";
    navEl.innerHTML = html;
  }

  function showLoading() {
    contentEl.innerHTML = '<div class="loading"><span class="spinner" aria-hidden="true"></span><p>Loading lesson…</p></div>';
    contentEl.setAttribute("aria-busy", "true");
  }

  function showError(message) {
    contentEl.innerHTML = '<div class="load-error"><h2>Could not load this lesson</h2><p>' +
      escapeHtml(message) +
      "</p><p>Run the site from a local web server (for example <code>python3 -m http.server -d docs</code>) or read it on GitHub Pages.</p></div>";
    contentEl.removeAttribute("aria-busy");
  }

  function loadMarkdown(lesson) {
    if (mdCache.has(lesson.slug)) return Promise.resolve(mdCache.get(lesson.slug));
    return fetch("lessons/" + encodeURIComponent(lesson.slug) + ".md", { cache: "no-cache" }).then(function (res) {
      if (!res.ok) throw new Error("The request for lessons/" + lesson.slug + ".md returned " + res.status + ".");
      return res.text();
    }).then(function (text) {
      mdCache.set(lesson.slug, text);
      return text;
    });
  }

  /* ---------- tiny markdown renderer ---------- */

  function inline(text) {
    var codes = [];
    var value = escapeHtml(text);

    value = value.replace(/`([^`]+)`/g, function (_, code) {
      codes.push(code);
      return "\u0000" + (codes.length - 1) + "\u0000";
    });

    value = value.replace(/\*\*([^*]+)\*\*/g, "<strong>$1</strong>");
    value = value.replace(/\*([^*]+)\*/g, "<em>$1</em>");
    value = value.replace(/!\[([^\]]*)\]\(([^)\s]+)\)/g, '<img src="$2" alt="$1" style="max-width:100%;height:auto;">');
    value = value.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, function (_, label, href) {
      var external = /^https?:\/\//i.test(href);
      return '<a href="' + href + '"' + (external ? ' target="_blank" rel="noreferrer"' : "") + ">" + label + "</a>";
    });

    value = value.replace(/\u0000(\d+)\u0000/g, function (_, index) {
      return "<code>" + codes[Number(index)] + "</code>";
    });

    return value;
  }

  var KEYWORDS = [
    "SET", "TO", "SHOW", "ASK", "INTO", "AND", "OR", "NOT", "DIV", "MOD", "CAST", "AS",
    "INTEGER", "DECIMAL", "TEXT", "YESNO", "TRUE", "FALSE", "YES", "NO", "NOTHING", "NULL",
    "WHEN", "THEN", "OTHERWISE", "END", "REPEAT", "TIMES", "WHILE", "FOR", "EACH", "FROM",
    "MAKE", "WITH", "GIVE", "DO", "ADD", "IN", "COUNT", "LIST", "OF", "CREATE", "TABLE",
    "INSERT", "VALUES", "SELECT", "WHERE", "ORDER", "BY", "ASC", "DESC", "LIMIT", "ARGS",
    "USE", "TRY", "CATCH", "TYPE", "SELF"
  ];

  var BUILTINS = [
    "LEN", "UPPER", "LOWER", "TRIM", "SUBSTR", "CONTAINS", "REPLACE", "ABS", "SQRT", "POW",
    "FLOOR", "CEIL", "ROUND", "MIN", "MAX", "READ_FILE", "WRITE_FILE", "APPEND_FILE",
    "WRITE_BYTES", "SIN", "COS", "TAN", "ASIN", "ACOS", "ATAN", "ATAN2", "PI", "RANDOM",
    "RANDOM_INT"
  ];

  var TOKEN_RE = new RegExp(
    "(--[^\\n]*|\\/\\*[\\s\\S]*?\\*\\/)" +
    '|("(?:\\\\.|[^"\\\\])*"|\'(?:\\\\.|[^\'\\\\])*\')' +
    "|(\\b(?:" + BUILTINS.join("|") + ")\\b(?=\\s*\\())" +
    "|(\\b(?:" + KEYWORDS.join("|") + ")\\b)" +
    "|(\\b\\d+(?:\\.\\d+)?(?:e[+-]?\\d+)?\\b)",
    "gi"
  );

  function highlight(code) {
    var out = "";
    var last = 0;
    var match;

    TOKEN_RE.lastIndex = 0;
    while ((match = TOKEN_RE.exec(code)) !== null) {
      out += escapeHtml(code.slice(last, match.index));
      if (match[1]) out += '<span class="tok-com">' + escapeHtml(match[0]) + "</span>";
      else if (match[2]) out += '<span class="tok-str">' + escapeHtml(match[0]) + "</span>";
      else if (match[3]) out += '<span class="tok-fn">' + escapeHtml(match[0]) + "</span>";
      else if (match[4]) out += '<span class="tok-kw">' + escapeHtml(match[0]) + "</span>";
      else out += '<span class="tok-num">' + escapeHtml(match[0]) + "</span>";
      last = TOKEN_RE.lastIndex;
    }

    out += escapeHtml(code.slice(last));
    return out;
  }

  function codeBlock(code, lang) {
    var language = lang || "ez";
    return '<div class="code-block"><div class="code-head"><span>' + escapeHtml(language) +
      '</span><button class="copy-btn" type="button">Copy</button></div><pre><code class="language-' +
      escapeHtml(slugify(language)) + '">' + highlight(code) + "</code></pre></div>";
  }

  function splitRow(row) {
    var value = row.trim();
    if (value.charAt(0) === "|") value = value.slice(1);
    if (value.charAt(value.length - 1) === "|") value = value.slice(0, -1);

    var cells = [];
    var current = "";
    for (var i = 0; i < value.length; i++) {
      var ch = value.charAt(i);
      if (ch === "\\" && value.charAt(i + 1) === "|") {
        current += "|";
        i++;
      } else if (ch === "|") {
        cells.push(current.trim());
        current = "";
      } else {
        current += ch;
      }
    }
    cells.push(current.trim());
    return cells;
  }

  function renderMarkdown(source) {
    var lines = String(source).replace(/\r\n?/g, "\n").split("\n");
    var out = "";
    var paragraph = [];
    var list = null;
    var i = 0;

    function flushParagraph() {
      if (paragraph.length) {
        out += "<p>" + inline(paragraph.join(" ")) + "</p>";
        paragraph = [];
      }
    }

    function closeList() {
      if (list) {
        out += "</" + list + ">";
        list = null;
      }
    }

    while (i < lines.length) {
      var line = lines[i];
      var trimmed = line.trim();

      if (trimmed.indexOf("```") === 0) {
        flushParagraph();
        closeList();
        var lang = trimmed.slice(3).trim();
        var code = [];
        i++;
        while (i < lines.length && lines[i].trim().indexOf("```") !== 0) {
          code.push(lines[i]);
          i++;
        }
        if (i < lines.length) i++;
        out += codeBlock(code.join("\n"), lang);
        continue;
      }

      if (!trimmed) {
        flushParagraph();
        closeList();
        i++;
        continue;
      }

      var heading = /^(#{1,3})\s+(.*)$/.exec(trimmed);
      if (heading) {
        flushParagraph();
        closeList();
        var level = heading[1].length;
        out += "<h" + level + ">" + inline(heading[2]) + "</h" + level + ">";
        i++;
        continue;
      }

      if (/^>\s?/.test(trimmed)) {
        flushParagraph();
        closeList();
        var quote = [];
        while (i < lines.length && /^>\s?/.test(lines[i].trim())) {
          quote.push(lines[i].trim().replace(/^>\s?/, ""));
          i++;
        }
        out += '<aside class="callout">' + renderMarkdown(quote.join("\n")) + "</aside>";
        continue;
      }

      if (/^\|/.test(trimmed) && i + 1 < lines.length && /^\|[\s:|-]*-[\s:|-]*\|$/.test(lines[i + 1].trim())) {
        flushParagraph();
        closeList();
        var headers = splitRow(lines[i]);
        i += 2;
        var rows = [];
        while (i < lines.length && /^\|/.test(lines[i].trim())) {
          rows.push(splitRow(lines[i]));
          i++;
        }
        out += '<div class="table-wrap"><table><thead><tr>';
        headers.forEach(function (cell) { out += "<th>" + inline(cell) + "</th>"; });
        out += "</tr></thead><tbody>";
        rows.forEach(function (row) {
          out += "<tr>";
          headers.forEach(function (_, index) { out += "<td>" + inline(row[index] || "") + "</td>"; });
          out += "</tr>";
        });
        out += "</tbody></table></div>";
        continue;
      }

      var bullet = /^[-*]\s+(.*)$/.exec(trimmed);
      if (bullet) {
        flushParagraph();
        if (list !== "ul") {
          closeList();
          out += "<ul>";
          list = "ul";
        }
        out += "<li>" + inline(bullet[1]) + "</li>";
        i++;
        continue;
      }

      var ordered = /^\d+\.\s+(.*)$/.exec(trimmed);
      if (ordered) {
        flushParagraph();
        if (list !== "ol") {
          closeList();
          out += "<ol>";
          list = "ol";
        }
        out += "<li>" + inline(ordered[1]) + "</li>";
        i++;
        continue;
      }

      if (/^-{3,}\s*$/.test(trimmed)) {
        flushParagraph();
        closeList();
        out += "<hr>";
        i++;
        continue;
      }

      paragraph.push(trimmed);
      i++;
    }

    flushParagraph();
    closeList();
    return out;
  }

  /* ---------- page rendering ---------- */

  function heroHtml() {
    var demo = 'SET language TO "Energetic Z";\nSHOW "Hello, " + language + "!";';
    return '<section class="hero">' +
      '<div class="hero-copy">' +
        '<span class="eyebrow">The official tutorial</span>' +
        "<h1>Talk to your computer<br><span class=\"accent\">in SQL.</span></h1>" +
        '<p class="hero-lede">Energetic Z is a tiny, SQL-flavored language that compiles to C. ' +
        "Learn the whole thing in eighteen short, hands-on lessons — then build a real command-line app.</p>" +
        '<div class="hero-actions">' +
          '<a class="btn btn-primary" href="#/install">Start the tutorial <span aria-hidden="true">→</span></a>' +
          '<a class="btn" href="https://github.com/Natarizki/ez-lang" target="_blank" rel="noreferrer">View on GitHub</a>' +
        "</div>" +
        '<ul class="hero-stats">' +
          "<li><strong>17</strong>short lessons</li>" +
          "<li><strong>C11</strong>compiler</li>" +
          "<li><strong>0</strong>dependencies</li>" +
        "</ul>" +
      "</div>" +
      '<div class="hero-demo" aria-label="Example Energetic Z program and its output">' +
        '<div class="demo-bar"><span class="dot red"></span><span class="dot amber"></span><span class="dot green"></span><span class="demo-title">hello.ez</span></div>' +
        "<pre><code>" + highlight(demo) + "</code></pre>" +
        '<div class="demo-out">$ ./ez run hello.ez<br><span>Hello, Energetic Z!</span></div>' +
      "</div>" +
    "</section>";
  }

  function lessonHeadHtml(lesson, index) {
    return '<header class="lesson-head">' +
      '<div class="lesson-kicker"><span class="pill lesson-num">Lesson ' + pad(index + 1) + " / " + lessons.length +
        '</span><span>' + escapeHtml(lesson.group) + "</span></div>" +
      "<h1>" + escapeHtml(lesson.title) + "</h1>" +
      '<p class="lesson-blurb">' + escapeHtml(lesson.blurb) + "</p>" +
      '<div class="lesson-meta"><span>' + lesson.minutes + " min read</span><span>Copy-paste friendly</span></div>" +
    "</header>";
  }

  function finishHtml(lesson) {
    var done = completed.has(lesson.slug);
    return '<section class="finish"><p>' +
      (done ? "Lesson complete. Keep the streak going." : "Finished this lesson? Mark it done to fill the progress bar.") +
      '</p><button class="complete-btn' + (done ? " is-done" : "") + '" type="button" data-complete="' +
      escapeHtml(lesson.slug) + '">' + (done ? "Completed ✓" : "Mark complete") + "</button></section>";
  }

  function navFootHtml(lesson) {
    var index = lessons.indexOf(lesson);
    var prev = index > 0 ? lessons[index - 1] : null;
    var next = index < lessons.length - 1 ? lessons[index + 1] : null;
    var html = '<nav class="lesson-nav-foot" aria-label="Lesson navigation">';

    if (prev) {
      html += '<a class="step-link prev" href="#/' + encodeURIComponent(prev.slug) + '">' +
        '<small><span class="arrow">←</span> Previous</small><strong>' + escapeHtml(prev.title) + "</strong></a>";
    } else {
      html += "<span></span>";
    }

    if (next) {
      html += '<a class="step-link next" href="#/' + encodeURIComponent(next.slug) + '">' +
        '<small>Next <span class="arrow">→</span></small><strong>' + escapeHtml(next.title) + "</strong></a>";
    } else {
      html += '<a class="step-link next" href="https://github.com/Natarizki/ez-lang" target="_blank" rel="noreferrer">' +
        '<small>You made it</small><strong>Explore the source on GitHub ↗</strong></a>';
    }

    return html + "</nav>";
  }

  function bindCopyButtons() {
    contentEl.querySelectorAll(".copy-btn").forEach(function (button) {
      button.addEventListener("click", function () {
        var block = button.closest(".code-block");
        var code = block ? block.querySelector("code") : null;
        if (!code) return;
        copyText(code.textContent).then(function () {
          var old = button.textContent;
          button.textContent = "Copied";
          window.setTimeout(function () { button.textContent = old; }, 1400);
        }).catch(function () {
          try {
            var range = document.createRange();
            range.selectNodeContents(code);
            var selection = window.getSelection();
            selection.removeAllRanges();
            selection.addRange(range);
            button.textContent = "Press Ctrl+C";
          } catch (_) {
            button.textContent = "Select it";
          }
        });
      });
    });
  }

  function copyText(value) {
    if (navigator.clipboard && window.isSecureContext) {
      return navigator.clipboard.writeText(value);
    }
    return new Promise(function (resolve, reject) {
      var area = document.createElement("textarea");
      area.value = value;
      area.setAttribute("readonly", "");
      area.style.position = "fixed";
      area.style.opacity = "0";
      document.body.appendChild(area);
      area.select();
      try {
        document.execCommand("copy") ? resolve() : reject(new Error("copy failed"));
      } catch (error) {
        reject(error);
      } finally {
        area.remove();
      }
    });
  }

  function bindCompleteButton(lesson) {
    var button = contentEl.querySelector("[data-complete]");
    if (!button) return;
    button.addEventListener("click", function () {
      if (completed.has(lesson.slug)) {
        completed.delete(lesson.slug);
      } else {
        completed.add(lesson.slug);
      }
      saveCompleted();
      updateProgress();
      renderNav(searchEl.value);
      button.classList.toggle("is-done", completed.has(lesson.slug));
      button.textContent = completed.has(lesson.slug) ? "Completed ✓" : "Mark complete";
      var note = button.closest(".finish").querySelector("p");
      if (note) {
        note.textContent = completed.has(lesson.slug)
          ? "Lesson complete. Keep the streak going."
          : "Finished this lesson? Mark it done to fill the progress bar.";
      }
    });
  }

  function renderLesson(lesson, markdown) {
    var index = lessons.indexOf(lesson);
    var body = renderMarkdown(markdown);
    contentEl.innerHTML =
      (lesson.slug === "welcome" ? heroHtml() : lessonHeadHtml(lesson, index)) +
      '<div class="lesson-body">' + body + "</div>" +
      finishHtml(lesson) +
      navFootHtml(lesson);
    contentEl.removeAttribute("aria-busy");
    bindCopyButtons();
    bindCompleteButton(lesson);

    document.title = lesson.title + " — Energetic Z tutorial";
    current = lesson;
    renderNav(searchEl.value);

    if (!initialLoad) {
      window.scrollTo({ top: 0, behavior: reduceMotion ? "auto" : "smooth" });
    }
    contentEl.focus({ preventScroll: true });
    initialLoad = false;
  }

  function route() {
    var hash = location.hash;
    if (hash && hash.indexOf("#/") !== 0) {
      return; /* in-page anchors such as the skip link */
    }
    var raw = hash.replace(/^#\/?/, "");
    var slug = raw ? decodeURIComponent(raw) : "welcome";
    var lesson = bySlug.get(slug);

    if (!lesson) {
      lesson = lessons[0];
      try { history.replaceState(null, "", "#/" + lesson.slug); } catch (_) { /* ignore */ }
    }

    if (current && current.slug === lesson.slug) {
      renderNav(searchEl.value);
      return;
    }

    current = lesson;
    renderNav(searchEl.value);
    showLoading();

    var token = ++loadToken;
    loadMarkdown(lesson).then(function (markdown) {
      if (token !== loadToken) return;
      renderLesson(lesson, markdown);
    }).catch(function (error) {
      if (token !== loadToken) return;
      showError(error && error.message ? error.message : "Unknown error.");
    });
  }

  /* ---------- controls ---------- */

  function setMenu(open) {
    document.body.classList.toggle("nav-open", open);
    menuToggle.setAttribute("aria-expanded", open ? "true" : "false");
    overlay.hidden = !open;
    if (open) {
      var active = navEl.querySelector(".nav-link.active");
      if (active) active.focus({ preventScroll: true });
    }
  }

  menuToggle.addEventListener("click", function () {
    setMenu(!document.body.classList.contains("nav-open"));
  });

  overlay.addEventListener("click", function () { setMenu(false); });

  var skipLink = document.querySelector(".skip-link");
  if (skipLink) {
    skipLink.addEventListener("click", function (event) {
      event.preventDefault();
      contentEl.focus();
      contentEl.scrollIntoView({ behavior: reduceMotion ? "auto" : "smooth", block: "start" });
    });
  }

  navEl.addEventListener("click", function (event) {
    if (event.target.closest("a")) setMenu(false);
  });

  themeToggle.addEventListener("click", function () {
    var next = root.dataset.theme === "dark" ? "light" : "dark";
    root.dataset.theme = next;
    if (themeMeta) themeMeta.setAttribute("content", next === "dark" ? "#080c0a" : "#f6f8f1");
    try { localStorage.setItem("ez-theme", next); } catch (_) { /* ignore */ }
  });

  if (printBtn) {
    printBtn.addEventListener("click", function () {
      window.print();
    });
  }

  searchEl.addEventListener("input", function () {
    renderNav(searchEl.value);
  });

  searchEl.addEventListener("keydown", function (event) {
    if (event.key === "Escape") {
      searchEl.value = "";
      renderNav("");
      searchEl.blur();
    }
  });

  document.addEventListener("keydown", function (event) {
    var target = event.target;
    var typing = target && (target.tagName === "INPUT" || target.tagName === "TEXTAREA" ||
      target.tagName === "SELECT" || target.isContentEditable);

    if (event.key === "/" && !typing) {
      event.preventDefault();
      searchEl.focus();
      searchEl.select();
      return;
    }

    if (event.key === "Escape" && document.body.classList.contains("nav-open")) {
      setMenu(false);
    }
  });

  window.addEventListener("hashchange", route);

  document.getElementById("year").textContent = String(new Date().getFullYear());
  if (themeMeta) themeMeta.setAttribute("content", root.dataset.theme === "dark" ? "#080c0a" : "#f6f8f1");
  updateProgress();
  renderNav("");
  route();
})();
