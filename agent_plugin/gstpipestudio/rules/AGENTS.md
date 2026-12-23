# Rules for working with GstPipeStudio

1. **Look, do not guess.** Names of elements, pads and properties come from `search_elements` and `inspect_element` on this computer; what the
   pipeline is now comes from `get_pipeline_state`.
2. **Ask when it matters.** Format, size, camera, CPU or NVIDIA, what a host program must be able to change: when the user did not say and it changes
   the result, ask before editing.
3. **One step, one call.** Send the changes that belong together in one `edit_pipeline`: all of them happen, or none.
4. **Check after every edit** with `validate_pipeline`, and mend what it says before you call it done.
5. **Measure before you say "slow".** `probe_pipeline_metrics` says which element is.
6. **Everything you ask is written down** for the user to read.
7. `get_studio_manual` has every tool, every edit operation and how pads are named.
