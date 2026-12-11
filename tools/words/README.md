# Common-words lists

`make_word_lists.py` makes the word lists the organiser's keyboard suggests
from (design D12 in `openspec/changes/pim-apps-ui/design.md`). Copy its output
to `/CrossPDA/words/` on the SD card. The lists are not kept in this
repository: they are about 1.2 MB each and carry the wordfreq data's
share-alike licence, so they are made for a release or for your own card.

## Making the lists

You need Python 3.10 or later, SQLite, and about 150 MB of free disk space for
SCOWL's database.

1. Get SCOWLv2 from <https://github.com/en-wl/wordlist/releases> (the source
   archive of a `rel-` tag), unpack it and build its database:

   ```sh
   tar xzf wordlist-rel-2026.02.25.tar.gz
   (cd wordlist-rel-2026.02.25 && make)
   ```

2. Install wordfreq, ideally in its own virtual environment:

   ```sh
   python3 -m venv words-env
   words-env/bin/pip install wordfreq
   ```

3. Make the lists:

   ```sh
   words-env/bin/python tools/words/make_word_lists.py \
       --scowl wordlist-rel-2026.02.25 --scowl-version 2026.02.25 --out words
   ```

This writes `words/en-GB.txt`, `words/en-US.txt` and `words/LICENSES.txt`.
With SCOWL 2026.02.25 and wordfreq 3.1.1 that is about 90,200 British and
90,300 American words.

## What is in a list

- **Words:** SCOWL size 60 (`--size` changes it; sizes over 80 are refused, as
  their extra licence is not in the notice), with that country's spelling and
  only the most common variants. Left out: most possessives ("dog's"; a few
  such as "anyone's" are tagged otherwise and stay), words with spaces,
  hyphens or digits, SCOWL's special categories (Roman numerals,
  programmers' slang), and words SCOWL marks as vulgar or offensive at any
  level. Contractions ("don't") and names ("Aachen") stay.
- **Format:** UTF-8, one `word<TAB>frequency` line per word, LF line ends, no
  header. The frequency is wordfreq's English Zipf value times 100, rounded
  (for example `gravel	370`; 0 means wordfreq has no count). wordfreq
  ignores case, so a capitalised word whose lowercase form is also listed
  ("WHO", "May") gets 0 and the lowercase word keeps the count. Both lists
  use the same English frequencies.
- **Order:** by the word with only `A`-`Z` folded to `a`-`z`, then by its
  bytes, so `A` comes just before `a` and a word with accented letters sorts
  by its UTF-8 bytes. The firmware folds the same way to find the block of
  words that share a prefix.
- **Licences:** `LICENSES.txt` holds SCOWL's notice and wordfreq's licence
  section with the citations it refers to (CC BY-SA 4.0, with the credits
  for its sources), copied from the installed SCOWL and wordfreq, and says
  how the data was changed.

## Tests

`python3 -m unittest discover -s test -p test_word_lists.py` (no SCOWL or
wordfreq needed).
