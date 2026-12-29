#include "settings.h"
#include "sdcard.h"

namespace SettingsFile {

void load() {
  if (!Storage::ready()) return;
  Storage::Guard g;
  FsFile f = Storage::fs().open("/squeak.cfg", O_RDONLY);
  if (!f) return;
  char line[96];
  bool tail = false;  // rest of a line which is too long: to ignore, not to read as a new line
  while (f.fgets(line, sizeof(line)) > 0) {
    if (!tail) parseSettingsLine(settings, line);
    tail = !strchr(line, '\n');
  }
  f.close();
}

}  // namespace SettingsFile
