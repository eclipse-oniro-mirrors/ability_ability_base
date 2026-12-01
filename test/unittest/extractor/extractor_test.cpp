/*
 * Copyright (c) 2022 Huawei Device Co., Ltd.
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

#include <algorithm>
#include <fstream>
#include <gtest/gtest.h>
#include <iostream>
#include <utility>
#include <vector>
#define private public
#define protected public
#include "zip_file.h"
#include "zip_file_reader_io.h"
#include "extractor.h"
#undef private
#undef protected

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityBase {
namespace {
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
constexpr uint64_t TEST_ZIP64_SIZE_VALUE = 0x100000001ULL;
constexpr uint64_t TEST_DIR_SIZE_4G = 0x100000000ULL;
constexpr int ZIP64_TEST_ENTRY_COUNT = 70000;
void WriteUint64(std::vector<uint8_t> &data, size_t offset, uint64_t value)
{
    for (size_t index = 0; index < sizeof(uint64_t); ++index) {
        data[offset + index] = static_cast<uint8_t>(value >> (index * BITS_PER_BYTE));
    }
}

template <typename T>
void AppendStruct(std::vector<uint8_t> &data, const T &value)
{
    const uint8_t *ptr = reinterpret_cast<const uint8_t *>(&value);
    data.insert(data.end(), ptr, ptr + sizeof(T));
}

void AppendUint16(std::vector<uint8_t> &data, uint16_t value)
{
    data.push_back(static_cast<uint8_t>(value));
    data.push_back(static_cast<uint8_t>(value >> BITS_PER_BYTE));
}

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

    void AppendCentralEntry(size_t index, const ZipEntryInfo &info)
    {
        bool zip64Offset = zip64OffsetEntries_.count(index) > 0;
        CentralDirEntry cd;
        cd.signature = TEST_CENTRAL_DIR_SIGNATURE;
        cd.versionMade = ZIP_VERSION_NEEDED;
        cd.versionNeeded = ZIP_VERSION_NEEDED;
        cd.flags = 0;
        cd.compressionMethod = 0;
        cd.modifiedTime = 0;
        cd.modifiedDate = 0;
        cd.crc = 0;
        bool zip64Sizes = index < zip64SizeDeclared_.size() && zip64SizeDeclared_[index] > 0;
        uint64_t declaredSize = zip64Sizes ? zip64SizeDeclared_[index] : 0;
        cd.compressedSize = zip64Sizes ? UINT32_MAX : 1;
        cd.uncompressedSize = zip64Sizes ? UINT32_MAX : 1;
        cd.nameSize = static_cast<uint16_t>(info.name.size());
        cd.extraSize = zip64Sizes ? ZIP64_SIZES_EXTRA_SIZE : (zip64Offset ? ZIP64_EXTRA_FIELD_SIZE : 0);
        cd.commentSize = 0;
        cd.diskNumStart = 0;
        cd.internalAttr = 0;
        cd.externalAttr = 0;
        cd.localHeaderOffset = zip64Offset ? UINT32_MAX : static_cast<uint32_t>(info.localHeaderOffset);
        AppendStruct(data_, cd);
        data_.insert(data_.end(), info.name.begin(), info.name.end());
        if (zip64Sizes) {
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
            uint64_t offsetValue = info.localHeaderOffset;
            for (size_t b = 0; b < ZIP64_OFFSET_FIELD_SIZE; b++) {
                data_.push_back(static_cast<uint8_t>(offsetValue >> (b * BITS_PER_BYTE)));
            }
        }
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

void InitZipWithData(ZipFile &zipFile, std::shared_ptr<MemoryZipFileReader> reader, std::vector<uint8_t> data)
{
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();
    zipFile.fileStartPos_ = 0;
}
} // namespace
class ExtractorTest : public testing::Test {
public:
    static void SetUpTestCase();
    static void TearDownTestCase();
    void SetUp();
    void TearDown();

    std::string testPath_;
    static bool addToMap_;
};

bool ExtractorTest::addToMap_ = false;

void ExtractorTest::SetUpTestCase()
{}

void ExtractorTest::TearDownTestCase()
{}

void ExtractorTest::SetUp()
{
    std::ifstream ifs(TEST_HAP_PATH.c_str());
    if (ifs.good()) {
        testPath_ = TEST_HAP_PATH;
    } else {
        testPath_ = TEST_HAP_SEETINGS_PATH;
    }
}

void ExtractorTest::TearDown()
{}

HWTEST_F(ExtractorTest, ReadLocalSizes_SingleZip64Size_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    zipFile.zipFileReader_ = reader;

    auto checkSingleSize = [&zipFile, &reader](bool uncompressedSizeIsZip64) {
        LocalHeader header;
        header.uncompressedSize = uncompressedSizeIsZip64 ? UINT32_MAX : 100;
        header.compressedSize = uncompressedSizeIsZip64 ? 200 : UINT32_MAX;
        header.extraSize = 12;

        std::vector<uint8_t> data(sizeof(LocalHeader) + header.extraSize, 0);
        std::copy(reinterpret_cast<const uint8_t *>(&header),
            reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
        size_t extraOffset = sizeof(LocalHeader);
        data[extraOffset] = 0x01;
        data[extraOffset + 1] = 0x00;
        data[extraOffset + 2] = 0x08;
        data[extraOffset + 3] = 0x00;
        WriteUint64(data, extraOffset + 4, TEST_ZIP64_SIZE_VALUE);
        reader->SetData(std::move(data));
        zipFile.fileLength_ = reader->GetFileLen();

        uint64_t compressedSize = 0;
        uint64_t uncompressedSize = 0;
        bool usesZip64Size = false;
        EXPECT_TRUE(zipFile.ReadLocalSizes(0, header, compressedSize, uncompressedSize, usesZip64Size));
        EXPECT_TRUE(usesZip64Size);
        if (uncompressedSizeIsZip64) {
            EXPECT_EQ(uncompressedSize, TEST_ZIP64_SIZE_VALUE);
            EXPECT_EQ(compressedSize, 200);
        } else {
            EXPECT_EQ(uncompressedSize, 100);
            EXPECT_EQ(compressedSize, TEST_ZIP64_SIZE_VALUE);
        }
    };

    checkSingleSize(true);
    checkSingleSize(false);
}

HWTEST_F(ExtractorTest, ReadLocalSizes_NonZip64Extra_001, TestSize.Level1)
{
    // A local extra field that holds no zip64 entry (here a UT field 0x5455) must not fail the
    // entry: sizes come from the 32-bit header fields, so ReadLocalSizes has to succeed.
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    zipFile.zipFileReader_ = reader;

    LocalHeader header{};
    header.uncompressedSize = 100;
    header.compressedSize = 200;
    header.extraSize = 5;

    std::vector<uint8_t> data(sizeof(LocalHeader) + header.extraSize, 0);
    std::copy(reinterpret_cast<const uint8_t *>(&header),
        reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
    size_t extraOffset = sizeof(LocalHeader);
    data[extraOffset] = 0x55;      // extra field id 0x5455 (UT), length 1
    data[extraOffset + 1] = 0x54;
    data[extraOffset + 2] = 0x01;
    data[extraOffset + 3] = 0x00;
    data[extraOffset + 4] = 0x03;
    reader->SetData(std::move(data));
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = 0;
    uint64_t uncompressedSize = 0;
    bool usesZip64Size = false;
    EXPECT_TRUE(zipFile.ReadLocalSizes(0, header, compressedSize, uncompressedSize, usesZip64Size));
    EXPECT_FALSE(usesZip64Size);
    EXPECT_EQ(compressedSize, 200);
    EXPECT_EQ(uncompressedSize, 100);
}


HWTEST_F(ExtractorTest, Zip64EntriesOver65535_001, TestSize.Level1)
{
    ZipBuilder builder;
    for (int i = 0; i < ZIP64_TEST_ENTRY_COUNT; i++) {
        std::ostringstream nameStream;
        nameStream << 'f' << std::setw(5) << std::setfill('0') << i << ".txt";
        builder.AddEntry(nameStream.str(), 'x');
    }
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_EQ(zipFile.centralDirectory_.entryCount, 70000ULL);
    ASSERT_TRUE(zipFile.ParseAllEntries());
    EXPECT_EQ(zipFile.entriesMap_.size(), 70000U);
    ZipEntry entry;
    ASSERT_TRUE(zipFile.GetEntry("f00000.txt", entry));
    ASSERT_TRUE(zipFile.GetEntry("f69999.txt", entry));
    EXPECT_EQ(entry.compressedSize, 1ULL);
    std::unique_ptr<uint8_t[]> out;
    size_t len = 0;
    ASSERT_TRUE(zipFile.ExtractToBufByName("f69999.txt", out, len));
    ASSERT_EQ(len, 1U);
    EXPECT_EQ(out[0], 'x');
}

HWTEST_F(ExtractorTest, Zip64EndDirectory_Parse_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    builder.AddEntry("c.txt", 'c');
    builder.forceZip64 = true;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_EQ(zipFile.centralDirectory_.entryCount, 3ULL);
    ASSERT_TRUE(zipFile.ParseAllEntries());
    EXPECT_EQ(zipFile.entriesMap_.size(), 3U);
    std::unique_ptr<uint8_t[]> out;
    size_t len = 0;
    ASSERT_TRUE(zipFile.ExtractToBufByName("b.txt", out, len));
    ASSERT_EQ(len, 1U);
    EXPECT_EQ(out[0], 'b');
}

HWTEST_F(ExtractorTest, Zip64EndDirectory_LegacyMismatch_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    builder.AddEntry("c.txt", 'c');
    builder.forceZip64 = true;
    builder.declaredDirOffset = 0;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, CentralDirSizeOver4G_Rejected_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    builder.AddEntry("c.txt", 'c');
    builder.forceZip64 = true;
    builder.declaredDirSize = TEST_DIR_SIZE_4G;
    builder.legacySizeSentinel = true;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, CentralDirCountUnderstated_Zip32_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    builder.AddEntry("c.txt", 'c');
    builder.declaredEntries = 2;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, CentralDirCountUnderstated_Zip64_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    builder.AddEntry("c.txt", 'c');
    builder.forceZip64 = true;
    builder.declaredEntries = 2;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, Zip64OffsetOnlyExtra_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Offset("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    ZipEntry entry;
    ASSERT_TRUE(zipFile.GetEntry("a.txt", entry));
    EXPECT_NE(entry.localHeaderOffset, static_cast<uint64_t>(UINT32_MAX));
    EXPECT_FALSE(entry.usesZip64Size);
    std::unique_ptr<uint8_t[]> out;
    size_t len = 0;
    ASSERT_TRUE(zipFile.ExtractToBufByName("a.txt", out, len));
    ASSERT_EQ(len, 1U);
    EXPECT_EQ(out[0], 'a');
}

/*
 * Feature: Extractor
 * Function: Init
 * SubFunction: NA
 * FunctionPoints:Init extractor
 * EnvConditions: NA
 * CaseDescription: Create extractor, call Init function.
 */
