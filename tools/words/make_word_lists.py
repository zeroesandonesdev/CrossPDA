#!/usr/bin/env python3
"""Make the organiser's common-words lists for the SD card (design D12).

Writes en-GB.txt, en-US.txt and LICENSES.txt into an output folder, to be
copied to /CrossPDA/words/ on the SD card. SCOWL decides which words are
valid British or American spellings; wordfreq says how common each word is.
See README.md for the setup and the file format.
"""

import argparse
import importlib.metadata
import subprocess
import sys
from pathlib import Path

DEFAULT_SIZE = 60  # SCOWL's checked default size
# (file name, SCOWL spelling code)
LISTS = (("en-GB.txt", "B"), ("en-US.txt", "A"))
# Possessives ("dog's") would crowd out other words; contractions stay.
POSSESSIVES = "np,nsp,nssp,wep,weps"
# Every level SCOWL marks as vulgar or offensive is marked, then left out.
OFFENSIVE = "vulgar-1,vulgar-2,vulgar-3,offensive-1,offensive-2,offensive-3"
NOT_SUGGESTED = "/!"  # SCOWL's mark on those words


def scowl_words(scowl_dir, size, spelling):
    """The words of one SCOWL list, one per line, without the ones SCOWL marks
    as not to be suggested. `--categories=` leaves out SCOWL's special
    categories, such as Roman numerals and programmers' slang."""
    out = subprocess.run(
        [sys.executable, "scowl", "--db", "scowl.db", "word-list", str(size), spelling, "1",
         "--wo-poses", POSSESSIVES, "--categories=", "--nosuggest", OFFENSIVE],
        cwd=scowl_dir, check=True, capture_output=True, text=True, encoding="utf-8").stdout
    return [w for w in out.splitlines() if w and not w.endswith(NOT_SUGGESTED)]


def sort_key(word):
    """Order by the word with only A-Z folded to a-z, then by its bytes. The
    firmware folds the same way, so it can find a prefix's block."""
    data = word.encode("utf-8")
    return (data.translate(bytes.maketrans(b"ABCDEFGHIJKLMNOPQRSTUVWXYZ", b"abcdefghijklmnopqrstuvwxyz")),
            data)


def list_lines(words, frequency):
    """`word<TAB>frequency` lines, sorted, each word once. `frequency(word)`
    gives wordfreq's Zipf value; the file stores it times 100, rounded.
    wordfreq ignores case, so a capitalised word whose lowercase form is also
    listed ("WHO", "May") gets 0: the lowercase word carries the count, and the
    typed capitals are copied onto it."""
    unique = sorted(set(words), key=sort_key)
    lower = {w for w in unique if w == w.lower()}

    def count(w):
        return 0 if w != w.lower() and w.lower() in lower else round(frequency(w) * 100)

    return [f"{w}\t{count(w)}\n" for w in unique]


def wordfreq_notice(readme):
    """wordfreq's licence section and the citations it refers to: its README
    (the package's long description) from "## License" to the end."""
    start = readme.find("## License")
    if start < 0 or "## Citations" not in readme[start:]:
        raise SystemExit("wordfreq's licence and citation sections were not found in its package metadata")
    return readme[start:].strip() + "\n"


def scowl_notice(scowl_dir):
    """SCOWL's copyright notice: the part before '===', which covers word lists
    of size 80 or less that are not Australian."""
    text = (Path(scowl_dir) / "Copyright").read_text(encoding="utf-8")
    return text.split("\n===", 1)[0].strip() + "\n"


def licenses_text(scowl_notice_text, scowl_version, size, wordfreq_notice_text, wordfreq_version):
    files = ", ".join(name for name, _ in LISTS)
    return (
        f"Licences for the word lists {files}\n"
        "\n"
        "These lists combine two sources. SCOWL decides which words are listed and\n"
        "how they are spelled; wordfreq gives how common each word is. As they\n"
        "contain wordfreq data, the lists are shared under the Creative Commons\n"
        "Attribution-ShareAlike 4.0 licence:\n"
        "https://creativecommons.org/licenses/by-sa/4.0/\n"
        "This covers only these list files, not the firmware that reads them.\n"
        "\n"
        "Changes: the words are SCOWL's; each frequency is wordfreq's English Zipf\n"
        "value times 100, rounded, and 0 for a capitalised word whose lowercase\n"
        "form is listed.\n"
        "\n"
        f"== SCOWL (Spell Checker Oriented Word Lists), {scowl_version}, size {size} ==\n"
        "http://wordlist.aspell.net/\n"
        "\n"
        f"{scowl_notice_text}"
        "\n"
        f"== wordfreq {wordfreq_version}, by Robyn Speer ==\n"
        "https://github.com/rspeer/wordfreq\n"
        "\n"
        f"{wordfreq_notice_text}"
    )


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--scowl", required=True, help="SCOWLv2 folder with scowl.db built (run make there)")
    parser.add_argument("--scowl-version", required=True, help="SCOWL release, for example 2026.02.25")
    parser.add_argument("--out", required=True, help="output folder")
    parser.add_argument("--size", type=int, default=DEFAULT_SIZE, help=f"SCOWL size (default {DEFAULT_SIZE})")
    args = parser.parse_args(argv)
    if args.size > 80:
        raise SystemExit("sizes over 80 bring in the UKACD licence, which LICENSES.txt does not include")
    scowl_dir = Path(args.scowl)
    if not (scowl_dir / "scowl.db").is_file():
        raise SystemExit(f"{scowl_dir / 'scowl.db'} not found: run make in the SCOWL folder first")

    from wordfreq import zipf_frequency  # imported here so the tests don't need it

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    for name, spelling in LISTS:
        lines = list_lines(scowl_words(scowl_dir, args.size, spelling), lambda w: zipf_frequency(w, "en"))
        with open(out / name, "w", encoding="utf-8", newline="\n") as f:
            f.write("".join(lines))
        print(f"{name}: {len(lines)} words")
    notice = licenses_text(scowl_notice(scowl_dir), args.scowl_version, args.size,
                           wordfreq_notice(importlib.metadata.metadata("wordfreq").get_payload()),
                           importlib.metadata.version("wordfreq"))
    with open(out / "LICENSES.txt", "w", encoding="utf-8", newline="\n") as f:
        f.write(notice)
    print("LICENSES.txt written")


if __name__ == "__main__":
    main()
