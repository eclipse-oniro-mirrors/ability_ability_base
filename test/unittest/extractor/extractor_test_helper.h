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

#ifndef OHOS_ABILITY_BASE_EXTRACTOR_TEST_HELPER_H
#define OHOS_ABILITY_BASE_EXTRACTOR_TEST_HELPER_H

#include <cstdint>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include <zlib.h>

#include "zip_file.h"
#include "zip_file_reader.h"

namespace OHOS {
namespace AbilityBase {
namespace TestHelper {
const std::string TEST_HAP_PATH("/system/app/com.ohos.settings/Settings.hap");
const std::string TEST_HAP_SEETINGS_PATH("/system/app/Settings/Settings.hap");
const std::string ERROR_HAP_PATH("/system/app/com.ohos.settings/XXX.hap");
const std::string TEST_THIRD_HAP_PATH("/data/app/el1/bundle/public/com.ohos.settings/Settings.hap");
const std::string MODULE_JSON_PATH("module.json");
const std::string CONFIG_JSON_PATH("config.json");
const std::string OUT_PATH("/data/module.json");
const std::string MAIN_ABILITY_PATH("ets/MainAbility");
const std::string FA_MAIN_ABILITY_PATH("assets/js/default");
const std::string ERROR_PATH("ets/MainAbilityXXX");
const std::string MAIN_ABILITY_FILENAME("ets/MainAbility/MainAbility.abc");
const std::string ERROR_FILENAME("ets/MainAbility/XXX.abc");

class MemoryZipFileReader final : public ZipFileReader {
public:
    MemoryZipFileReader() : ZipFileReader("memory") {}

    std::string ReadBuffer(size_t startPos, size_t bufferSize) override
    {
        if (startPos > data_.size() || bufferSize > data_.size() - startPos) {
            return {};
        }
        return std::string(reinterpret_cast<const char *>(data_.data() + startPos), bufferSize);
    }

    bool ReadBuffer(uint8_t *dst, size_t startPos, size_t bufferSize) override
    {
        if (dst == nullptr || startPos > data_.size() || bufferSize > data_.size() - startPos) {
            return false;
        }
        for (size_t index = 0; index < bufferSize; ++index) {
            dst[index] = data_[startPos + index];
        }
        return true;
    }

    void SetData(std::vector<uint8_t> data)
    {
        data_ = std::move(data);
        fileLen_ = data_.size();
    }

