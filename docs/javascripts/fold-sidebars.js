// Fold buttons for the left navigation and the right table of contents (desktop only).
// An icon at the top of each sidebar hides it; a small tab at the screen edge brings it back.
// The choice is kept in localStorage.
(function () {
  var root = document.documentElement;
  // Each sidebar has its own icon: a panel for the navigation, a list for the table of contents
  var ICON = {
    nav: '<svg viewBox="0 0 24 24"><path fill-rule="evenodd" d="M3 3h18v18H3V3zm2 2v14h14V5H5zm2 2h3v10H7V7z"/></svg>',
    toc: '<svg viewBox="0 0 24 24"><path d="M3 9h14V7H3v2zm0 4h14v-2H3v2zm0 4h14v-2H3v2zm16 0h2v-2h-2v2zm0-10v2h2V7h-2zm0 6h2v-2h-2v2z"/></svg>'
  };
  var SIDES = [
    { name: "nav", css: "nav-hidden", sidebar: ".md-sidebar--primary", edge: "left", label: "navigation" },
    { name: "toc", css: "toc-hidden", sidebar: ".md-sidebar--secondary", edge: "right", label: "table of contents" }
  ];

  function button(cls, icon, label, action) {
    var b = document.createElement("button");
    b.type = "button";
    b.className = cls;
    b.title = action + " " + label;
    b.setAttribute("aria-label", action + " " + label);
    b.innerHTML = ICON[icon];
    return b;
  }

  function set(side, hidden) {
    root.classList.toggle(side.css, hidden);
    localStorage.setItem(side.css, hidden ? "1" : "0");
  }

  // Edge tabs live in the body and are created once
  SIDES.forEach(function (side) {
    if (localStorage.getItem(side.css) === "1") { root.classList.add(side.css); }

    var tab = button("fold-tab fold-tab--" + side.edge, side.name, side.label, "Show");
    tab.classList.add("fold-tab--" + side.name);
    tab.addEventListener("click", function () { set(side, false); });
    document.body.appendChild(tab);
  });

  // Close buttons live inside the sidebars, which are replaced on every page change
  function init() {
    root.classList.toggle("has-toc", !!document.querySelector(".md-sidebar--secondary .md-nav__item"));

    SIDES.forEach(function (side) {
      var sidebar = document.querySelector(side.sidebar);
      if (!sidebar || sidebar.querySelector(":scope > .fold-btn")) { return; }

      var close = button("fold-btn", side.name, side.label, "Hide");
      close.addEventListener("click", function (e) {
        e.preventDefault();
        e.stopPropagation();
        set(side, true);
      });
      sidebar.appendChild(close);
    });
  }

  if (window.document$) { window.document$.subscribe(init); } else { init(); }
})();
