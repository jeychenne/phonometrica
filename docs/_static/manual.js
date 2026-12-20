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
