#include "FontDecompressor.h"

#include <Arduino.h>
#include <FontAlloc.h>  // PSRAM-preferring font allocator (fiFontMalloc/Free)
#include <Logging.h>
#include <Utf8.h>

#include <cstdlib>

// Decompressed-glyph page slots and the hot-group buffers are placed in PSRAM
// when the board has it (fiFontMalloc), falling back to the internal heap
// otherwise — so the built-in compressed fonts get the same lift as the SD and
// vector paths. fiFontFree releases either region.

FontDecompressor::~FontDecompressor() { deinit(); }

bool FontDecompressor::init() {
  clearCache();
  return true;
}

void FontDecompressor::deinit() {
  freePageBuffer();
  freeHotGroup();
}

void FontDecompressor::clearCache() {
  freePageBuffer();
  freeHotGroup();
}

void FontDecompressor::freePageBuffer() {
  for (uint8_t s = 0; s < pageSlotCount; s++) {
    fiFontFree(pageSlots[s].buffer);
    fiFontFree(pageSlots[s].glyphs);
    pageSlots[s] = {};
  }
  pageSlotCount = 0;
}

void FontDecompressor::freeSlot(const uint8_t index) {
  fiFontFree(pageSlots[index].buffer);
  fiFontFree(pageSlots[index].glyphs);
  pageSlots[index] = pageSlots[pageSlotCount - 1];
  pageSlots[--pageSlotCount] = {};
}

void FontDecompressor::freeHotGroup() {
  fiFontFree(hotGroup);
  hotGroup = nullptr;
  hotGroupCapacity = 0;
  hotGroupFont = nullptr;
  hotGroupIndex = UINT16_MAX;
  fiFontFree(hotGlyphBuf);
  hotGlyphBuf = nullptr;
  hotGlyphBufCapacity = 0;
}

bool FontDecompressor::ensureCapacity(uint8_t*& buf, uint32_t& capacity, uint32_t needed) {
  if (capacity >= needed) return true;
  // Grow-only, free-then-malloc: every caller fully rewrites the buffer after a grow, so the
  // old contents are dead -- freeing first gives the allocator its best shot on a tight heap.
  fiFontFree(buf);
  buf = static_cast<uint8_t*>(fiFontMalloc(needed));  // owned by FontDecompressor, freed in freeHotGroup()
  capacity = buf ? needed : 0;
  return buf != nullptr;
}

uint16_t FontDecompressor::getGroupIndex(const EpdFontData* fontData, uint32_t glyphIndex) {
  // O(1) path for frequency-grouped fonts with glyphToGroup mapping
  if (fontData->glyphToGroup != nullptr) {
    return fontData->glyphToGroup[glyphIndex];
  }

  // Contiguous-group fonts: linear scan
  for (uint16_t i = 0; i < fontData->groupCount; i++) {
    uint32_t first = fontData->groups[i].firstGlyphIndex;
    if (glyphIndex >= first && glyphIndex < first + fontData->groups[i].glyphCount) {
      return i;
    }
  }
  return fontData->groupCount;  // sentinel = not found
}

bool FontDecompressor::decompressGroup(const EpdFontData* fontData, uint16_t groupIndex, uint8_t* outBuf,
                                       uint32_t outSize) {
  const EpdFontGroup& group = fontData->groups[groupIndex];

  const uint32_t tDecomp = millis();
  stats.groupInflates++;
  inflateReader.init(false);
  inflateReader.setSource(&fontData->bitmap[group.compressedOffset], group.compressedSize);
  if (!inflateReader.read(outBuf, outSize)) {
    stats.decompressTimeMs += millis() - tDecomp;
    LOG_ERR("FDC", "Decompression failed for group %u", groupIndex);
    return false;
  }
  stats.decompressTimeMs += millis() - tDecomp;
  return true;
}

// --- Byte-aligned helpers ---