    const uint8_t *GetRawData() const
    {
        return data_.data();
    }

private:
    std::vector<uint8_t> data_;
};

constexpr uint16_t BITS_PER_BYTE = 8;
constexpr uint16_t ZIP_VERSION_NEEDED = 20;
constexpr uint16_t ZIP64_VERSION_NEEDED = 45;
constexpr uint16_t ZIP64_EXTRA_FIELD_SIZE = 12;
constexpr uint16_t ZIP64_SIZES_EXTRA_SIZE = 20;
constexpr uint16_t ZIP64_OFFSET_FIELD_SIZE = 8;
constexpr uint16_t ZIP64_SIZES_DATA_SIZE = 16;  // uncompressed + compressed, each 8 bytes
constexpr uint64_t ZIP64_EOCD_RECORD_SIZE = 44;
constexpr uint32_t TEST_LOCAL_HEADER_SIGNATURE = 0x04034b50;
constexpr uint32_t TEST_CENTRAL_DIR_SIGNATURE = 0x02014b50;
constexpr uint32_t TEST_EOCD_SIGNATURE = 0x06054b50;
constexpr uint32_t TEST_ZIP64_EOCD_SIGNATURE = 0x06064b50;
constexpr uint32_t TEST_ZIP64_LOCATOR_SIGNATURE = 0x07064b50;
constexpr uint16_t TEST_ZIP64_EXTRA_ID = 0x0001;
constexpr uint16_t TEST_UT_EXTRA_ID = 0x5455;
constexpr uint32_t TEST_DATA_DESC_SIGNATURE = 0x08074b50;
constexpr uint16_t TEST_FLAG_DATA_DESC = 0x8;
constexpr uint64_t TEST_ZIP64_SIZE_VALUE = 0x100000001ULL;
constexpr uint64_t TEST_DIR_SIZE_4G = 0x100000000ULL;
constexpr int ZIP64_TEST_ENTRY_COUNT = 70000;
constexpr uint16_t EXTRA_FIELD_HEADER_SIZE = 4;
constexpr uint16_t DISK_NUM_FIELD_SIZE = 4;
constexpr uint16_t UT_EXTRA_PAYLOAD_SIZE = 1;
constexpr uint8_t UT_EXTRA_PAYLOAD_BYTE = 3;
constexpr uint16_t ZIP_METHOD_DEFLATE = 8;
constexpr int32_t DEFLATE_MEM_LEVEL = 8;
void WriteUint64(std::vector<uint8_t> &data, size_t offset, uint64_t value);

void WriteUint32(std::vector<uint8_t> &data, size_t offset, uint32_t value);

void WriteUint16(std::vector<uint8_t> &data, size_t offset, uint16_t value);

uint32_t ReadUint32(const std::vector<uint8_t> &data, size_t offset);

template <typename T>
void AppendStruct(std::vector<uint8_t> &data, const T &value)
{
    const uint8_t *ptr = reinterpret_cast<const uint8_t *>(&value);
    data.insert(data.end(), ptr, ptr + sizeof(T));
}

void AppendUint16(std::vector<uint8_t> &data, uint16_t value);

struct ZipEntryInfo {
    std::string name;
    uint64_t localHeaderOffset = 0;
};

class ZipBuilder {
    std::vector<uint8_t> data_;
    std::vector<ZipEntryInfo> entries_;
    std::set<size_t> zip64OffsetEntries_;
    std::vector<uint64_t> zip64SizeDeclared_;

public:
    bool forceZip64 = false;
    int64_t declaredEntries = -1;
    uint64_t declaredDirSize = UINT64_MAX;
    uint64_t declaredDirOffset = UINT64_MAX;
    bool legacySizeSentinel = false;
    bool legacyOffsetSentinel = false;
    bool centralExtraNonZip64 = false;      // central sizes sentinel but extra holds no zip64 field
    uint16_t centralZip64FieldLength = 0;   // when > 0, central zip64 field uses this payload length
    bool centralDiskSentinel = false;       // central disk number set to UINT16_MAX

    void AddEntry(const std::string &name, uint8_t content)
    {
        ZipEntryInfo info;
        info.name = name;
        info.localHeaderOffset = data_.size();
        LocalHeader header;
        header.signature = TEST_LOCAL_HEADER_SIGNATURE;
        header.versionNeeded = ZIP_VERSION_NEEDED;
        header.flags = 0;
        header.compressionMethod = 0;
        header.modifiedTime = 0;
        header.modifiedDate = 0;
        header.crc = 0;
        header.compressedSize = 1;
        header.uncompressedSize = 1;
        header.nameSize = static_cast<uint16_t>(name.size());
        header.extraSize = 0;
        AppendStruct(data_, header);
        data_.insert(data_.end(), name.begin(), name.end());
        data_.push_back(content);
        entries_.push_back(info);
    }

    void AddEntryWithZip64Offset(const std::string &name, uint8_t content)
    {
        AddEntry(name, content);
        zip64OffsetEntries_.insert(entries_.size() - 1);
    }

    void AddEntryWithZip64Sizes(const std::string &name, uint8_t content, uint64_t declaredSize)
    {
        ZipEntryInfo info;
        info.name = name;
        info.localHeaderOffset = data_.size();
        LocalHeader header;
        header.signature = TEST_LOCAL_HEADER_SIGNATURE;
        header.versionNeeded = ZIP_VERSION_NEEDED;
        header.flags = 0;
        header.compressionMethod = 0;
        header.modifiedTime = 0;
        header.modifiedDate = 0;
        header.crc = 0;
        header.compressedSize = UINT32_MAX;
        header.uncompressedSize = UINT32_MAX;
        header.nameSize = static_cast<uint16_t>(name.size());
        header.extraSize = ZIP64_SIZES_EXTRA_SIZE;
        AppendStruct(data_, header);
        data_.insert(data_.end(), name.begin(), name.end());
        AppendUint16(data_, TEST_ZIP64_EXTRA_ID);
        AppendUint16(data_, ZIP64_SIZES_DATA_SIZE);
        for (size_t b = 0; b < ZIP64_OFFSET_FIELD_SIZE; b++) {
            data_.push_back(static_cast<uint8_t>(declaredSize >> (b * BITS_PER_BYTE)));
        }
        for (size_t b = 0; b < ZIP64_OFFSET_FIELD_SIZE; b++) {
            data_.push_back(static_cast<uint8_t>(declaredSize >> (b * BITS_PER_BYTE)));
        }
        data_.push_back(content);
        entries_.push_back(info);
        zip64SizeDeclared_.push_back(declaredSize);
    }