HWTEST_F(ExtractorTest, ExtractorInit_001, TestSize.Level1)
{
    std::string loadPath;
    std::shared_ptr<Extractor> extractor1 = std::make_shared<Extractor>(loadPath);
    EXPECT_FALSE(extractor1->Init());

    std::shared_ptr<Extractor> extractor2 = std::make_shared<Extractor>(testPath_);
    EXPECT_TRUE(extractor2->Init());
}

/*
 * Feature: Extractor
 * Function: GetExtractor
 * SubFunction: NA
 * FunctionPoints:Create extractor
 * EnvConditions: NA
 * CaseDescription: Create extractor.
 */
HWTEST_F(ExtractorTest, ExtractorCreate_001, TestSize.Level1)
{
    bool newCreate = false;
    std::string loadPath;
    std::shared_ptr<Extractor> extractor1 = ExtractorUtil::GetExtractor(loadPath, newCreate);
    EXPECT_TRUE(extractor1 == nullptr);
    EXPECT_FALSE(newCreate);

    loadPath = ERROR_HAP_PATH;
    std::shared_ptr<Extractor> extractor2 = ExtractorUtil::GetExtractor(loadPath, newCreate);
    EXPECT_TRUE(extractor2 == nullptr);
    EXPECT_FALSE(newCreate);

    std::shared_ptr<Extractor> extractor3 = ExtractorUtil::GetExtractor(testPath_, newCreate);
    EXPECT_TRUE(extractor3 != nullptr);

    loadPath = TEST_THIRD_HAP_PATH;
    std::shared_ptr<Extractor> extractor4 = ExtractorUtil::GetExtractor(loadPath, newCreate);
    EXPECT_TRUE(extractor4 == nullptr);
    EXPECT_FALSE(newCreate);
}