uint32_t FontDecompressor::getAlignedOffset(const EpdFontData* fontData, uint16_t groupIndex, uint32_t glyphIndex) {
  uint32_t offset = 0;

  EpdGlyph scratch;

  auto accumGlyph = [&](const EpdGlyph& g) {
    if (g.width > 0 && g.height > 0) {
      offset += ((g.width + 3) / 4) * g.height;
    }
  };

  if (fontData->glyphToGroup) {
    // Frequency-grouped: scan glyphs before glyphIndex that belong to this group
    for (uint32_t i = 0; i < glyphIndex; i++) {
      if (fontData->glyphToGroup[i] == groupIndex) {
        accumGlyph(fontData->glyphAt(i, scratch));
      }
    }
  } else {
    // Contiguous-group: sum aligned sizes of preceding glyphs in the group
    const EpdFontGroup& group = fontData->groups[groupIndex];
    for (uint32_t i = group.firstGlyphIndex; i < glyphIndex; i++) {
      accumGlyph(fontData->glyphAt(i, scratch));
    }
  }

  return offset;
}

void FontDecompressor::compactSingleGlyph(const uint8_t* alignedSrc, uint8_t* packedDst, uint8_t width,
                                          uint8_t height) {
  if (width == 0 || height == 0) return;
  const uint32_t rowStride = (width + 3) / 4;
  if (width % 4 == 0) {
    memcpy(packedDst, alignedSrc, rowStride * height);
    return;
  }
  uint8_t outByte = 0, outBits = 0;
  uint32_t writeIdx = 0;
  for (uint8_t y = 0; y < height; y++) {
    for (uint8_t x = 0; x < width; x++) {
      outByte = (outByte << 2) | ((alignedSrc[y * rowStride + x / 4] >> ((3 - (x % 4)) * 2)) & 0x3);
      outBits += 2;
      if (outBits == 8) {
        packedDst[writeIdx++] = outByte;
        outByte = 0;
        outBits = 0;
      }
    }
  }
  if (outBits > 0) packedDst[writeIdx] = outByte << (8 - outBits);
}

// --- getBitmap: page buffer → hot group → decompress ---

const uint8_t* FontDecompressor::getBitmap(const EpdFontData* fontData, const EpdGlyph* glyph, uint32_t glyphIndex) {
  const uint32_t tStart = micros();
  stats.getBitmapCalls++;

  if (!fontData->groups || fontData->groupCount == 0) {
    stats.getBitmapTimeUs += micros() - tStart;
    return &fontData->bitmap[glyph->dataOffset];
  }

  // Check page buffer slots (populated by prewarmCache — one slot per font style)
  for (uint8_t s = 0; s < pageSlotCount; s++) {
    const auto& slot = pageSlots[s];
    if (slot.fontData != fontData || slot.glyphCount == 0) continue;

    int left = 0, right = slot.glyphCount - 1;
    while (left <= right) {
      int mid = left + (right - left) / 2;
      if (slot.glyphs[mid].glyphIndex == glyphIndex) {
        if (slot.glyphs[mid].bufferOffset != UINT32_MAX) {
          stats.cacheHits++;
          stats.getBitmapTimeUs += micros() - tStart;
          return &slot.buffer[slot.glyphs[mid].bufferOffset];
        }
        break;  // Not extracted during prewarm; fall through to hot-group path
      }
      if (slot.glyphs[mid].glyphIndex < glyphIndex)
        left = mid + 1;
      else
        right = mid - 1;
    }
    break;  // Found the right slot but glyph wasn't in it; don't check other slots
  }

  // Fallback: hot group slot
  uint16_t groupIndex = getGroupIndex(fontData, glyphIndex);
  if (groupIndex >= fontData->groupCount) {
    LOG_ERR("FDC", "Glyph %u not found in any group", glyphIndex);
    stats.getBitmapTimeUs += micros() - tStart;
    return nullptr;
  }

  // Check if hot group already has this group decompressed — if not, decompress it
  if (!(hotGroup != nullptr && hotGroupFont == fontData && hotGroupIndex == groupIndex)) {
    stats.cacheMisses++;
    const EpdFontGroup& group = fontData->groups[groupIndex];

    // ensureCapacity may free the buffer, so the cached-group identity dies with it either way.
    hotGroupFont = nullptr;
    hotGroupIndex = UINT16_MAX;
    if (!ensureCapacity(hotGroup, hotGroupCapacity, group.uncompressedSize)) {
      LOG_ERR("FDC", "Failed to allocate %u bytes for hot group %u", group.uncompressedSize, groupIndex);
      stats.getBitmapTimeUs += micros() - tStart;
      return nullptr;
    }

    if (!decompressGroup(fontData, groupIndex, hotGroup, group.uncompressedSize)) {
      stats.getBitmapTimeUs += micros() - tStart;
      return nullptr;
    }

    hotGroupFont = fontData;
    hotGroupIndex = groupIndex;
    stats.hotGroupBytes = group.uncompressedSize;
  } else {
    stats.cacheHits++;
  }

  // Compact just the requested glyph from byte-aligned data into scratch buffer
  if (!ensureCapacity(hotGlyphBuf, hotGlyphBufCapacity, glyph->dataLength)) {
    LOG_ERR("FDC", "Failed to allocate %u bytes for glyph scratch", (unsigned)glyph->dataLength);
    stats.getBitmapTimeUs += micros() - tStart;
    return nullptr;
  }

  uint32_t alignedOff = getAlignedOffset(fontData, groupIndex, glyphIndex);
  compactSingleGlyph(&hotGroup[alignedOff], hotGlyphBuf, glyph->width, glyph->height);
  stats.getBitmapTimeUs += micros() - tStart;
  return hotGlyphBuf;
}