    uint16_t GetCentralExtraSize(bool zip64Sizes, bool zip64Offset) const
    {
        if (zip64Sizes && centralExtraNonZip64) {
            return static_cast<uint16_t>(EXTRA_FIELD_HEADER_SIZE + UT_EXTRA_PAYLOAD_SIZE);
        }
        if (zip64Sizes && centralZip64FieldLength > 0) {
            return static_cast<uint16_t>(EXTRA_FIELD_HEADER_SIZE + centralZip64FieldLength);
        }
        if (!zip64Sizes && !zip64Offset && centralDiskSentinel) {
            return static_cast<uint16_t>(EXTRA_FIELD_HEADER_SIZE + DISK_NUM_FIELD_SIZE);
        }
        return zip64Sizes ? ZIP64_SIZES_EXTRA_SIZE : (zip64Offset ? ZIP64_EXTRA_FIELD_SIZE : 0);
    }

    void AppendCentralExtraData(bool zip64Sizes, bool zip64Offset, uint64_t declaredSize, uint64_t offset)
    {
        if (zip64Sizes && centralExtraNonZip64) {
            AppendUint16(data_, TEST_UT_EXTRA_ID);
            AppendUint16(data_, UT_EXTRA_PAYLOAD_SIZE);
            data_.push_back(UT_EXTRA_PAYLOAD_BYTE);
        } else if (zip64Sizes && centralZip64FieldLength > 0) {
            AppendUint16(data_, TEST_ZIP64_EXTRA_ID);
            AppendUint16(data_, centralZip64FieldLength);
            for (uint16_t b = 0; b < centralZip64FieldLength; b++) {
                data_.push_back(0);
            }
        } else if (zip64Sizes) {
            AppendUint16(data_, TEST_ZIP64_EXTRA_ID);
            AppendUint16(data_, ZIP64_SIZES_DATA_SIZE);
            for (size_t b = 0; b < ZIP64_OFFSET_FIELD_SIZE; b++) {
                data_.push_back(static_cast<uint8_t>(declaredSize >> (b * BITS_PER_BYTE)));
            }
            for (size_t b = 0; b < ZIP64_OFFSET_FIELD_SIZE; b++) {
                data_.push_back(static_cast<uint8_t>(declaredSize >> (b * BITS_PER_BYTE)));
            }
        } else if (zip64Offset) {
            AppendUint16(data_, TEST_ZIP64_EXTRA_ID);
            AppendUint16(data_, ZIP64_OFFSET_FIELD_SIZE);
            for (size_t b = 0; b < ZIP64_OFFSET_FIELD_SIZE; b++) {
                data_.push_back(static_cast<uint8_t>(offset >> (b * BITS_PER_BYTE)));
            }
        } else if (centralDiskSentinel) {
            AppendUint16(data_, TEST_ZIP64_EXTRA_ID);
            AppendUint16(data_, DISK_NUM_FIELD_SIZE);
            for (size_t b = 0; b < DISK_NUM_FIELD_SIZE; b++) {
                data_.push_back(0);
            }
        }
    }