/*
 * Feature: Extractor
 * Function: GetLoadFilePath
 * SubFunction: NA
 * FunctionPoints:Get load file path
 * EnvConditions: NA
 * CaseDescription: Get load file path.
 */
HWTEST_F(ExtractorTest, GetLoadFilePath_001, TestSize.Level1)
{
    std::string loadPath;
    std::string loadFilePath = ExtractorUtil::GetLoadFilePath(loadPath);
    EXPECT_TRUE(loadPath == loadFilePath);

    loadPath = ERROR_HAP_PATH;
    loadFilePath = ExtractorUtil::GetLoadFilePath(loadPath);
    EXPECT_TRUE(loadPath == loadFilePath);

    loadPath = testPath_;
    loadFilePath = ExtractorUtil::GetLoadFilePath(loadPath);
    EXPECT_TRUE(loadPath == loadFilePath);

    loadPath = TEST_THIRD_HAP_PATH;
    loadFilePath = ExtractorUtil::GetLoadFilePath(loadPath);
    ExtractorUtil::DeleteExtractor(loadPath);
    EXPECT_TRUE(loadPath != loadFilePath);
}

/*
 * Feature: Extractor
 * Function: GetFileBuffer
 * SubFunction: NA
 * FunctionPoints:Get file buffer
 * EnvConditions: NA
 * CaseDescription: Create extractor, call get file buffer function.
 */