// --- Prewarm: pre-decompress glyph bitmaps for a page of text ---

int32_t FontDecompressor::findGlyphIndex(const EpdFontData* fontData, uint32_t codepoint) {
  const EpdUnicodeInterval* intervals = fontData->intervals;
  const int count = fontData->intervalCount;

  if (count == 0) return -1;

  // Binary search
  int left = 0;
  int right = count - 1;

  while (left <= right) {
    const int mid = left + (right - left) / 2;
    const EpdUnicodeInterval* interval = &intervals[mid];

    if (codepoint < interval->first) {
      right = mid - 1;
    } else if (codepoint > interval->last) {
      left = mid + 1;
    } else {
      return static_cast<int32_t>(interval->offset + (codepoint - interval->first));
    }
  }

  return -1;
}

int FontDecompressor::prewarmCache(const EpdFontData* fontData, const char* utf8Text, const bool merge) {
  if (!fontData || !fontData->groups || !utf8Text) return 0;

  // Allocate the next available slot (caller must call freePageBuffer/clearCache to reset)
  if (!merge && pageSlotCount >= MAX_PAGE_SLOTS) {
    LOG_ERR("FDC", "All %u page buffer slots full, cannot prewarm fontData=%p", MAX_PAGE_SLOTS, (void*)fontData);
    return -1;
  }

  // Step 1: Collect unique glyph indices needed for this page
  uint32_t neededGlyphs[MAX_PAGE_GLYPHS];
  const uint16_t glyphCount = collectGlyphs(fontData, utf8Text, neededGlyphs);
  if (glyphCount == 0) return 0;
  if (merge) return mergeIntoSlot(fontData, neededGlyphs, glyphCount);

  PageSlot& slot = pageSlots[pageSlotCount];
  const int missed = buildSlot(fontData, neededGlyphs, glyphCount, slot);
  if (slot.buffer) pageSlotCount++;
  return missed;
}

