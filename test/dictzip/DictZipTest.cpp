#include <HalMemory.h>
#include <HalStorage.h>
#include <gtest/gtest.h>
#include <zlib.h>

#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "DictZip.h"
#include "Dictionary.h"
#include "TxtToHtml.h"

// The vendored uzlib ships without its checksum sources; the firmware never
// calls uzlib_uncompress_chksum, so the linker drops the references there.
extern "C" uint32_t uzlib_adler32(const void*, unsigned int, uint32_t) { std::abort(); }
extern "C" uint32_t uzlib_crc32(const void*, unsigned int, uint32_t) { std::abort(); }

// Dictionary.cpp labels combined HTML entries; these tests read plain text.
size_t TxtToHtml::escapedHtmlSize(std::string_view text) { return text.size(); }
void TxtToHtml::appendEscapedHtml(std::string& out, std::string_view text) { out.append(text); }

namespace {

constexpr uint16_t CHUNK_LENGTH = 1000;
constexpr const char* DZ_PATH = "/dictionaries/zipped/words.dict.dz";

// Text that does not repeat within a chunk, so every chunk really compresses.
std::string sampleText(const size_t size) {
  std::string text;
  uint32_t state = 12345;
  while (text.size() < size) {
    state = state * 1103515245u + 12345u;
    text.push_back(static_cast<char>('a' + (state >> 16) % 26));
    if ((state >> 8) % 7 == 0) text.push_back(' ');
  }
  text.resize(size);
  return text;
}

void putLe16(std::string& out, const uint32_t value) {
  out.push_back(static_cast<char>(value & 0xFF));
  out.push_back(static_cast<char>((value >> 8) & 0xFF));
}

void putLe32(std::string& out, const uint32_t value) {
  putLe16(out, value & 0xFFFF);
  putLe16(out, value >> 16);
}

// A dictzip file as dictzip(1) writes one: one raw deflate stream, fully
// flushed at each chunk boundary, the chunk table in the gzip FEXTRA "RA" field.
std::string makeDictZip(const std::string& text) {
  z_stream zs{};
  EXPECT_EQ(deflateInit2(&zs, 9, Z_DEFLATED, -15, 9, Z_DEFAULT_STRATEGY), Z_OK);
  std::string data;
  std::vector<uint32_t> chunkSizes;
  std::vector<uint8_t> buffer(4096);
  for (size_t start = 0; start < text.size(); start += CHUNK_LENGTH) {
    const size_t length = std::min<size_t>(CHUNK_LENGTH, text.size() - start);
    const bool last = start + length == text.size();
    zs.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data() + start));
    zs.avail_in = static_cast<uInt>(length);
    const size_t before = data.size();
    int status;
    do {
      zs.next_out = buffer.data();
      zs.avail_out = static_cast<uInt>(buffer.size());
      status = deflate(&zs, last ? Z_FINISH : Z_FULL_FLUSH);
      data.append(reinterpret_cast<char*>(buffer.data()), buffer.size() - zs.avail_out);
    } while (zs.avail_out == 0 || (last && status != Z_STREAM_END));
    chunkSizes.push_back(static_cast<uint32_t>(data.size() - before));
  }
  deflateEnd(&zs);

  std::string file = {'\x1f', '\x8b', '\x08', '\x0c', 0, 0, 0, 0, 0, '\x03'};  // FEXTRA | FNAME
  putLe16(file, 4 + 6 + 2 * chunkSizes.size());
  file += "RA";
  putLe16(file, 6 + 2 * chunkSizes.size());
  putLe16(file, 1);
  putLe16(file, CHUNK_LENGTH);
  putLe16(file, chunkSizes.size());
  for (const uint32_t size : chunkSizes) putLe16(file, size);
  file += "words.dict";
  file.push_back('\0');
  file += data;
  putLe32(file, crc32(0, reinterpret_cast<const Bytef*>(text.data()), static_cast<uInt>(text.size())));
  putLe32(file, static_cast<uint32_t>(text.size()));
  return file;
}

std::string fileBytes(const std::string& path) {
  const auto& bytes = fake::files.at(path)->bytes;
  return std::string(bytes.begin(), bytes.end());
}

void setFileBytes(const std::string& path, const std::string& bytes) {
  fake::files.at(path)->bytes.assign(bytes.begin(), bytes.end());
}

class DictZipTest : public ::testing::Test {
 protected:
  void SetUp() override {
    fake::reset();
    fake::heapBytes = 1024 * 1024;
    text = sampleText(5300);  // five full chunks and a short sixth
    fake::add(DZ_PATH, makeDictZip(text));
  }
  void TearDown() override { fake::heapBytes = 1024 * 1024; }

  std::string extract(const uint32_t offset, const uint32_t size, DictZip::ExtractError* error = nullptr) {
    std::string out(size, '\0');
    if (!DictZip::extractEntry(DZ_PATH, offset, size, reinterpret_cast<uint8_t*>(out.data()), info, error)) {
      return "<failed>";
    }
    return out;
  }