HWTEST_F(ExtractorTest, GetFileBuffer_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    std::ostringstream outStream;
    std::string srcPath = MODULE_JSON_PATH;
    EXPECT_FALSE(extractor->GetFileBuffer(srcPath, outStream));

    extractor->Init();
    EXPECT_FALSE(extractor->GetFileBuffer("", outStream));
    EXPECT_FALSE(extractor->GetFileBuffer(CONFIG_JSON_PATH, outStream));
    EXPECT_TRUE(extractor->GetFileBuffer(srcPath, outStream));
    EXPECT_TRUE(sizeof(outStream) > 0);
}

/*
 * Feature: Extractor
 * Function: GetFileList
 * SubFunction: NA
 * FunctionPoints:Get file list
 * EnvConditions: NA
 * CaseDescription: Create extractor, call get file list function.
 */
HWTEST_F(ExtractorTest, GetFileList_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    std::vector<std::string> fileList;
    std::string srcPath = MAIN_ABILITY_PATH;
    EXPECT_FALSE(extractor->GetFileList(srcPath, fileList));

    extractor->Init();
    EXPECT_FALSE(extractor->GetFileList("", fileList));
    EXPECT_TRUE(extractor->GetFileList(FA_MAIN_ABILITY_PATH, fileList));
    EXPECT_TRUE(fileList.size() == 0);
}

/*
 * Feature: Extractor
 * Function: GetFileList
 * SubFunction: NA
 * FunctionPoints:Get file list
 * EnvConditions: NA
 * CaseDescription: Create extractor, call get file list function.
 */
HWTEST_F(ExtractorTest, GetFileList_002, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);

    extractor->initial_ = true;
    extractor->zipFile_.entriesMap_.emplace("a/b/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a/b.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b/c/", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("c", ZipEntry());
    extractor->zipFile_.isOpen_ = true;

    std::vector<std::string> fileList;
    extractor->GetFileList("b", fileList);
    EXPECT_TRUE(fileList.size() == 1);
    EXPECT_TRUE(fileList[0] == "b/c.txt");

    fileList.clear();
    extractor->GetFileList("a/", fileList);
    EXPECT_TRUE(fileList.size() == 3);
    std::set<std::string> firstSet(fileList.begin(), fileList.end());
    EXPECT_TRUE(firstSet.size() == 3);

    fileList.clear();
    extractor->GetFileList("/", fileList);
    EXPECT_TRUE(fileList.size() == 7);

    extractor->SetCacheMode(CacheMode::CACHE_ALL);

    fileList.clear();
    extractor->GetFileList("b", fileList);
    EXPECT_TRUE(fileList.size() == 1);
    EXPECT_TRUE(fileList[0] == "b/c.txt");

    fileList.clear();
    extractor->GetFileList("a/", fileList);
    EXPECT_TRUE(fileList.size() == 3);
    for (const auto &name : fileList) {
        EXPECT_TRUE(firstSet.count(name) > 0);
    }

    fileList.clear();
    extractor->GetFileList("/", fileList);
    EXPECT_TRUE(fileList.size() == 7);
}

/*
 * Feature: Extractor
 * Function: GetFileList
 * SubFunction: NA
 * FunctionPoints:Get file list
 * EnvConditions: NA
 * CaseDescription: Create extractor, call get file list function.
 */
HWTEST_F(ExtractorTest, GetFileList_003, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);

    extractor->initial_ = true;
    extractor->zipFile_.entriesMap_.emplace("a/b/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a/b.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b/c/", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("c", ZipEntry());
    extractor->zipFile_.isOpen_ = true;

    std::set<std::string> fileList;
    extractor->GetFileList("b", fileList);
    EXPECT_TRUE(fileList.size() == 2);
    EXPECT_TRUE(fileList.count("c.txt") > 0);
    EXPECT_TRUE(fileList.count("c") > 0);

    fileList.clear();
    extractor->GetFileList("/", fileList);
    EXPECT_TRUE(fileList.size() == 5);
    EXPECT_TRUE(fileList.count("a") > 0);
    EXPECT_TRUE(fileList.count("a.txt") > 0);
    EXPECT_TRUE(fileList.count("b.txt") > 0);
    EXPECT_TRUE(fileList.count("b") > 0);
    EXPECT_TRUE(fileList.count("c") > 0);

    fileList.clear();
    extractor->GetFileList("a/", fileList);
    EXPECT_TRUE(fileList.size() == 3);
    EXPECT_TRUE(fileList.count("c.txt") > 0);
    EXPECT_TRUE(fileList.count("b") > 0);

    extractor->SetCacheMode(CacheMode::CACHE_ALL);

    fileList.clear();
    extractor->GetFileList("b", fileList);
    EXPECT_TRUE(fileList.size() == 2);
    EXPECT_TRUE(fileList.count("c.txt") > 0);
    EXPECT_TRUE(fileList.count("c") > 0);

    fileList.clear();
    extractor->GetFileList("/", fileList);
    EXPECT_TRUE(fileList.size() == 5);
    EXPECT_TRUE(fileList.count("a") > 0);
    EXPECT_TRUE(fileList.count("a.txt") > 0);
    EXPECT_TRUE(fileList.count("b.txt") > 0);
    EXPECT_TRUE(fileList.count("b") > 0);
    EXPECT_TRUE(fileList.count("c") > 0);

    fileList.clear();
    extractor->GetFileList("a/", fileList);
    EXPECT_TRUE(fileList.size() == 3);
    EXPECT_TRUE(fileList.count("c.txt") > 0);
    EXPECT_TRUE(fileList.count("b") > 0);
}