    void AppendCentralEntry(size_t index, const ZipEntryInfo &info)
    {
        bool zip64Offset = zip64OffsetEntries_.count(index) > 0;
        bool zip64Sizes = index < zip64SizeDeclared_.size() && zip64SizeDeclared_[index] > 0;
        uint64_t declaredSize = zip64Sizes ? zip64SizeDeclared_[index] : 0;

        CentralDirEntry cd;
        cd.signature = TEST_CENTRAL_DIR_SIGNATURE;
        cd.versionMade = ZIP_VERSION_NEEDED;
        cd.versionNeeded = ZIP_VERSION_NEEDED;
        cd.flags = 0;
        cd.compressionMethod = 0;
        cd.modifiedTime = 0;
        cd.modifiedDate = 0;
        cd.crc = 0;
        cd.compressedSize = zip64Sizes ? UINT32_MAX : 1;
        cd.uncompressedSize = zip64Sizes ? UINT32_MAX : 1;
        cd.nameSize = static_cast<uint16_t>(info.name.size());
        cd.extraSize = GetCentralExtraSize(zip64Sizes, zip64Offset);
        cd.commentSize = 0;
        cd.diskNumStart = centralDiskSentinel ? UINT16_MAX : 0;
        cd.internalAttr = 0;
        cd.externalAttr = 0;
        cd.localHeaderOffset = zip64Offset ? UINT32_MAX : static_cast<uint32_t>(info.localHeaderOffset);
        AppendStruct(data_, cd);
        data_.insert(data_.end(), info.name.begin(), info.name.end());
        AppendCentralExtraData(zip64Sizes, zip64Offset, declaredSize, info.localHeaderOffset);
    }

    void AppendEndRecords(uint64_t cdOffset, uint64_t cdSize, uint64_t declaredCount, bool zip64)
    {
        if (zip64) {
            uint64_t zip64Pos = data_.size();
            Zip64EndDir z;
            z.signature = TEST_ZIP64_EOCD_SIGNATURE;
            z.recordSize = ZIP64_EOCD_RECORD_SIZE;
            z.versionMade = ZIP64_VERSION_NEEDED;
            z.versionNeeded = ZIP64_VERSION_NEEDED;
            z.numDisk = 0;
            z.startDiskOfCentralDir = 0;
            z.totalEntriesInThisDisk = declaredCount;
            z.totalEntries = declaredCount;
            z.sizeOfCentralDir = (declaredDirSize == UINT64_MAX ? cdSize : declaredDirSize);
            z.offset = (declaredDirOffset == UINT64_MAX ? cdOffset : declaredDirOffset);
            AppendStruct(data_, z);
            Zip64EndLocator loc;
            loc.signature = TEST_ZIP64_LOCATOR_SIGNATURE;
            loc.startDisk = 0;
            loc.endDirOffset = zip64Pos;
            loc.diskCount = 1;
            AppendStruct(data_, loc);
        }
        EndDir end;
        end.signature = TEST_EOCD_SIGNATURE;
        end.numDisk = 0;
        end.startDiskOfCentralDir = 0;
        end.commentLen = 0;
        if (zip64) {
            end.totalEntriesInThisDisk = UINT16_MAX;
            end.totalEntries = UINT16_MAX;
            end.sizeOfCentralDir = legacySizeSentinel ? UINT32_MAX : static_cast<uint32_t>(cdSize);
            end.offset = legacyOffsetSentinel ? UINT32_MAX : static_cast<uint32_t>(cdOffset);
        } else {
            end.totalEntriesInThisDisk = static_cast<uint16_t>(declaredCount);
            end.totalEntries = static_cast<uint16_t>(declaredCount);
            end.sizeOfCentralDir = static_cast<uint32_t>(cdSize);
            end.offset = static_cast<uint32_t>(cdOffset);
        }
        AppendStruct(data_, end);
    }

    std::vector<uint8_t> Finish()
    {
        uint64_t cdOffset = data_.size();
        for (size_t i = 0; i < entries_.size(); i++) {
            AppendCentralEntry(i, entries_[i]);
        }
        uint64_t cdSize = data_.size() - cdOffset;
        uint64_t declaredCount = declaredEntries >= 0 ? static_cast<uint64_t>(declaredEntries) : entries_.size();
        bool zip64 = forceZip64 || entries_.size() > UINT16_MAX;
        AppendEndRecords(cdOffset, cdSize, declaredCount, zip64);
        return data_;
    }
};

bool HasTestHap(const std::string &path);

std::vector<uint8_t> RawDeflate(const std::string &content);

std::vector<uint8_t> BuildDeflatedZip(const std::string &name, const std::string &content);

bool WriteAllBytes(const std::string &path, const std::vector<uint8_t> &data);

std::string BuildFallbackHap();
}  // namespace TestHelper
}  // namespace AbilityBase
}  // namespace OHOS

#endif  // OHOS_ABILITY_BASE_EXTRACTOR_TEST_HELPER_H