  std::string text;
  DictZip::Info info;
};

TEST_F(DictZipTest, ExtractsRangesWithinAndAcrossChunks) {
  EXPECT_EQ(extract(0, 10), text.substr(0, 10));
  EXPECT_EQ(extract(990, 20), text.substr(990, 20));        // across one boundary
  EXPECT_EQ(extract(1500, 2200), text.substr(1500, 2200));  // across three
  EXPECT_EQ(extract(5250, 50), text.substr(5250, 50));      // the short last chunk
  EXPECT_EQ(extract(0, 5300), text);
}

TEST_F(DictZipTest, KeepsTheParsedChunkTableBetweenExtractions) {
  ASSERT_EQ(extract(10, 20), text.substr(10, 20));
  ASSERT_TRUE(info.valid);
  EXPECT_EQ(info.chunkOffsets.size(), 7u);
  EXPECT_EQ(info.fileSize, fileBytes(DZ_PATH).size());

  // A broken magic number in a file of the same size is not read again.
  std::string bytes = fileBytes(DZ_PATH);
  bytes[0] = 'X';
  setFileBytes(DZ_PATH, bytes);
  EXPECT_EQ(extract(2990, 30), text.substr(2990, 30));

  // A file of another size is, and fails as the corrupt file it is.
  bytes.push_back('\0');
  setFileBytes(DZ_PATH, bytes);
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(10, 20, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::Decompress);
  EXPECT_FALSE(info.valid);
  EXPECT_TRUE(info.chunkOffsets.empty());
}