uint16_t FontDecompressor::collectGlyphs(const EpdFontData* fontData, const char* utf8Text, uint32_t* neededGlyphs) {
  uint16_t glyphCount = 0;
  bool glyphCapWarned = false;

  const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8Text);
  while (*p) {
    uint32_t cp = utf8NextCodepoint(&p);
    if (cp == 0) break;

    int32_t glyphIdx = findGlyphIndex(fontData, cp);
    if (glyphIdx < 0) continue;

    // Deduplicate
    bool found = false;
    for (uint16_t i = 0; i < glyphCount; i++) {
      if (neededGlyphs[i] == static_cast<uint32_t>(glyphIdx)) {
        found = true;
        break;
      }
    }
    if (!found) {
      if (glyphCount < MAX_PAGE_GLYPHS) {
        neededGlyphs[glyphCount++] = static_cast<uint32_t>(glyphIdx);
      } else if (!glyphCapWarned) {
        LOG_DBG("FDC", "Glyph cap (%u) reached during prewarm; excess glyphs will use hot-group fallback",
                MAX_PAGE_GLYPHS);
        glyphCapWarned = true;
      }
    }
  }

  // Add ligature output glyphs: if both input codepoints of a ligature pair are
  // in the needed set, the output glyph will be queried during rendering.
  if (fontData->ligaturePairs && fontData->ligaturePairCount > 0) {
    for (uint32_t li = 0; li < fontData->ligaturePairCount && glyphCount < MAX_PAGE_GLYPHS; li++) {
      uint32_t leftCp = fontData->ligaturePairs[li].pair >> 16;
      uint32_t rightCp = fontData->ligaturePairs[li].pair & 0xFFFF;

      int32_t leftIdx = findGlyphIndex(fontData, leftCp);
      int32_t rightIdx = findGlyphIndex(fontData, rightCp);
      if (leftIdx < 0 || rightIdx < 0) continue;

      // Check if both inputs are in neededGlyphs
      bool hasLeft = false, hasRight = false;
      for (uint16_t i = 0; i < glyphCount; i++) {
        if (neededGlyphs[i] == static_cast<uint32_t>(leftIdx)) hasLeft = true;
        if (neededGlyphs[i] == static_cast<uint32_t>(rightIdx)) hasRight = true;
        if (hasLeft && hasRight) break;
      }
      if (!hasLeft || !hasRight) continue;

      int32_t outIdx = findGlyphIndex(fontData, fontData->ligaturePairs[li].ligatureCp);
      if (outIdx < 0) continue;

      // Deduplicate
      bool found = false;
      for (uint16_t i = 0; i < glyphCount; i++) {
        if (neededGlyphs[i] == static_cast<uint32_t>(outIdx)) {
          found = true;
          break;
        }
      }
      if (!found) {
        neededGlyphs[glyphCount++] = static_cast<uint32_t>(outIdx);
      }
    }
  }
  return glyphCount;
}

int FontDecompressor::buildSlot(const EpdFontData* fontData, const uint32_t* neededGlyphs, const uint16_t glyphCount,
                                PageSlot& slot) {
  EpdGlyph scratch;
  // Step 2: Compute total buffer size
  uint32_t totalBytes = 0;
  for (uint16_t i = 0; i < glyphCount; i++) {
    totalBytes += fontData->glyphAt(neededGlyphs[i], scratch).dataLength;
  }

  // Step 3: Allocate page buffer and lookup table for this slot
  slot.buffer = static_cast<uint8_t*>(fiFontMalloc(totalBytes));
  slot.glyphs = static_cast<PageGlyphEntry*>(fiFontMalloc(glyphCount * sizeof(PageGlyphEntry)));
  if (!slot.buffer || !slot.glyphs) {
    LOG_ERR("FDC", "Failed to allocate page buffer (%u bytes, %u glyphs)", totalBytes, glyphCount);
    fiFontFree(slot.buffer);
    fiFontFree(slot.glyphs);
    slot = {};
    return glyphCount;
  }
  stats.pageBufferBytes += totalBytes;
  stats.pageGlyphsBytes += glyphCount * sizeof(PageGlyphEntry);

  slot.fontData = fontData;
  slot.glyphCount = glyphCount;
  slot.bufferBytes = 0;
  slot.lastUse = ++prewarmClock;

  // Initialize lookup entries (bufferOffset = UINT32_MAX means not yet extracted)
  for (uint16_t i = 0; i < glyphCount; i++) {
    slot.glyphs[i] = {neededGlyphs[i], UINT32_MAX, 0};
  }
  sortEntries(slot);
  return extractGlyphs(fontData, slot, neededGlyphs, glyphCount);
}

