# `templates` — the user's template library

- **Before any change:** answer the four questions of the root `AGENTS.md` section 0 and follow `docs/architecture/modules.md`.
- **Boundaries:** no `QtWidgets`, no `<gst/...>`. A leaf module with no child folders.
- **Face:** `templatelibrary.h`: `TemplateLibrary` (`ComponentCatalog`, `IComponentDocuments`, `IComponentLibrary`, `TemplateStore`), the `SaveTarget` of a template edited as a canvas, and `ITemplateCatalog` (what it needs of the element catalog). The owner hands in the catalog and calls `reload()` when ready.
- **Uses (`DEPS`):** `pipeline/*` (`templates`, `conf`, `graph`), `studio/projects/*` (`projectfile`, `versionhistory`), `studio/savetarget` (`saveresult`), `studio/componentcatalog`, `studio/componentdocuments`, `studio/componentlibrary`, `studio/apppaths`, `studio/contract`, `studio/templatestore`.