/*
 * Feature: Extractor
 * Function: HasEntry
 * SubFunction: NA
 * FunctionPoints:Has entry
 * EnvConditions: NA
 * CaseDescription: Create extractor, call has entry function.
 */
HWTEST_F(ExtractorTest, HasEntry_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    std::string fileName = MAIN_ABILITY_FILENAME;
    EXPECT_FALSE(extractor->HasEntry(fileName));

    extractor->Init();
    EXPECT_FALSE(extractor->HasEntry(""));
    EXPECT_FALSE(extractor->HasEntry(ERROR_FILENAME));
}

/*
 * Feature: Extractor
 * Function: IsDirExist
 * SubFunction: NA
 * FunctionPoints:Is dir exist
 * EnvConditions: NA
 * CaseDescription: Create extractor, call is dir exist function.
 */
HWTEST_F(ExtractorTest, IsDirExist_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    std::string srcPath = MAIN_ABILITY_PATH;
    EXPECT_FALSE(extractor->IsDirExist(srcPath));

    extractor->Init();
    EXPECT_FALSE(extractor->IsDirExist(""));
    EXPECT_FALSE(extractor->IsDirExist(ERROR_PATH));
}

/*
 * Feature: Extractor
 * Function: IsDirExist
 * SubFunction: NA
 * FunctionPoints:Is dir exist
 * EnvConditions: NA
 * CaseDescription: Create extractor, call is dir exist function.
 */
HWTEST_F(ExtractorTest, IsDirExist_002, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);

    extractor->initial_ = true;
    extractor->zipFile_.entriesMap_.emplace("a/b/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a/b.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("a.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b/c.txt", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("b/c/", ZipEntry());
    extractor->zipFile_.entriesMap_.emplace("c", ZipEntry());
    extractor->zipFile_.isOpen_ = true;

    EXPECT_FALSE(extractor->IsDirExist(""));
    EXPECT_TRUE(extractor->IsDirExist("/"));
    EXPECT_TRUE(extractor->IsDirExist("a"));
    EXPECT_TRUE(extractor->IsDirExist("b/c"));
    EXPECT_TRUE(extractor->IsDirExist("b/c/"));
    EXPECT_FALSE(extractor->IsDirExist("a.txt"));
    EXPECT_FALSE(extractor->IsDirExist("a.txt/"));
    EXPECT_FALSE(extractor->IsDirExist("d"));
    EXPECT_FALSE(extractor->IsDirExist("d/"));
    EXPECT_FALSE(extractor->IsDirExist("a/b/c.txt"));

    extractor->SetCacheMode(CacheMode::CACHE_ALL);

    EXPECT_FALSE(extractor->IsDirExist(""));
    EXPECT_TRUE(extractor->IsDirExist("/"));
    EXPECT_TRUE(extractor->IsDirExist("a"));
    EXPECT_TRUE(extractor->IsDirExist("b/c"));
    EXPECT_TRUE(extractor->IsDirExist("b/c/"));
    EXPECT_FALSE(extractor->IsDirExist("a.txt"));
    EXPECT_FALSE(extractor->IsDirExist("a.txt/"));
    EXPECT_FALSE(extractor->IsDirExist("d"));
    EXPECT_FALSE(extractor->IsDirExist("a/b/c.txt"));
}

/*
 * Feature: Extractor
 * Function: ExtractByName
 * SubFunction: NA
 * FunctionPoints:Extract by name
 * EnvConditions: NA
 * CaseDescription: Create extractor, call extract by name function.
 */
HWTEST_F(ExtractorTest, ExtractByName_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    std::ostringstream outStream;
    std::string srcPath = MODULE_JSON_PATH;
    EXPECT_FALSE(extractor->ExtractByName(srcPath, outStream));

    extractor->Init();
    EXPECT_FALSE(extractor->ExtractByName("", outStream));
    EXPECT_TRUE(extractor->ExtractByName(srcPath, outStream));
    EXPECT_TRUE(sizeof(outStream) > 0);
}

