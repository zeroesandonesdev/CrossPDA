"""Checks a C++-written article EPUB with Python's zip reader.

Usage: check_epub_zip.py <epub> <golden epub.json>
The EPUB must pass CRC checks, store mimetype first and uncompressed, and hold
the same files, in order, as news-core.js wrote for the first golden article.
"""

import json
import sys
import zipfile


def main(epub_path: str, golden_path: str) -> int:
    with open(golden_path, encoding="utf-8") as f:
        expected = json.load(f)["articles"][0]["files"]
    with zipfile.ZipFile(epub_path) as z:
        bad = z.testzip()
        if bad is not None:
            print(f"CRC error in {bad}")
            return 1
        infos = z.infolist()
        names = [i.filename for i in infos]
        if names != [path for path, _ in expected]:
            print(f"files {names} differ from {[p for p, _ in expected]}")
            return 1
        if infos[0].compress_type != zipfile.ZIP_STORED or infos[0].extra:
            print("mimetype must be stored with no extra field")
            return 1
        for path, data in expected:
            if z.read(path).decode("utf-8") != data:
                print(f"{path} differs from the plugin's")
                return 1
    print(f"{epub_path}: {len(names)} files match")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2]))
