import "./styles.css";
import { renderAuditPage } from "./audit-page";
import { renderDashboardPage } from "./dashboard-page";
import { mountSearch } from "./search";

const app = document.querySelector<HTMLDivElement>("#app")!;

// Page shell from DESIGN_HANDOFF.md section 2. Pages switch on the URL hash (#/, #/audit), so both
// Vite and the C++ server serve every page from index.html with no extra routing.
app.innerHTML = `
  <div class="utility-bar">
    <span>University of Massachusetts Boston</span>
    <span class="utility-links"><span>WISER</span><span>Canvas</span><span>UMB Email</span><span>Help</span></span>
  </div>
  <header class="navbar">
    <div class="brand">
      <span class="brand-logo">UMB</span>
      <span class="brand-text"><strong>UMASS BOSTON</strong><span>Degree Advising</span></span>
    </div>
    <nav class="nav-links" aria-label="Main">
      <a class="nav-link" href="#/" data-route="/">Dashboard</a>
      <span class="nav-link is-disabled" title="Coming soon">My 4-Year Plan</span>
      <a class="nav-link" href="#/audit" data-route="/audit">Degree Audit</a>
      <span class="nav-link is-disabled" title="Coming soon">Course Catalog</span>
      <span class="nav-link is-disabled" title="Coming soon">Advising</span>
    </nav>
    <div class="nav-search" id="nav-search"></div>
  </header>
  <main id="page"></main>
`;

mountSearch(document.querySelector<HTMLElement>("#nav-search")!);

const page = document.querySelector<HTMLElement>("#page")!;

const routes: Record<string, (container: HTMLElement) => void> = {
  "/": renderDashboardPage,
  "/audit": renderAuditPage,
};

function route(): void {
  const path = location.hash.replace(/^#/, "") || "/";
  const render = routes[path] ?? renderDashboardPage;
  render(page);
  for (const link of document.querySelectorAll<HTMLAnchorElement>(".nav-link[data-route]")) {
    const active = link.dataset.route === (routes[path] ? path : "/");
    link.classList.toggle("is-active", active);
    if (active) link.setAttribute("aria-current", "page");
    else link.removeAttribute("aria-current");
  }
}

window.addEventListener("hashchange", route);
route();