/*
 * Feature: Extractor
 * Function: GetSpecifiedTypeFiles
 * SubFunction: NA
 * FunctionPoints:Get specified type files
 * EnvConditions: NA
 * CaseDescription: Create extractor, call get specified type files function.
 */
HWTEST_F(ExtractorTest, GetSpecifiedTypeFiles_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    EXPECT_TRUE(fileList.size() == 0);
    extractor->Init();
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    EXPECT_TRUE(fileList.size() > 0);
}

/*
 * Feature: Extractor
 * Function: ExtractToBufByName
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create extractor, call ExtractToBufByName function.
 */
HWTEST_F(ExtractorTest, ExtractToBufByName_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor1 = std::make_shared<Extractor>(testPath_);
    extractor1->Init();
    std::unique_ptr<uint8_t[]> data;
    size_t len = 0;
    EXPECT_FALSE(extractor1->ExtractToBufByName("", data, len));
}

/*
 * Feature: Extractor
 * Function: GetData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create extractor, call GetData function.
 */
HWTEST_F(ExtractorTest, GetData_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor1 = std::make_shared<Extractor>(testPath_);
    std::string fileName = "www";
    extractor1->GetData(fileName);
    extractor1->GetSafeData(fileName);
    bool res = extractor1->IsHapCompress(fileName);
    EXPECT_EQ(res, false);
}

/*
 * Feature: ExtractResourceManager
 * Function: UnzipData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create ExtractResourceManager, call UnzipData function.
 */
HWTEST_F(ExtractorTest, UnzipData_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor1 = std::make_shared<Extractor>(testPath_);
    extractor1->Init();
    std::unique_ptr<FileMapper> fileMapper = std::make_unique<FileMapper>();
    std::unique_ptr<uint8_t[]> data;
    size_t len = 0;
    EXPECT_FALSE(extractor1->UnzipData(std::move(fileMapper), data, len));
}

/*
 * Feature: ExtractResourceManager
 * Function: SetAutoCloseFd
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create ExtractResourceManager, call SetAutoCloseFd function.
 */
HWTEST_F(ExtractorTest, SetAutoCloseFd_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->initial_ = true;

    auto zipFileReader = std::make_shared<ZipFileReaderIo>(testPath_);
    zipFileReader->closable_ = false;
    extractor->zipFile_.zipFileReader_ = zipFileReader;
    extractor->SetAutoCloseFd(true);

    EXPECT_TRUE(extractor->zipFile_.zipFileReader_->closable_);
}

/*
 * Feature: ExtractResourceManager
 * Function: GetDataOffsetRelative
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create ExtractResourceManager, call GetDataOffsetRelative function.
 */
HWTEST_F(ExtractorTest, GetDataOffsetRelative_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->initial_ = true;

    auto zipFileReader = std::make_shared<ZipFileReaderIo>(testPath_);
    zipFileReader->closable_ = false;
    extractor->zipFile_.zipFileReader_ = zipFileReader;
    extractor->SetAutoCloseFd(true);
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(testPath_, zipEntry);

    ZipPos offset = 9999999;
    uint64_t length = 9999999;
    bool result = extractor->zipFile_.GetDataOffsetRelative(zipEntry, offset, length);

    EXPECT_FALSE(result);
}

/*
 * Feature: ExtractResourceManager
 * Function: GetDataOffsetRelative
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create ExtractResourceManager, call GetDataOffsetRelative function.
 */
HWTEST_F(ExtractorTest, GetDataOffsetRelative_002, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->initial_ = true;

    auto zipFileReader = std::make_shared<ZipFileReaderIo>(testPath_);
    zipFileReader->closable_ = false;
    extractor->zipFile_.zipFileReader_ = zipFileReader;
    extractor->SetAutoCloseFd(true);
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(testPath_, zipEntry);

    ZipPos offset = 0;
    uint64_t length = 0;
    bool result = extractor->zipFile_.GetDataOffsetRelative(zipEntry, offset, length);

    EXPECT_FALSE(result);
}

/*
 * Feature: ExtractResourceManager
 * Function: CreateZipFileReader
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Create ExtractResourceManager, call CreateZipFileReader
 */
HWTEST_F(ExtractorTest, CreateZipFileReader_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->initial_ = true;

    auto zipFileReader = std::make_shared<ZipFileReaderIo>(testPath_);
    zipFileReader->closable_ = false;
    auto result = zipFileReader->CreateZipFileReader(testPath_);
    extractor->zipFile_.zipFileReader_ = zipFileReader;
    extractor->SetAutoCloseFd(true);

    EXPECT_EQ(zipFileReader->file_, nullptr);
}

