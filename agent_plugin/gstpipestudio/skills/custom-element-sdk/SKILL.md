---
name: custom-element-sdk
description: Writes, builds and tries custom GStreamer elements in GstPipeStudio, as a short Python-like script, as blocks or in C++17. Use when no installed element does what the user needs.
---

# An element of one's own

1. `search_elements` first: an installed element is better than a new one. `list_custom_plugins` shows the user's own.
2. Read `get_studio_manual` with `topic` `element-sdk`: the definition's keys, the element language, the C++.
3. `scaffold_custom_plugin` with the definition. It compiles as it is.
4. Write the work. For a picture, sound or a buffer the script is the shortest way: `set_custom_plugin_script`. C++ when the script cannot say it:
   `set_custom_plugin_hole` for the `work` part. The frozen parts are written from the definition; leave them.
5. `analyze_custom_plugin`, `build_custom_plugin`, and mend what the diagnostics say. `try_custom_plugin` plays it on a test picture and says what it changed.
6. Use it: `edit_pipeline` with `add_element`, its id as the `factory`; then `validate_pipeline`.

A value that comes from outside while it plays (over UDP, say) is a second input with `inputMode` `Mailbox`: it keeps the newest and never holds the main
stream up.
