#include "HomePlace.h"

#include <HalStorage.h>

#include <algorithm>
#include <cstdlib>

namespace home_place {

namespace {
constexpr char PATH[] = "/.crosspoint/home_place.txt";
constexpr size_t MAX_FILE = 2048;

// One field per line; a field's own newlines become spaces.
std::string oneLine(const std::string& text) {
  std::string out = text;
  std::replace_if(out.begin(), out.end(), [](const char c) { return c == '\n' || c == '\r'; }, ' ');
  return out;
}
}  // namespace

void save(const Place& place) {
  const std::string data = oneLine(place.path) + '\n' + oneLine(place.chapter) + '\n' + std::to_string(place.page) +
                           '\n' + std::to_string(place.pages) + '\n' + std::to_string(place.minutesLeft) + '\n' +
                           oneLine(place.line) + '\n';
  const std::string part = std::string(PATH) + ".part";
  bool ok = false;
  {
    HalFile out;
    if (!Storage.openFileForWrite("HOME", part.c_str(), out)) return;
    ok = out.write(reinterpret_cast<const uint8_t*>(data.data()), data.size()) == data.size();
    ok = out.close() && ok;
  }
  // dip-7cg.57: the good record goes only once the new one is whole.
  if (!ok) {
    Storage.remove(part.c_str());
    return;
  }
  Storage.remove(PATH);
  if (!Storage.rename(part.c_str(), PATH)) Storage.remove(part.c_str());
}

bool load(const std::string& path, Place& out) {
  HalFile in;
  if (!Storage.openFileForRead("HOME", PATH, in)) return false;
  const size_t size = std::min<size_t>(in.size(), MAX_FILE);
  std::string data(size, '\0');
  const int got = in.read(reinterpret_cast<uint8_t*>(&data[0]), size);
  if (got <= 0 || static_cast<size_t>(got) != size) return false;
  std::string fields[6];
  size_t at = 0;
  for (auto& field : fields) {
    const size_t nl = data.find('\n', at);
    if (nl == std::string::npos) return false;
    field = data.substr(at, nl - at);
    at = nl + 1;
  }
  if (fields[0] != path) return false;
  out.path = fields[0];
  out.chapter = fields[1];
  out.page = std::atoi(fields[2].c_str());
  out.pages = std::atoi(fields[3].c_str());
  out.minutesLeft = std::atoi(fields[4].c_str());
  out.line = fields[5];
  return true;
}

}  // namespace home_place
