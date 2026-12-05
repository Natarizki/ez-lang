# ez-lang tutorial site

The static tutorial published at **https://natarizki.github.io/ez-lang/** from this folder.

- `index.html` — shell, top bar, sidebar and content container
- `app.js` — hash router, markdown renderer, syntax highlighting, progress and theme
- `style.css` — light/dark themes and responsive layout
- `lessons.js` — lesson order, groups and metadata
- `lessons/*.md` — lesson bodies
- `.nojekyll` — serve the files without Jekyll processing

No build step and no external dependencies. GitHub Pages publishes this folder directly.

Preview locally:

```console
$ python3 -m http.server -d docs
# open http://localhost:8000
```

Add a lesson by creating `lessons/<slug>.md` and adding an entry to `lessons.js` with the same `slug`.
