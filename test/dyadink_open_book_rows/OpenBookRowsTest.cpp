// The rows on the Open book home's panel B, and the order they come in.
#include <gtest/gtest.h>

#include <vector>

#include "dyadink/OpenBookRows.h"

namespace {

using open_book_rows::forHome;
using open_book_rows::Row;

std::vector<Row> rows(const bool plugins, const bool opds, const bool pet) {
  const auto list = forHome(plugins, opds, pet);
  return {list.items.begin(), list.items.begin() + list.count};
}

TEST(OpenBookRows, ThePlainHome) {
  const std::vector<Row> expected = {Row::Library, Row::BrowseFiles, Row::FileTransfer, Row::Settings};
  EXPECT_EQ(rows(false, false, false), expected);
}

TEST(OpenBookRows, PluginsShowWhenEnabled) {
  const std::vector<Row> expected = {Row::Library, Row::BrowseFiles, Row::Plugins, Row::FileTransfer, Row::Settings};
  EXPECT_EQ(rows(true, false, false), expected);
}

TEST(OpenBookRows, OpdsShowsWhenServersAreSaved) {
  const std::vector<Row> expected = {Row::Library, Row::BrowseFiles, Row::Opds, Row::FileTransfer, Row::Settings};
  EXPECT_EQ(rows(false, true, false), expected);
}

TEST(OpenBookRows, PluginsAndSavedCataloguesHaveSeparateRows) {
  const std::vector<Row> expected = {Row::Library, Row::BrowseFiles,  Row::Plugins,
                                     Row::Opds,    Row::FileTransfer, Row::Settings};
  EXPECT_EQ(rows(true, true, false), expected);
}

TEST(OpenBookRows, ThePetStaysJustAboveSettings) {
  const std::vector<Row> expected = {Row::Library, Row::BrowseFiles, Row::FileTransfer, Row::Pet, Row::Settings};
  EXPECT_EQ(rows(false, false, true), expected);
}

TEST(OpenBookRows, EitherServiceCanAppearWithThePet) {
  const std::vector<Row> plugins = {Row::Library,      Row::BrowseFiles, Row::Plugins,
                                    Row::FileTransfer, Row::Pet,         Row::Settings};
  const std::vector<Row> catalogues = {Row::Library,      Row::BrowseFiles, Row::Opds,
                                       Row::FileTransfer, Row::Pet,         Row::Settings};
  EXPECT_EQ(rows(true, false, true), plugins);
  EXPECT_EQ(rows(false, true, true), catalogues);
}

TEST(OpenBookRows, EveryRowFits) {
  const std::vector<Row> expected = {Row::Library,      Row::BrowseFiles, Row::Plugins, Row::Opds,
                                     Row::FileTransfer, Row::Pet,         Row::Settings};
  EXPECT_EQ(rows(true, true, true), expected);
  EXPECT_EQ(forHome(true, true, true).count, open_book_rows::MAX_ROWS);
}

}  // namespace