TEST_F(DictZipTest, ReportsRangesOutsideTheDataAsReadErrors) {
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(5290, 20, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::ReadError);
  EXPECT_EQ(extract(0xFFFFFFF0u, 0x20, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::ReadError);
}

TEST_F(DictZipTest, ReportsAMissingFileAsAReadError) {
  fake::files.erase(DZ_PATH);
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(0, 10, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::ReadError);
}

TEST_F(DictZipTest, ReportsALowHeapForTheChunkTableAsLowMemory) {
  fake::heapBytes = 64;
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(0, 10, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::LowMemory);
  EXPECT_FALSE(info.valid);
}

TEST_F(DictZipTest, ReportsAFailedWindowAllocationAsLowMemory) {
  fake::failAlloc = 0;  // the first 8KB window segment
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(0, 10, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::LowMemory);
}

TEST_F(DictZipTest, ReportsAFailedChunkReadAsAReadError) {
  ASSERT_EQ(extract(0, 10), text.substr(0, 10));  // the header is parsed and kept
  fake::failRead = 0;                             // the chunk's first compressed bytes
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(1200, 10, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::ReadError);
}

TEST_F(DictZipTest, ReportsACorruptChunkAsDecompress) {
  ASSERT_EQ(extract(0, 10), text.substr(0, 10));
  std::string bytes = fileBytes(DZ_PATH);
  const size_t chunk = info.dataOffset + info.chunkOffsets[2];
  for (size_t i = chunk; i < chunk + 8; ++i) bytes[i] = '\xff';
  setFileBytes(DZ_PATH, bytes);
  auto error = DictZip::ExtractError::None;
  EXPECT_EQ(extract(2100, 10, &error), "<failed>");
  EXPECT_EQ(error, DictZip::ExtractError::Decompress);
}

// The same entries in a plain .dict and a .dict.dz.
class DictionaryDzTest : public ::testing::Test {
 protected:
  struct Entry {
    const char* word;
    uint32_t offset;
    uint32_t size;
  };

  void SetUp() override {
    fake::reset();
    fake::heapBytes = 1024 * 1024;
    text = sampleText(5300);
    std::string idx;
    for (const Entry& entry : entries) {
      idx += entry.word;
      idx.push_back('\0');
      for (const uint32_t value : {entry.offset, entry.size}) {
        for (int shift = 24; shift >= 0; shift -= 8) idx.push_back(static_cast<char>((value >> shift) & 0xFF));
      }
    }
    const std::string ifo = "StarDict's dict ifo file\nversion=2.4.2\nsametypesequence=m\n";
    for (const char* folder : {"plain", "zipped"}) {
      const std::string base = std::string("/dictionaries/") + folder + "/words";
      fake::add(base + ".idx", idx);
      fake::add(base + ".ifo", ifo);
    }
    fake::add("/dictionaries/plain/words.dict", text);
    fake::add(DZ_PATH, makeDictZip(text));
  }

  std::string lookup(const char* folder, const char* word, Dictionary::LookupResult* result) {
    Dictionary dictionary;
    if (!dictionary.open(folder)) return "<closed>";
    std::string definition = "unchanged";
    std::string headword;
    *result = Dictionary::LookupResult::Found;
    if (!dictionary.lookup(word, definition, headword, result)) return "<failed>";
    return definition;
  }

  // Sorted as a .idx is. "bravo" has two entries, so it is read by appending.
  static constexpr Entry entries[] = {
      {"alpha", 100, 40},
      {"bravo", 980, 60},
      {"bravo", 2500, 1700},
      {"charlie", 5200, 100},
  };
  std::string text;
};

TEST_F(DictionaryDzTest, ADictZipDefinitionMatchesThePlainOne) {
  for (const char* word : {"alpha", "bravo", "charlie", "delta"}) {
    auto plainResult = Dictionary::LookupResult::Found;
    auto zippedResult = Dictionary::LookupResult::Found;
    const std::string plain = lookup("plain", word, &plainResult);
    EXPECT_EQ(lookup("zipped", word, &zippedResult), plain) << word;
    EXPECT_EQ(zippedResult, plainResult) << word;
  }
  auto result = Dictionary::LookupResult::NotFound;
  EXPECT_EQ(lookup("zipped", "charlie", &result), text.substr(5200, 100));
  EXPECT_EQ(result, Dictionary::LookupResult::Found);
}

TEST_F(DictionaryDzTest, ALookupWritesNothingToTheCard) {
  auto result = Dictionary::LookupResult::NotFound;
  ASSERT_EQ(lookup("zipped", "bravo", &result).empty(), false);
  ASSERT_EQ(result, Dictionary::LookupResult::Found);
  EXPECT_TRUE(fake::writesByPath.empty());
  EXPECT_EQ(fake::files.count("/.crosspoint/dict.tmp"), 0u);
}

TEST_F(DictionaryDzTest, AnOpenDictionaryKeepsItsChunkTableUntilReopened) {
  Dictionary dictionary;
  ASSERT_TRUE(dictionary.open("zipped"));
  std::string definition;
  std::string headword;
  auto result = Dictionary::LookupResult::NotFound;
  ASSERT_TRUE(dictionary.lookup("alpha", definition, headword, &result));

  // Kept: a header broken in place does not stop the next lookup.
  std::string bytes = fileBytes(DZ_PATH);
  bytes[0] = 'X';
  setFileBytes(DZ_PATH, bytes);
  EXPECT_TRUE(dictionary.lookup("charlie", definition, headword, &result));
  EXPECT_EQ(definition, text.substr(5200, 100));

  // Reopening reads the header again, and reports the corrupt file.
  ASSERT_TRUE(dictionary.open("zipped"));
  EXPECT_FALSE(dictionary.lookup("charlie", definition, headword, &result));
  EXPECT_EQ(result, Dictionary::LookupResult::Decompress);
}

TEST_F(DictionaryDzTest, ExtractionFailuresKeepTheirLookupResults) {
  Dictionary dictionary;
  ASSERT_TRUE(dictionary.open("zipped"));
  std::string definition;
  std::string headword;
  auto result = Dictionary::LookupResult::Found;

  fake::failAlloc = 0;  // the first inflate window segment
  EXPECT_FALSE(dictionary.lookup("alpha", definition, headword, &result));
  EXPECT_EQ(result, Dictionary::LookupResult::LowMemory);

  // After the low-memory failure the table is read again and the word found.
  EXPECT_TRUE(dictionary.lookup("alpha", definition, headword, &result));
  EXPECT_EQ(definition, text.substr(100, 40));

  // Cut short before the last chunks, with its size trailer kept.
  std::string truncated = fileBytes(DZ_PATH).substr(0, 600);
  putLe32(truncated, static_cast<uint32_t>(text.size()));
  setFileBytes(DZ_PATH, truncated);
  EXPECT_FALSE(dictionary.lookup("charlie", definition, headword, &result));
  EXPECT_EQ(result, Dictionary::LookupResult::ReadError);

  // A last chunk that does not inflate (whole again, so the header is reread).
  setFileBytes(DZ_PATH, makeDictZip(text));
  DictZip::Info info;
  HalFile file = Storage.open(DZ_PATH);
  ASSERT_TRUE(DictZip::parse(file, &info));
  std::string corrupt = fileBytes(DZ_PATH);
  const size_t lastChunk = info.dataOffset + info.chunkOffsets[5];
  for (size_t i = lastChunk; i < lastChunk + 8; ++i) corrupt[i] = '\xff';  // an invalid block type
  setFileBytes(DZ_PATH, corrupt);
  EXPECT_FALSE(dictionary.lookup("charlie", definition, headword, &result));
  EXPECT_EQ(result, Dictionary::LookupResult::Decompress);

  fake::files.erase(DZ_PATH);
  EXPECT_FALSE(dictionary.lookup("alpha", definition, headword, &result));
  EXPECT_EQ(result, Dictionary::LookupResult::ReadError);
}

}  // namespace
