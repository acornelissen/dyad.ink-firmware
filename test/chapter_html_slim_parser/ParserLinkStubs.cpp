#include <BufferedFile.h>
#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/TokenBoundary.h>
#include <Epub/blocks/ImageBlock.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/converters/ImageDecoderFactory.h>
#include <Epub/converters/ImageToFramebufferDecoder.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <GfxRenderer.h>
#include <Serialization.h>

const char* lookupHtmlEntity(const char*, size_t) { return nullptr; }

#include <BidiUtils.h>

bool isExplicitHyphen(uint32_t) { return false; }
bool isSoftHyphen(uint32_t) { return false; }

std::vector<Hyphenator::BreakInfo> Hyphenator::breakOffsets(const std::string&, bool) { return {}; }

ImageBlock::ImageBlock(const std::string& imagePath, const std::string& srcPath, int16_t width, int16_t height)
    : imagePath(imagePath), srcPath(srcPath), width(width), height(height) {}

bool ImageDecoderFactory::isFormatSupported(const std::string& path) {
  return Epub::enableGifProbeForTest && path.ends_with(".gif");
}
ImageToFramebufferDecoder* ImageDecoderFactory::getDecoder(const std::string&) { return nullptr; }

void ImageBlock::render(GfxRenderer&, int, int) {}
void ImageBlock::renderPlaceholder(GfxRenderer&, int, int) const {}
bool ImageBlock::needsDecode() const { return false; }
// Same bytes as lib/Epub/Epub/blocks/ImageBlock.cpp, which the host tests do not build.
bool ImageBlock::serialize(serialization::BufferedFileWriter& out) {
  serialization::writeString(out, imagePath);
  serialization::writeString(out, srcPath);
  serialization::writePod(out, width);
  serialization::writePod(out, height);
  return true;
}
std::unique_ptr<ImageBlock> ImageBlock::deserialize(HalFile& file) {
  std::string path;
  std::string src;
  int16_t w = 0;
  int16_t h = 0;
  if (!serialization::tryReadString(file, path, 1024) || !serialization::tryReadString(file, src, 1024) ||
      !serialization::tryReadPod(file, w) || !serialization::tryReadPod(file, h)) {
    return nullptr;
  }
  return std::make_unique<ImageBlock>(path, src, w, h);
}
