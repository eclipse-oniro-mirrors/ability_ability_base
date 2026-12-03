/*
 * Copyright (c) 2026 Huawei Device Co., Ltd.
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "extractor_test_helper.h"

#include <string>
#include <vector>

#include <zlib.h>

namespace OHOS {
namespace AbilityBase {
namespace TestHelper {
void WriteUint64(std::vector<uint8_t> &data, size_t offset, uint64_t value)
{
    for (size_t index = 0; index < sizeof(uint64_t); ++index) {
        data[offset + index] = static_cast<uint8_t>(value >> (index * BITS_PER_BYTE));
    }
}

void WriteUint32(std::vector<uint8_t> &data, size_t offset, uint32_t value)
{
    for (size_t index = 0; index < sizeof(uint32_t); ++index) {
        data[offset + index] = static_cast<uint8_t>(value >> (index * BITS_PER_BYTE));
    }
}

void WriteUint16(std::vector<uint8_t> &data, size_t offset, uint16_t value)
{
    data[offset] = static_cast<uint8_t>(value);
    data[offset + 1] = static_cast<uint8_t>(value >> BITS_PER_BYTE);
}

uint32_t ReadUint32(const std::vector<uint8_t> &data, size_t offset)
{
    uint32_t value = 0;
    for (size_t index = 0; index < sizeof(uint32_t); ++index) {
        value |= static_cast<uint32_t>(data[offset + index]) << (index * BITS_PER_BYTE);
    }
    return value;
}

void AppendUint16(std::vector<uint8_t> &data, uint16_t value)
{
    data.push_back(static_cast<uint8_t>(value));
    data.push_back(static_cast<uint8_t>(value >> BITS_PER_BYTE));
}

bool HasTestHap(const std::string &path)
{
    std::ifstream ifs(path.c_str());
    return ifs.good();
}

std::vector<uint8_t> RawDeflate(const std::string &content)
{
    z_stream stream{};
    int32_t initRet = deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS,
        DEFLATE_MEM_LEVEL, Z_DEFAULT_STRATEGY);
    if (initRet != Z_OK) {
        return {};
    }
    uLong bound = deflateBound(&stream, static_cast<uLong>(content.size()));
    std::vector<uint8_t> out(static_cast<size_t>(bound));
    stream.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(content.data()));
    stream.avail_in = static_cast<uInt>(content.size());
    stream.next_out = out.data();
    stream.avail_out = static_cast<uInt>(out.size());
    int32_t ret = deflate(&stream, Z_FINISH);
    size_t produced = out.size() - stream.avail_out;
    deflateEnd(&stream);
    if (ret != Z_STREAM_END) {
        return {};
    }
    out.resize(produced);
    return out;
}

std::vector<uint8_t> BuildDeflatedZip(const std::string &name, const std::string &content)
{
    std::vector<uint8_t> compressed = RawDeflate(content);
    std::vector<uint8_t> data;
    LocalHeader header;
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.versionNeeded = ZIP_VERSION_NEEDED;
    header.flags = 0;
    header.compressionMethod = ZIP_METHOD_DEFLATE;
    header.crc = static_cast<uint32_t>(crc32(0L, reinterpret_cast<const Bytef *>(content.data()),
        static_cast<uInt>(content.size())));
    header.compressedSize = static_cast<uint32_t>(compressed.size());
    header.uncompressedSize = static_cast<uint32_t>(content.size());
    header.nameSize = static_cast<uint16_t>(name.size());
    header.extraSize = 0;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.insert(data.end(), compressed.begin(), compressed.end());

    uint64_t cdOffset = data.size();
    CentralDirEntry cd;
    cd.signature = TEST_CENTRAL_DIR_SIGNATURE;
    cd.versionMade = ZIP_VERSION_NEEDED;
    cd.versionNeeded = ZIP_VERSION_NEEDED;
    cd.flags = 0;
    cd.compressionMethod = ZIP_METHOD_DEFLATE;
    cd.crc = header.crc;
    cd.compressedSize = header.compressedSize;
    cd.uncompressedSize = header.uncompressedSize;
    cd.nameSize = header.nameSize;
    cd.extraSize = 0;
    cd.commentSize = 0;
    cd.diskNumStart = 0;
    cd.localHeaderOffset = 0;
    AppendStruct(data, cd);
    data.insert(data.end(), name.begin(), name.end());

    uint64_t cdSize = data.size() - cdOffset;
    EndDir end;
    end.signature = TEST_EOCD_SIGNATURE;
    end.numDisk = 0;
    end.startDiskOfCentralDir = 0;
    end.totalEntriesInThisDisk = 1;
    end.totalEntries = 1;
    end.sizeOfCentralDir = static_cast<uint32_t>(cdSize);
    end.offset = static_cast<uint32_t>(cdOffset);
    end.commentLen = 0;
    AppendStruct(data, end);
    return data;
}

bool WriteAllBytes(const std::string &path, const std::vector<uint8_t> &data)
{
    std::ofstream ofs(path, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        return false;
    }
    ofs.write(reinterpret_cast<const char *>(data.data()), static_cast<std::streamsize>(data.size()));
    return ofs.good();
}

std::string BuildFallbackHap()
{
    ZipBuilder builder;
    builder.AddEntry("module.json", 'm');
    builder.AddEntry("ets/MainAbility/MainAbility.abc", 'a');
    builder.AddEntry("resources.index", 'r');
    auto bytes = builder.Finish();
    const std::vector<std::string> candidates = {
        "/data/test/extractor_test_fallback.hap",
        "/data/local/tmp/extractor_test_fallback.hap",
        "/tmp/extractor_test_fallback.hap",
        "./extractor_test_fallback.hap",
    };
    for (const auto &path : candidates) {
        if (WriteAllBytes(path, bytes)) {
            return path;
        }
    }
    return "";
}
}  // namespace TestHelper
}  // namespace AbilityBase
}  // namespace OHOS