/*
 * Feature: ZipFile
 * Function: IsEntryDataConsistent
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test IsEntryDataConsistent with entry not in entriesMap
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    auto result = extractor->zipFile_.IsEntryDataConsistent("not_exist_entry");
    EXPECT_EQ(result, ConsistencyResult::READ_ERROR);
}

/*
 * Feature: ZipFile
 * Function: IsEntryDataConsistent
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test IsEntryDataConsistent with zipFileReader nullptr
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_002, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    extractor->zipFile_.zipFileReader_ = nullptr;
    auto result = extractor->zipFile_.IsEntryDataConsistent(MAIN_ABILITY_FILENAME);
    EXPECT_EQ(result, ConsistencyResult::READ_ERROR);
}

/*
 * Feature: ZipFile
 * Function: IsEntryDataConsistent
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test IsEntryDataConsistent with real entry and offset set to 0
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_003, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    std::string fileName = fileList.front();
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(fileName, zipEntry);
    zipEntry.localHeaderOffset = 0;
    extractor->zipFile_.entriesMap_[fileName] = zipEntry;
    auto result = extractor->zipFile_.IsEntryDataConsistent(fileName);
    if (zipEntry.localHeaderOffset == 0) {
        EXPECT_EQ(result, ConsistencyResult::CONSISTENT);
    } else {
        EXPECT_EQ(result, ConsistencyResult::OFFSET_MISMATCH);
    }
}

/*
 * Feature: ZipFile
 * Function: IsEntryDataConsistent
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test IsEntryDataConsistent with fake entry name using real offset
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_004, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    std::string realFileName = fileList.front();
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(realFileName, zipEntry);
    std::string fakeFileName = "fake_entry_name.abc";
    ZipEntry fakeZipEntry;
    fakeZipEntry.localHeaderOffset = zipEntry.localHeaderOffset;
    fakeZipEntry.fileName = fakeFileName;
    extractor->zipFile_.entriesMap_.emplace(fakeFileName, fakeZipEntry);
    auto result = extractor->zipFile_.IsEntryDataConsistent(fakeFileName);
    EXPECT_EQ(result, ConsistencyResult::CONSISTENT);
}

/*
 * Feature: ZipFile
 * Function: IsEntryDataConsistent
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test IsEntryDataConsistent with real entry but modified offset
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_005, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    std::string fileName = fileList.front();
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(fileName, zipEntry);
    uint32_t originalOffset = zipEntry.localHeaderOffset;
    zipEntry.localHeaderOffset = originalOffset + 100;
    extractor->zipFile_.entriesMap_[fileName] = zipEntry;
    auto result = extractor->zipFile_.IsEntryDataConsistent(fileName);
    EXPECT_EQ(result, ConsistencyResult::OFFSET_MISMATCH);
}

/*
 * Feature: ZipFile
 * Function: IsEntryDataConsistent
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test IsEntryDataConsistent with real entry and correct offset
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_006, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    std::string fileName = fileList.front();
    auto result = extractor->zipFile_.IsEntryDataConsistent(fileName);
    EXPECT_EQ(result, ConsistencyResult::CONSISTENT);
}

/*
 * Feature: ZipFile
 * Function: ReadLocalHeaderName
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test ReadLocalHeaderName with fileStartPos overflow
 */
HWTEST_F(ExtractorTest, ReadLocalHeaderName_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    extractor->zipFile_.fileStartPos_ = UINT64_MAX;
    LocalHeader header;
    std::string name;
    bool result = extractor->zipFile_.ReadLocalHeaderName(1, header, name);
    EXPECT_FALSE(result);
}

/*
 * Feature: ZipFile
 * Function: ReadLocalHeaderName
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test ReadLocalHeaderName with zipFileReader nullptr
 */
HWTEST_F(ExtractorTest, ReadLocalHeaderName_002, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    extractor->zipFile_.zipFileReader_ = nullptr;
    LocalHeader header;
    std::string name;
    bool result = extractor->zipFile_.ReadLocalHeaderName(0, header, name);
    EXPECT_FALSE(result);
}

/*
 * Feature: ZipFile
 * Function: ReadLocalHeaderName
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test ReadLocalHeaderName with valid entry
 */
HWTEST_F(ExtractorTest, ReadLocalHeaderName_005, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    LocalHeader header;
    std::string name;
    bool result = extractor->zipFile_.ReadLocalHeaderName(0, header, name);
    EXPECT_TRUE(result);
}

/*
 * Feature: Extractor
 * Function: GetSafeData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test GetSafeData with non-abc file extension
 */
HWTEST_F(ExtractorTest, GetSafeData_001, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    auto result = extractor->GetSafeData(MODULE_JSON_PATH);
    EXPECT_EQ(result, nullptr);
}

/*
 * Feature: Extractor
 * Function: GetSafeData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test GetSafeData with abc file but entry not in map
 */
HWTEST_F(ExtractorTest, GetSafeData_002, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    auto result = extractor->GetSafeData("not_exist.abc");
    EXPECT_EQ(result, nullptr);
}

