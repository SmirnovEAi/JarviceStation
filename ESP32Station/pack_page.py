"""PlatformIO build step. Only the public UI is embedded, gzip without timestamps."""
from pathlib import Path
import gzip

Import("env")
base = Path(env.subst("$PROJECT_DIR"))
generated = Path(env.subst("$BUILD_DIR")) / "station_site"
generated.mkdir(parents=True, exist_ok=True)
page = (base / "src/page.h").read_bytes().split(b'R"page(', 1)[1].split(b')page"', 1)[0]
packed = gzip.compress(page, compresslevel=9, mtime=0)
header = generated / "packed_page.h"
text = "static const unsigned char PAGE[] PROGMEM={" + ",".join(map(str, packed)) + "};\n"
if not header.exists() or text != header.read_text():
    header.write_text(text)
env.Append(CPPPATH=[str(generated)])