int FontDecompressor::mergeIntoSlot(const EpdFontData* fontData, uint32_t* neededGlyphs, const uint16_t glyphCount) {
  EpdGlyph scratch;
  int8_t index = -1;
  for (uint8_t s = 0; s < pageSlotCount; s++) {
    if (pageSlots[s].fontData == fontData) {
      index = static_cast<int8_t>(s);
      break;
    }
  }

  if (index < 0) {
    if (pageSlotCount >= MAX_PAGE_SLOTS) {
      uint8_t oldest = 0;
      for (uint8_t s = 1; s < pageSlotCount; s++) {
        if (pageSlots[s].lastUse < pageSlots[oldest].lastUse) oldest = s;
      }
      freeSlot(oldest);
    }
    PageSlot& slot = pageSlots[pageSlotCount];
    const int missed = buildSlot(fontData, neededGlyphs, glyphCount, slot);
    if (slot.buffer) pageSlotCount++;
    return missed;
  }

  PageSlot& slot = pageSlots[index];
  slot.lastUse = ++prewarmClock;
  const auto resident = [&slot](const uint32_t glyphIndex) {
    const int32_t at = findEntry(slot, glyphIndex);
    return at >= 0 && slot.glyphs[at].bufferOffset != UINT32_MAX;
  };

  uint16_t residentCount = 0;
  for (uint16_t i = 0; i < slot.glyphCount; i++) {
    if (slot.glyphs[i].bufferOffset != UINT32_MAX) residentCount++;
  }
  uint16_t newCount = 0;
  uint32_t newBytes = 0;
  for (uint16_t i = 0; i < glyphCount; i++) {
    if (resident(neededGlyphs[i])) continue;
    newCount++;
    newBytes += fontData->glyphAt(neededGlyphs[i], scratch).dataLength;
  }
  if (newCount == 0) return 0;

  if (residentCount + newCount > MAX_PAGE_GLYPHS || slot.bufferBytes + newBytes > MAX_MERGED_SLOT_BYTES) {
    LOG_DBG("FDC", "Merged slot full (%u glyphs, %u bytes); rebuilding for this text", residentCount, slot.bufferBytes);
    fiFontFree(slot.buffer);
    fiFontFree(slot.glyphs);
    slot = {};
    const int missed = buildSlot(fontData, neededGlyphs, glyphCount, slot);
    if (!slot.buffer) freeSlot(static_cast<uint8_t>(index));
    return missed;
  }

  // Keep only the new glyphs, in place.
  uint16_t n = 0;
  for (uint16_t i = 0; i < glyphCount; i++) {
    if (!resident(neededGlyphs[i])) neededGlyphs[n++] = neededGlyphs[i];
  }

  // The grown slot replaces the old one once the copy succeeds; on OOM the old one stays.
  const uint32_t totalBytes = slot.bufferBytes + newBytes;
  const uint16_t totalGlyphs = residentCount + n;
  PageSlot grown;
  grown.buffer = static_cast<uint8_t*>(fiFontMalloc(totalBytes > 0 ? totalBytes : 1));
  grown.glyphs = static_cast<PageGlyphEntry*>(fiFontMalloc(totalGlyphs * sizeof(PageGlyphEntry)));
  if (!grown.buffer || !grown.glyphs) {
    LOG_ERR("FDC", "Failed to grow page buffer (%u bytes, %u glyphs)", totalBytes, totalGlyphs);
    fiFontFree(grown.buffer);
    fiFontFree(grown.glyphs);
    return n;
  }
  memcpy(grown.buffer, slot.buffer, slot.bufferBytes);
  uint16_t at = 0;
  for (uint16_t i = 0; i < slot.glyphCount; i++) {
    if (slot.glyphs[i].bufferOffset != UINT32_MAX) grown.glyphs[at++] = slot.glyphs[i];
  }
  for (uint16_t i = 0; i < n; i++) {
    grown.glyphs[at++] = {neededGlyphs[i], UINT32_MAX, 0};
  }
  grown.fontData = fontData;
  grown.glyphCount = totalGlyphs;
  grown.bufferBytes = slot.bufferBytes;
  grown.lastUse = slot.lastUse;
  sortEntries(grown);
  stats.pageBufferBytes += totalBytes;
  stats.pageGlyphsBytes += totalGlyphs * sizeof(PageGlyphEntry);

  fiFontFree(slot.buffer);
  fiFontFree(slot.glyphs);
  slot = grown;
  return extractGlyphs(fontData, slot, neededGlyphs, n);
}

