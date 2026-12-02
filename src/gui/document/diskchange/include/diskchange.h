// diskchange.h – why a tab's file changed on disk: another program wrote it, or the template library wrote a newer
// revision of the template the tab edits (another tab saved it). The registry says it, the document keeps it.
#pragma once

enum class DiskChange { External, Library };
