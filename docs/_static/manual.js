// Replaces Furo's script (see _templates/page.html): the section on screen in "On this page", and "Back to top".
(function () {
  "use strict";
  const root = document.documentElement;
  root.classList.remove("no-js");

  const contents = document.querySelector(".toc-scroll");
  const sections = [];
  document.querySelectorAll(".toc-tree a[href^='#']").forEach(function (link) {
    const target = document.getElementById(decodeURIComponent(link.hash.slice(1)));
    if (target) sections.push({ target: target, item: link.closest("li") });
  });

  let current = null;
  let last = window.scrollY;
  let waiting = false;

  function update() {
    waiting = false;
    const y = window.scrollY;

    // "Back to top" appears when the reader starts to go up.
    if (y < 64 || y > last) root.classList.remove("show-back-to-top");
    else if (y < last) root.classList.add("show-back-to-top");
    last = y;

    // The last section that starts above the upper part of the window, and the last one at the end of the page.
    let found = null;
    if (y > 0 && y + window.innerHeight >= root.scrollHeight - 2) {
      found = sections.length ? sections[sections.length - 1].item : null;
    } else {
      for (const section of sections) {
        if (section.target.getBoundingClientRect().top > 120) break;
        found = section.item;
      }
    }
    if (found === current) return;
    if (current) current.classList.remove("scroll-current");
    if (found) {
      found.classList.add("scroll-current");
      const box = contents.getBoundingClientRect();
      const place = found.firstElementChild.getBoundingClientRect();
      if (place.top < box.top + 40 || place.bottom > box.bottom - 40) contents.scrollTop += place.top - box.top - box.height / 2;
    }
    current = found;
  }

  function plan() {
    if (!waiting) {
      waiting = true;
      requestAnimationFrame(update);
    }
  }
  addEventListener("scroll", plan, { passive: true });
  addEventListener("resize", plan);
  update();
})();

// A button that copies the code, in the corner of each block. Those without a language ("none") are licenses.
(function () {
  "use strict";
  function icon(path) {
    return '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" ' +
      'stroke-linejoin="round" aria-hidden="true">' + path + "</svg>";
  }
  const copyIcon = icon('<rect x="9" y="9" width="11" height="11" rx="2"/><path d="M5 15H4V6a2 2 0 0 1 2-2h9v1"/>');
  const doneIcon = icon('<path d="M5 12.5l4.5 4.5L19 7.5"/>');

  // For browsers that do not give access to the clipboard to local files, as in the installed help.
  function copyBySelection(text) {
    const field = document.createElement("textarea");
    const focused = document.activeElement;
    field.value = text;
    field.style.cssText = "position: fixed; top: 0; opacity: 0";
    document.body.append(field);
    field.select();
    const done = document.execCommand("copy");
    field.remove();
    if (focused) focused.focus({ preventScroll: true });
    if (!done) throw new Error("The text could not be copied");
  }

  async function copy(text) {
    try {
      await navigator.clipboard.writeText(text);
    } catch (e) {
      copyBySelection(text);
    }
  }

  document.querySelectorAll("article div[class*='highlight-']:not(.highlight-none) > .highlight").forEach(function (block) {
    const code = block.querySelector("pre");
    if (!code) return;
    const button = document.createElement("button");
    let timer = 0;

    function show(done) {
      button.innerHTML = done ? doneIcon : copyIcon;
      button.title = done ? "Copied" : "Copy";
      button.setAttribute("aria-label", button.title);
      button.classList.toggle("done", done);
    }
    button.type = "button";
    button.className = "copy-code";
    show(false);
    button.addEventListener("click", function () {
      copy(code.textContent.replace(/\n+$/, "")).then(function () {
        show(true);
        clearTimeout(timer);
        timer = setTimeout(show, 2000, false);
      }, function () {});
    });
    block.append(button);
  });
})();
