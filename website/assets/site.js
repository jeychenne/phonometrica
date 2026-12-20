(function () {
  "use strict";

  // Screenshots of the home page
  const tabs = Array.from(document.querySelectorAll("[role=tab]"));
  function show(tab) {
    tabs.forEach(function (t) {
      const selected = t === tab;
      t.setAttribute("aria-selected", String(selected));
      t.tabIndex = selected ? 0 : -1;
      document.getElementById(t.getAttribute("aria-controls")).hidden = !selected;
    });
  }
  tabs.forEach(function (tab, i) {
    tab.addEventListener("click", function () { show(tab); });
    tab.addEventListener("keydown", function (e) {
      const step = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
      if (!step) return;
      const next = tabs[(i + step + tabs.length) % tabs.length];
      show(next);
      next.focus();
    });
  });

  // Download page: the visitor's system first. Browsers do not tell which processor a Mac has: show both.
  const agent = navigator.userAgent;
  const phone = /Android|iPhone|iPad/.test(agent) || (/Mac/.test(agent) && navigator.maxTouchPoints > 1);
  const system = phone ? null : /Windows/.test(agent) ? "windows" : /Mac/.test(agent) ? "mac" : /Linux/.test(agent) ? "linux" : null;
  if (system) {
    const list = document.querySelector(".downloads");
    Array.from(document.querySelectorAll(".download")).reverse().forEach(function (item) {
      if (!item.dataset.system.startsWith(system)) return;
      item.classList.add("yours");
      list.prepend(item);
    });
  }

  // BibTeX entries
  if (navigator.clipboard) {
    document.querySelectorAll("[data-copy]").forEach(function (button) {
      button.hidden = false;
      button.addEventListener("click", function () {
        navigator.clipboard.writeText(document.getElementById(button.dataset.copy).textContent).then(function () {
          button.textContent = "Copied";
          setTimeout(function () { button.textContent = "Copy"; }, 2000);
        });
      });
    });
  }
})();
