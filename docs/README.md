# ez-lang tutorial site

The static tutorial published at **https://natarizki.github.io/ez-lang/** from this folder.

- `index.html` — shell, top bar, sidebar and content container
- `app.js` — hash router, markdown renderer, syntax highlighting, progress, theme and print button
- `style.css` — light/dark themes, responsive layout and print/PDF styles
- `lessons.js` — lesson order, groups and metadata
- `lessons/*.md` — lesson bodies
- `.nojekyll` — serve the files without Jekyll processing

No build step and no external dependencies. GitHub Pages publishes this folder directly.

The printer button in the top bar prints the current lesson. The `@media print` rules in `style.css` strip the navigation, switch to a light palette and wrap long code lines, so “Save as PDF” produces a readable document. The browser's own `Ctrl+P` / `Cmd+P` uses the same styles.

Preview locally:

```console
$ python3 -m http.server -d docs
# open http://localhost:8000
```

Add a lesson by creating `lessons/<slug>.md` and adding an entry to `lessons.js` with the same `slug`.
