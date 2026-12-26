"""Generate the phone's station catalogue from the radio's existing station table."""
from pathlib import Path
import re
import sys
source = Path(__file__).resolve().parent.parent / 'src/stations.h'
entries = re.findall(r'^ \{("[^"]+"), ("[^"]+"), ("[^"]+"), st_', source.read_text(), re.MULTILINE)
out = Path(sys.argv[1])
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text('static const struct {const char *id, *title, *artist;} PHONE_STATIONS[] = {\n' +
               ''.join('    {' + ', '.join(row) + '},\n' for row in entries) + '};\n')
