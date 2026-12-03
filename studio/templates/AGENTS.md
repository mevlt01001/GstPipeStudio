# `templates` — the user's template library

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow the module rule
  (`docs/architecture/modules.md`): a module uses its own code, its direct children's faces and libraries.
- **No widgets, no GStreamer.** A leaf: no children.
- **Face:** `templatelibrary.h`: the library of templates, a component provider (`lib/componentprovider`), the save
  target of a template edited as a canvas, and `ITemplateCatalog`, what it needs of the element catalog. The owner
  hands in the catalog it keeps and calls `reload()` when the catalog is ready; templates knows nothing of the catalog
  module.
- **Libraries it uses:** the product's language (`templates`, `conf`, `graph`, `nodes`), `lib/projectfile` (which
  projects use a template), `lib/versionhistory`, `lib/savetarget`, `lib/apppaths`, `lib/contract`.
