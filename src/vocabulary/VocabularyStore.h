#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

struct VocabularyContext {
  std::string title;
  std::string author;
  std::string series;
  std::optional<float> seriesIndex;
  std::string chapter;
  uint16_t page = 0;
  uint16_t spine = 0;
  uint32_t startOffset = UINT32_MAX;
  std::string sentence;  // the sentence the word was met in; empty when unknown
};

class VocabularyStore {
 public:
  static constexpr const char* FILE_PATH = "/vocabulary.jsonl";
  static constexpr size_t SENTENCE_MAX_BYTES = 512;  // the "sentence" field's cap

  // A failed export must never prevent a successful dictionary lookup.
  static bool append(const VocabularyContext& context, const std::string& word, const std::string& headword,
                     const std::string& definition, bool htmlDefinition);
};