int FontDecompressor::extractGlyphs(const EpdFontData* fontData, PageSlot& slot, const uint32_t* glyphs,
                                    const uint16_t glyphCount) {
  EpdGlyph scratch;
  // Collect the unique groups holding the glyphs to extract
  uint16_t neededGroups[128];
  uint8_t groupCount = 0;
  bool groupCapWarned = false;

  for (uint16_t i = 0; i < glyphCount; i++) {
    uint16_t gi = getGroupIndex(fontData, glyphs[i]);
    bool found = false;
    for (uint8_t j = 0; j < groupCount; j++) {
      if (neededGroups[j] == gi) {
        found = true;
        break;
      }
    }
    if (!found) {
      if (groupCount < 128) {
        neededGroups[groupCount++] = gi;
      } else if (!groupCapWarned) {
        LOG_DBG("FDC", "Group cap (128) reached during prewarm; some groups will use hot-group fallback");
        groupCapWarned = true;
      }
    }
  }

  stats.uniqueGroupsAccessed = groupCount;

  // Step 3b: Pre-scan to compute each needed glyph's byte-aligned offset within its group.
  // This avoids recomputing aligned offsets per group during extraction in step 4.
  uint32_t groupAlignedTracker[128] = {};  // running byte-aligned offset for each needed group

  if (fontData->glyphToGroup) {
    // Frequency-grouped: single O(totalGlyphs) pass through glyphToGroup
    const auto& lastInterval = fontData->intervals[fontData->intervalCount - 1];
    const uint32_t totalGlyphs = lastInterval.offset + (lastInterval.last - lastInterval.first + 1);

    for (uint32_t i = 0; i < totalGlyphs; i++) {
      const uint16_t gi = fontData->glyphToGroup[i];
      // Find this glyph's group position in neededGroups
      uint8_t gpPos = groupCount;
      for (uint8_t j = 0; j < groupCount; j++) {
        if (neededGroups[j] == gi) {
          gpPos = j;
          break;
        }
      }
      if (gpPos == groupCount) continue;  // not a needed group

      const EpdGlyph& glyph = fontData->glyphAt(i, scratch);

      const int32_t entry = findEntry(slot, i);
      if (entry >= 0) slot.glyphs[entry].alignedOffset = groupAlignedTracker[gpPos];

      if (glyph.width > 0 && glyph.height > 0) {
        groupAlignedTracker[gpPos] += ((glyph.width + 3) / 4) * glyph.height;
      }
    }
  } else {
    // Contiguous-group: iterate each needed group's glyphs directly
    for (uint8_t g = 0; g < groupCount; g++) {
      const EpdFontGroup& group = fontData->groups[neededGroups[g]];
      uint32_t alignedOff = 0;
      for (uint16_t j = 0; j < group.glyphCount; j++) {
        const uint32_t glyphI = group.firstGlyphIndex + j;
        const EpdGlyph& glyph = fontData->glyphAt(glyphI, scratch);

        const int32_t entry = findEntry(slot, glyphI);
        if (entry >= 0) slot.glyphs[entry].alignedOffset = alignedOff;

        if (glyph.width > 0 && glyph.height > 0) {
          alignedOff += ((glyph.width + 3) / 4) * glyph.height;
        }
      }
    }
  }

  // Step 4: For each unique group, decompress to temp buffer and extract needed glyphs
  uint32_t writeOffset = slot.bufferBytes;
  int missed = 0;

  for (uint8_t g = 0; g < groupCount; g++) {
    uint16_t groupIdx = neededGroups[g];
    const EpdFontGroup& group = fontData->groups[groupIdx];

    auto* tempBuf = static_cast<uint8_t*>(fiFontMalloc(group.uncompressedSize));
    if (!tempBuf) {
      LOG_ERR("FDC", "Failed to allocate temp buffer (%u bytes) for group %u", group.uncompressedSize, groupIdx);
      missed++;
      continue;
    }
    if (group.uncompressedSize > stats.peakTempBytes) {
      stats.peakTempBytes = group.uncompressedSize;
    }

    if (!decompressGroup(fontData, groupIdx, tempBuf, group.uncompressedSize)) {
      fiFontFree(tempBuf);
      missed++;
      continue;
    }

    // Extract needed glyphs directly from the byte-aligned temp buffer, compacting on the fly.
    // alignedOffset was pre-computed in step 3b — no full-group compact scan needed.
    for (uint16_t i = 0; i < slot.glyphCount; i++) {
      if (slot.glyphs[i].bufferOffset != UINT32_MAX) continue;  // already extracted
      if (getGroupIndex(fontData, slot.glyphs[i].glyphIndex) != groupIdx) continue;

      const EpdGlyph& glyph = fontData->glyphAt(slot.glyphs[i].glyphIndex, scratch);
      compactSingleGlyph(&tempBuf[slot.glyphs[i].alignedOffset], &slot.buffer[writeOffset], glyph.width, glyph.height);
      slot.glyphs[i].bufferOffset = writeOffset;
      writeOffset += glyph.dataLength;
    }

    fiFontFree(tempBuf);
  }

  LOG_DBG("FDC", "Prewarm: %u glyphs in %u bytes from %u groups (%d missed)", glyphCount,
          writeOffset - slot.bufferBytes, groupCount, missed);
  slot.bufferBytes = writeOffset;
  return missed;
}