/*
 * Feature: Extractor
 * Function: GetSafeData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test GetSafeData with abc file but zipFileReader nullptr
 */
HWTEST_F(ExtractorTest, GetSafeData_003, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    extractor->zipFile_.zipFileReader_ = nullptr;
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    auto result = extractor->GetSafeData(fileList.front());
    EXPECT_EQ(result, nullptr);
}

/*
 * Feature: Extractor
 * Function: GetSafeData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test GetSafeData with abc file and offset mismatch
 */
HWTEST_F(ExtractorTest, GetSafeData_004, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    std::string fileName = fileList.front();
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(fileName, zipEntry);
    zipEntry.localHeaderOffset += 100;
    extractor->zipFile_.entriesMap_[fileName] = zipEntry;
    auto result = extractor->GetSafeData(fileName);
    EXPECT_EQ(result, nullptr);
}

/*
 * Feature: Extractor
 * Function: GetSafeData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test GetSafeData with abc file and consistent result
 */
HWTEST_F(ExtractorTest, GetSafeData_005, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    auto result = extractor->GetSafeData(fileList.front());
    EXPECT_NE(result, nullptr);
}

/*
 * Feature: Extractor
 * Function: GetSafeData
 * SubFunction: NA
 * EnvConditions: NA
 * CaseDescription: Test GetSafeData with fake entry name using real offset
 */
HWTEST_F(ExtractorTest, GetSafeData_006, TestSize.Level1)
{
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    extractor->Init();
    std::vector<std::string> fileList;
    extractor->GetSpecifiedTypeFiles(fileList, ".abc");
    if (fileList.empty()) {
        return;
    }
    std::string realFileName = fileList.front();
    ZipEntry zipEntry;
    extractor->zipFile_.GetEntry(realFileName, zipEntry);
    std::string fakeFileName = "fake_entry_name.abc";
    ZipEntry fakeZipEntry;
    fakeZipEntry.localHeaderOffset = zipEntry.localHeaderOffset;
    fakeZipEntry.fileName = fakeFileName;
    extractor->zipFile_.entriesMap_.emplace(fakeFileName, fakeZipEntry);
    auto result = extractor->GetSafeData(fakeFileName);
    EXPECT_EQ(result, nullptr);
}
HWTEST_F(ExtractorTest, EntrySize4GB_IsEntrySizeValid_001, TestSize.Level1)
{
    ZipFile zipFile("");
    ZipEntry entry;
    entry.uncompressedSize = TEST_DIR_SIZE_4G;
    EXPECT_FALSE(zipFile.IsEntrySizeValid(entry));
    entry.uncompressedSize = TEST_DIR_SIZE_4G - 1;
    EXPECT_TRUE(zipFile.IsEntrySizeValid(entry));
    entry.uncompressedSize = 1;
    EXPECT_TRUE(zipFile.IsEntrySizeValid(entry));
}

HWTEST_F(ExtractorTest, EntrySize4GB_ExtractToBuf_Rejected_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Sizes("big4gb.bin", 'x', TEST_DIR_SIZE_4G);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    ZipEntry entry;
    ASSERT_TRUE(zipFile.GetEntry("big4gb.bin", entry));
    EXPECT_EQ(entry.uncompressedSize, TEST_DIR_SIZE_4G);
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractToBufByName("big4gb.bin", dataPtr, len));
}

HWTEST_F(ExtractorTest, EntrySize4GB_Metadata_Pass_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Sizes("meta4gb.bin", 'x', TEST_DIR_SIZE_4G - 1);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    ZipEntry entry;
    EXPECT_TRUE(zipFile.GetEntry("meta4gb.bin", entry));
    EXPECT_EQ(entry.uncompressedSize, TEST_DIR_SIZE_4G - 1);
}
HWTEST_F(ExtractorTest, EntrySizeOver4GB_8GB_Rejected_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Sizes("over4gb.bin", 'x', 0x200000000ULL);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    ZipEntry entry;
    ASSERT_TRUE(zipFile.GetEntry("over4gb.bin", entry));
    EXPECT_EQ(entry.uncompressedSize, 0x200000000ULL);
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractToBufByName("over4gb.bin", dataPtr, len));
}

HWTEST_F(ExtractorTest, EntrySizeOver4GB_HugeDeclared_Rejected_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Sizes("huge.bin", 'x', 0xFFFFFFFFFFFFFF00ULL);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    ZipEntry entry;
    ASSERT_TRUE(zipFile.GetEntry("huge.bin", entry));
    EXPECT_EQ(entry.uncompressedSize, 0xFFFFFFFFFFFFFF00ULL);
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractToBufByName("huge.bin", dataPtr, len));
}
}  // namespace AbilityBase
}  // namespace OHOS
