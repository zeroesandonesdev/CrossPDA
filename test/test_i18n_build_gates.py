"""Organiser-only and news-only labels are compiled only with their build flag."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import gen_i18n  # noqa: E402

ENGLISH = """_language_name: "English"
_language_code: "EN"
_order: "0"
_bcp47: "en"

STR_PIM_FIRST: "Organiser"
STR_ONE: "One"
STR_NEWS_FEEDS: "Feeds"
STR_TWO: "Two"
STR_PIM_SECOND: "Second"
"""

# Only gated keys differ from English, so the build without the gates needs
# the placeholder that keeps the blob from being empty.
SPANISH = """_language_name: "Español"
_language_code: "ES"
_order: "1"
_bcp47: "es"

STR_PIM_FIRST: "Organizador"
STR_ONE: "One"
STR_NEWS_FEEDS: "Fuentes"
STR_TWO: "Two"
STR_PIM_SECOND: "Second"
"""

PROGRAM = """#include <cstdio>
#include "I18nStrings.h"
static const char* get(Language lang, size_t index) {
  const LangStrings s = getLanguageStrings(lang);
  const uint16_t off = s.offsets[index];
  if (off & 0x8000) return i18n_strings::STRINGS_EN_DATA + (off & 0x7FFF);
  return s.data + off;
}
int main() {
  const size_t count = static_cast<size_t>(StrId::_COUNT);
  std::printf("%zu\\n", count);
  for (size_t i = 0; i < count; ++i) std::printf("%s\\x1f%s\\x1e", get(Language::EN, i), get(Language::ES, i));
  return 0;
}
"""


class I18nBuildGatesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = Path(tempfile.mkdtemp())
        translations = cls.dir / "translations"
        translations.mkdir()
        (translations / "english.yaml").write_text(ENGLISH, encoding="utf-8")
        (translations / "spanish.yaml").write_text(SPANISH, encoding="utf-8")
        cls.out = cls.dir / "out"
        cls.out.mkdir()
        gen_i18n.main(str(translations), str(cls.out), src_dirs=[])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.dir)

    def test_gated_keys_come_last_inside_nested_ifs(self):
        keys = (self.out / "I18nKeys.h").read_text(encoding="utf-8")
        enum = keys[keys.index("enum class StrId"):keys.index("_COUNT", keys.index("enum class StrId"))]
        order = [line.strip() for line in enum.splitlines()[1:] if line.strip()]
        self.assertEqual(order, [
            "STR_ONE,", "STR_TWO,",
            "#if CROSSPDA_PIM", "STR_PIM_FIRST,", "STR_PIM_SECOND,",
            "#if CROSSPDA_NEWS", "STR_NEWS_FEEDS,",
            "#endif  // CROSSPDA_NEWS", "#endif  // CROSSPDA_PIM",
            "// Sentinel - must be last",
        ])
        self.assertIn('#error "CROSSPDA_NEWS needs CROSSPDA_PIM"', keys)

    def test_blob_never_empty_without_gates(self):
        # Spanish differs from English only in gated labels: its blob starts
        # with a placeholder, so a build without the gates still has one entry.
        cpp = (self.out / "I18nStrings.cpp").read_text(encoding="utf-8")
        blob = cpp[cpp.index("STRINGS_ES_DATA[] ="):]
        blob = blob[:blob.index(";")].splitlines()[1:]
        self.assertEqual(blob[0].strip(), '"\\0"')
        self.assertEqual(blob[1], "#if CROSSPDA_PIM")

    def test_character_sets_follow_the_gates(self):
        # A build's set holds only the characters of the labels it compiles.
        cpp = (self.out / "I18nStrings.cpp").read_text(encoding="utf-8")
        array = cpp[cpp.index("CHARACTER_SETS[] = {"):]
        array = [line.strip() for line in array[:array.index("};")].splitlines()[1:]]
        labels = [[("One", "One"), ("Two", "Two")],
                  [("Organiser", "Organizador"), ("Second", "Second")],
                  [("Feeds", "Fuentes")]]

        def sets(level):
            compiled = [pair for lvl in range(level + 1) for pair in labels[lvl]]
            return ['"%s",  // English' % "".join(sorted(set("".join(e for e, _ in compiled)))),
                    '"%s",  // Español' % "".join(sorted(set("".join(s for _, s in compiled))))]

        self.assertEqual(array, ["#if CROSSPDA_NEWS", *sets(2), "#elif CROSSPDA_PIM", *sets(1),
                                 "#else", *sets(0), "#endif  // CROSSPDA_NEWS"])

    def check(self, flags, levels):
        """Every compiled label, in English and Spanish, as the YAML gives it."""
        if shutil.which("g++") is None:
            self.skipTest("g++ not found")
        directory = ROOT / "lib/I18n/translations"
        english = gen_i18n.parse_yaml_file(str(directory / "english.yaml"))
        spanish = gen_i18n.parse_yaml_file(str(directory / "spanish.yaml"))
        out = self.dir / ("real" + str(len(flags)))
        out.mkdir()
        gen_i18n.main(str(directory), str(out), src_dirs=[])
        source = self.dir / "main.cpp"
        source.write_text(PROGRAM, encoding="utf-8")
        exe = out / "main"
        subprocess.run(["g++", "-std=c++17", *flags, "-I", str(out), str(source),
                        str(out / "I18nStrings.cpp"), "-o", str(exe)], check=True)
        output = subprocess.run([str(exe)], check=True, capture_output=True).stdout.decode("utf-8")
        count_text, _, body = output.partition("\n")
        keys = [k for k in gen_i18n.order_by_gate([k for k in english if k.startswith("STR_")])
                if gen_i18n.gate_level(k) in levels]
        self.assertEqual(int(count_text), len(keys))
        pairs = [entry.split("\x1f") for entry in body.split("\x1e")[:-1]]
        for key, (en, es) in zip(keys, pairs):
            self.assertEqual(en, english[key], key)
            self.assertEqual(es, spanish.get(key, english[key]), key)

    def test_without_gates(self):
        self.check([], {0})

    def test_with_organiser(self):
        self.check(["-DCROSSPDA_PIM=1"], {0, 1})

    def test_with_organiser_and_news(self):
        self.check(["-DCROSSPDA_PIM=1", "-DCROSSPDA_NEWS=1"], {0, 1, 2})

    def test_news_without_organiser_is_an_error(self):
        if shutil.which("g++") is None:
            self.skipTest("g++ not found")
        source = self.dir / "bad.cpp"
        source.write_text('#include "I18nKeys.h"\nint main() { return 0; }\n', encoding="utf-8")
        result = subprocess.run(
            ["g++", "-std=c++17", "-DCROSSPDA_NEWS=1", "-I", str(self.out), "-fsyntax-only", str(source)],
            capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("CROSSPDA_NEWS needs CROSSPDA_PIM", result.stderr)


if __name__ == "__main__":
    unittest.main()