int32_t FontDecompressor::findEntry(const PageSlot& slot, const uint32_t glyphIndex) {
  int left = 0, right = static_cast<int>(slot.glyphCount) - 1;
  while (left <= right) {
    const int mid = left + (right - left) / 2;
    if (slot.glyphs[mid].glyphIndex == glyphIndex) return mid;
    if (slot.glyphs[mid].glyphIndex < glyphIndex)
      left = mid + 1;
    else
      right = mid - 1;
  }
  return -1;
}

void FontDecompressor::sortEntries(PageSlot& slot) {
  // Sort by glyphIndex for binary search in getBitmap()
  for (uint16_t i = 1; i < slot.glyphCount; i++) {
    PageGlyphEntry key = slot.glyphs[i];
    int j = i - 1;
    while (j >= 0 && slot.glyphs[j].glyphIndex > key.glyphIndex) {
      slot.glyphs[j + 1] = slot.glyphs[j];
      j--;
    }
    slot.glyphs[j + 1] = key;
  }
}

// --- Stats ---

void FontDecompressor::resetStats() { stats = Stats{}; }

void FontDecompressor::logStats(const char* label) {
  const uint32_t total = stats.cacheHits + stats.cacheMisses;
  LOG_DBG("FDC", "[%s] hits=%lu misses=%lu (%.1f%% hit rate)", label, stats.cacheHits, stats.cacheMisses,
          total > 0 ? 100.0f * stats.cacheHits / total : 0.0f);
  LOG_DBG("FDC", "[%s] decompress=%lums groups_accessed=%u inflates=%lu", label, stats.decompressTimeMs,
          stats.uniqueGroupsAccessed, stats.groupInflates);
  LOG_DBG("FDC", "[%s] mem: pageBuf=%lu pageGlyphs=%lu hotGroup=%lu peakTemp=%lu", label, stats.pageBufferBytes,
          stats.pageGlyphsBytes, stats.hotGroupBytes, stats.peakTempBytes);
  if (stats.getBitmapCalls > 0) {
    LOG_DBG("FDC", "[%s] getBitmap: %lu calls, %luus total, %luus/call avg", label, stats.getBitmapCalls,
            stats.getBitmapTimeUs, stats.getBitmapTimeUs / stats.getBitmapCalls);
  }
  resetStats();
}
