// Writes the first golden article as an EPUB with the C++ zip writer, for
// check_epub_zip.py. Usage: NewsSampleEpub <out.epub>
#include <ArduinoJson.h>
#include <NewsEpub.h>
#include <NewsFeed.h>

#include <cstdio>
#include <fstream>
#include <sstream>

namespace {

class FileSink : public news::ZipSink {
 public:
  explicit FileSink(std::FILE* f) : file(f) {}
  bool write(const uint8_t* data, size_t size) override { return std::fwrite(data, 1, size, file) == size; }

 private:
  std::FILE* file;
};

news::Str field(JsonVariantConst v) {
  const JsonString s = v.as<JsonString>();
  return news::Str(s.c_str(), s.size());
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 2) return 2;
  std::ifstream in(NEWS_GOLDEN_DIR "/epub.json");
  std::stringstream text;
  text << in.rdbuf();
  JsonDocument doc;
  if (deserializeJson(doc, text.str())) return 1;
  JsonObjectConst a = doc["articles"][0]["article"];
  news::Article article;
  article.key = field(a["key"]);
  article.title = field(a["title"]);
  article.feedName = field(a["feedName"]);
  article.author = field(a["author"]);
  article.date = field(a["date"]);
  article.link = field(a["link"]);
  article.language = field(a["language"]);
  article.bodyXhtml = field(a["bodyXhtml"]);
  article.fallbackText = field(a["fallbackText"]);
  int64_t now = 0;
  const news::Str nowIso = field(doc["now"]);
  if (!news::parseDateMs(std::string_view(nowIso.data(), nowIso.size()), now)) return 1;
  std::FILE* f = std::fopen(argv[1], "wb");
  if (!f) return 1;
  FileSink sink(f);
  const bool ok = news::writeEpub(article, now, sink);
  return std::fclose(f) == 0 && ok ? 0 : 1;
}
