/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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
#include <zlib.h>
#define private public
#define protected public
#include "zip_file.h"
#include "zip_file_reader_io.h"
#include "extractor_test_helper.h"
#include "extractor.h"
#undef private
#undef protected

using namespace testing;
using namespace testing::ext;

namespace OHOS {
namespace AbilityBase {

using namespace TestHelper;

namespace {
void InitZipWithData(ZipFile &zipFile, std::shared_ptr<MemoryZipFileReader> reader, std::vector<uint8_t> data)
{
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();
    zipFile.fileStartPos_ = 0;
}
}  // namespace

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
        return;
    }
    std::ifstream ifs2(TEST_HAP_SEETINGS_PATH.c_str());
    if (ifs2.good()) {
        testPath_ = TEST_HAP_SEETINGS_PATH;
        return;
    }
    static const std::string fallback = BuildFallbackHap();
    testPath_ = fallback.empty() ? TEST_HAP_SEETINGS_PATH : fallback;
}

void ExtractorTest::TearDown()
{}

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_SingleZip64Size_001, TestSize.Level1)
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

        uint64_t compressedSize = header.compressedSize;
        uint64_t uncompressedSize = header.uncompressedSize;
        EXPECT_TRUE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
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

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_NonZip64Extra_001, TestSize.Level1)
{
    // A local extra field that holds no zip64 entry (here a UT field 0x5455) must not fail the
    // entry: sizes come from the 32-bit header fields, the zip64 reader must leave them untouched.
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

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_TRUE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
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
    // A fake name carrying a real offset can only be reported as consistent when that offset is
    // the very beginning of the file; otherwise the traversal never matches the name.
    if (zipEntry.localHeaderOffset == 0) {
        EXPECT_EQ(result, ConsistencyResult::CONSISTENT);
    } else {
        EXPECT_NE(result, ConsistencyResult::CONSISTENT);
    }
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
/*
 * Coverage: local extra field handling (tail padding / truncated field / sentinel without extra).
 */
HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_ExtraTailPadding_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.uncompressedSize = 10;
    header.compressedSize = 20;
    header.extraSize = 3;
    std::vector<uint8_t> data(sizeof(LocalHeader) + header.extraSize, 0);
    std::copy(reinterpret_cast<const uint8_t *>(&header),
        reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_TRUE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
    EXPECT_EQ(compressedSize, 20U);
    EXPECT_EQ(uncompressedSize, 10U);
}

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_ExtraTruncated_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.uncompressedSize = 10;
    header.compressedSize = 20;
    header.extraSize = 5;
    std::vector<uint8_t> data(sizeof(LocalHeader) + header.extraSize, 0);
    std::copy(reinterpret_cast<const uint8_t *>(&header),
        reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
    size_t extraOffset = sizeof(LocalHeader);
    WriteUint16(data, extraOffset, TEST_ZIP64_EXTRA_ID);
    WriteUint16(data, extraOffset + 2, 8);  // field claims 8 bytes but only 1 remains
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_TRUE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
}

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_SentinelNoExtra_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.uncompressedSize = UINT32_MAX;
    header.compressedSize = 20;
    header.extraSize = 0;
    std::vector<uint8_t> data(sizeof(LocalHeader), 0);
    std::copy(reinterpret_cast<const uint8_t *>(&header),
        reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_FALSE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
}

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_SentinelWithoutZip64Field_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.uncompressedSize = 10;
    header.compressedSize = UINT32_MAX;
    header.extraSize = 5;
    std::vector<uint8_t> data(sizeof(LocalHeader) + header.extraSize, 0);
    std::copy(reinterpret_cast<const uint8_t *>(&header),
        reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
    size_t extraOffset = sizeof(LocalHeader);
    WriteUint16(data, extraOffset, TEST_UT_EXTRA_ID);
    WriteUint16(data, extraOffset + 2, 1);
    data[extraOffset + 4] = 3;
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_FALSE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
}

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_Zip64FieldTooShort_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.uncompressedSize = UINT32_MAX;
    header.compressedSize = UINT32_MAX;
    header.extraSize = 12;  // zip64 field with an 8-byte payload only
    std::vector<uint8_t> data(sizeof(LocalHeader) + header.extraSize, 0);
    std::copy(reinterpret_cast<const uint8_t *>(&header),
        reinterpret_cast<const uint8_t *>(&header) + sizeof(LocalHeader), data.begin());
    size_t extraOffset = sizeof(LocalHeader);
    WriteUint16(data, extraOffset, TEST_ZIP64_EXTRA_ID);
    WriteUint16(data, extraOffset + 2, 8);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_FALSE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
}

HWTEST_F(ExtractorTest, ReadLocalZip64Sizes_HeaderOutOfRange_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.uncompressedSize = 10;
    header.compressedSize = 10;
    header.extraSize = 500;  // extra field beyond the end of the buffer
    std::vector<uint8_t> data(sizeof(LocalHeader), 0);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    uint64_t compressedSize = header.compressedSize;
    uint64_t uncompressedSize = header.uncompressedSize;
    EXPECT_FALSE(zipFile.ReadLocalZip64Sizes(0, header, compressedSize, uncompressedSize));
}

/*
 * Coverage: end of central directory and zip64 end record error branches.
 */
HWTEST_F(ExtractorTest, ParseEndDirectory_CommentLen_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto data = builder.Finish();
    ASSERT_GT(data.size(), sizeof(EndDir));
    WriteUint16(data, data.size() - sizeof(EndDir) + 20, 1);  // commentLen != 0
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, ParseEndDirectory_FileTooSmall_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::vector<uint8_t>(10, 0));
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, ParseEndDirectory_ReadEocdFail_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    zipFile.fileLength_ += 64;  // EOCD position no longer addressable
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, Zip64EndDirectory_BadLocatorSignature_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.forceZip64 = true;
    auto data = builder.Finish();
    size_t locatorPos = data.size() - sizeof(EndDir) - sizeof(Zip64EndLocator);
    WriteUint32(data, locatorPos, 0);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, Zip64EndDirectory_BadLocatorField_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.forceZip64 = true;
    auto data = builder.Finish();
    size_t locatorPos = data.size() - sizeof(EndDir) - sizeof(Zip64EndLocator);
    WriteUint64(data, locatorPos + 8, static_cast<uint64_t>(locatorPos) + 16);  // endDirOffset > locatorPos
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

HWTEST_F(ExtractorTest, Zip64EndDirectory_BadRecordSize_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.forceZip64 = true;
    auto data = builder.Finish();
    size_t locatorPos = data.size() - sizeof(EndDir) - sizeof(Zip64EndLocator);
    size_t recordPos = locatorPos - sizeof(Zip64EndDir);
    WriteUint64(data, recordPos + 4, 45);  // recordSize inconsistent with the locator
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    EXPECT_FALSE(zipFile.ParseEndDirectory());
}

/*
 * Coverage: central directory entry parse failures.
 */
HWTEST_F(ExtractorTest, ParseAllEntries_BadCentralSignature_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    auto data = builder.Finish();
    uint32_t cdOffset = ReadUint32(data, data.size() - sizeof(EndDir) + 16);
    WriteUint32(data, cdOffset, 0);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, ParseAllEntries_EntryDataExceeds_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto data = builder.Finish();
    uint32_t cdOffset = ReadUint32(data, data.size() - sizeof(EndDir) + 16);
    WriteUint16(data, cdOffset + 30, 0xFFFF);  // commentSize larger than the remaining bytes
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, ParseAllEntries_CountOverstated_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    builder.declaredEntries = 3;  // more entries than the directory can hold
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, ParseAllEntries_NameTooLong_001, TestSize.Level1)
{
    const std::string longName(4200, 'n');
    ZipBuilder builder;
    builder.AddEntry(longName, 'x');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_TRUE(zipFile.ParseAllEntries());
    ASSERT_EQ(zipFile.entriesMap_.size(), 1U);
    EXPECT_EQ(zipFile.entriesMap_.begin()->first.size(), 4095U);
}

/*
 * Coverage: zip64 extra field validation in the central directory.
 */
HWTEST_F(ExtractorTest, ParseCentralExtra_MissingZip64_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Sizes("a.bin", 'a', 0x100);
    builder.centralExtraNonZip64 = true;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, ParseCentralExtra_TooShort_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntryWithZip64Sizes("a.bin", 'a', 0x100);
    builder.centralZip64FieldLength = 8;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_FALSE(zipFile.ParseAllEntries());
}

HWTEST_F(ExtractorTest, ParseCentralExtra_DiskSentinel_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.centralDiskSentinel = true;
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    EXPECT_TRUE(zipFile.ParseAllEntries());
    EXPECT_EQ(zipFile.entriesMap_.count("a.txt"), 1U);
}

/*
 * Coverage: data descriptor validation.
 */
HWTEST_F(ExtractorTest, CheckDataDesc_PlainDescriptor_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");

    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.flags = TEST_FLAG_DATA_DESC;
    header.compressedSize = 1;
    header.uncompressedSize = 1;
    header.nameSize = static_cast<uint16_t>(name.size());

    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.push_back('x');
    DataDesc desc;
    desc.signature = TEST_DATA_DESC_SIGNATURE;
    desc.compressedSize = 1;
    desc.uncompressedSize = 1;
    AppendStruct(data, desc);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.compressedSize = 1;
    entry.uncompressedSize = 1;
    entry.fileName = name;
    EXPECT_TRUE(zipFile.CheckDataDesc(entry, header));
}

HWTEST_F(ExtractorTest, CheckDataDesc_PlainDescriptorBadSignature_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");

    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.flags = TEST_FLAG_DATA_DESC;
    header.compressedSize = 1;
    header.uncompressedSize = 1;
    header.nameSize = static_cast<uint16_t>(name.size());

    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.push_back('x');
    DataDesc desc;
    desc.signature = 0;
    AppendStruct(data, desc);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.compressedSize = 1;
    entry.uncompressedSize = 1;
    entry.fileName = name;
    EXPECT_FALSE(zipFile.CheckDataDesc(entry, header));
}

HWTEST_F(ExtractorTest, CheckDataDesc_PlainExtraNoDescriptor_001, TestSize.Level1)
{
    // Regression for 30c68e0e: a local extra that only carries alignment padding (no 0x0001 record)
    // must not fail coherency checking; the sizes come from the 32-bit local header fields.
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");

    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.crc = 0x12345678U;
    header.compressedSize = 100;
    header.uncompressedSize = 200;
    header.nameSize = static_cast<uint16_t>(name.size());
    header.extraSize = 3;

    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.insert(data.end(), 3, 0);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.crc = header.crc;
    entry.compressedSize = header.compressedSize;
    entry.uncompressedSize = header.uncompressedSize;
    entry.fileName = name;
    EXPECT_TRUE(zipFile.CheckDataDesc(entry, header));
}

HWTEST_F(ExtractorTest, CheckDataDesc_DescriptorOutOfRange_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");

    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.flags = TEST_FLAG_DATA_DESC;
    header.compressedSize = 10000;
    header.uncompressedSize = 10000;
    header.nameSize = static_cast<uint16_t>(name.size());

    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.push_back('x');
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.compressedSize = 10000;
    entry.uncompressedSize = 10000;
    entry.fileName = name;
    EXPECT_FALSE(zipFile.CheckDataDesc(entry, header));
}

HWTEST_F(ExtractorTest, CheckDataDesc_SizeCorrupted_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");

    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.compressedSize = 1;
    header.uncompressedSize = 1;
    header.nameSize = static_cast<uint16_t>(name.size());

    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.push_back('x');
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.crc = 0x1234;
    entry.compressedSize = 1;
    entry.uncompressedSize = 1;
    entry.fileName = name;
    EXPECT_FALSE(zipFile.CheckDataDesc(entry, header));
}

HWTEST_F(ExtractorTest, CheckDataDesc_LocalSizesFail_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");

    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.compressedSize = UINT32_MAX;  // sentinel without any extra field
    header.uncompressedSize = UINT32_MAX;
    header.nameSize = static_cast<uint16_t>(name.size());

    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.push_back('x');
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.compressedSize = 1;
    entry.uncompressedSize = 1;
    entry.fileName = name;
    EXPECT_FALSE(zipFile.CheckDataDesc(entry, header));
}

/*
 * Coverage: local header coherency failures.
 */
HWTEST_F(ExtractorTest, CheckCoherency_UnsupportedMethod_001, TestSize.Level1)
{
    ZipFile zipFile("");
    ZipEntry entry;
    entry.compressionMethod = 99;
    entry.fileName = "a.txt";
    uint16_t extraSize = 0;
    EXPECT_FALSE(zipFile.CheckCoherencyLocalHeader(entry, extraSize));
}

HWTEST_F(ExtractorTest, CheckCoherency_HeaderOutOfRange_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    reader->SetData(std::vector<uint8_t>(40, 0));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.fileName = "a.txt";
    entry.localHeaderOffset = 100;
    uint16_t extraSize = 0;
    EXPECT_FALSE(zipFile.CheckCoherencyLocalHeader(entry, extraSize));
}

HWTEST_F(ExtractorTest, CheckCoherency_BadLocalSignature_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.compressionMethod = 0;
    header.nameSize = static_cast<uint16_t>(name.size());
    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.fileName = name;
    uint16_t extraSize = 0;
    EXPECT_FALSE(zipFile.CheckCoherencyLocalHeader(entry, extraSize));
}

HWTEST_F(ExtractorTest, CheckCoherency_NameMismatch_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.compressionMethod = 0;
    header.nameSize = static_cast<uint16_t>(name.size());
    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.fileName = "b.txt";
    uint16_t extraSize = 0;
    EXPECT_FALSE(zipFile.CheckCoherencyLocalHeader(entry, extraSize));
}

HWTEST_F(ExtractorTest, GetDataOffsetRelative_OutOfRange_001, TestSize.Level1)
{
    const std::string name = "a.txt";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.compressionMethod = 0;
    header.compressedSize = 10000;    // coherent with the entry, but beyond the file end
    header.uncompressedSize = 10000;
    header.nameSize = static_cast<uint16_t>(name.size());
    std::vector<uint8_t> data;
    AppendStruct(data, header);
    data.insert(data.end(), name.begin(), name.end());
    data.push_back('x');
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    ZipEntry entry;
    entry.compressedSize = 10000;
    entry.uncompressedSize = 10000;
    entry.fileName = name;
    ZipPos offset = 0;
    uint64_t length = 0;
    EXPECT_FALSE(zipFile.GetDataOffsetRelative(entry, offset, length));
}

/*
 * Coverage: entry extraction paths.
 */
HWTEST_F(ExtractorTest, ExtractFileFromMMap_NotFound_001, TestSize.Level1)
{
    ZipFile zipFile("");
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractFileFromMMap("not_exist.bin", nullptr, dataPtr, len));
}

HWTEST_F(ExtractorTest, ExtractFileFromMMap_NotCompressed_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractFileFromMMap("a.txt", nullptr, dataPtr, len));
}

HWTEST_F(ExtractorTest, ExtractFileFromMMap_Deflated_001, TestSize.Level1)
{
    const std::string content = "hello zip64 deflate payload";
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, BuildDeflatedZip("hello.txt", content));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    ZipEntry entry;
    ASSERT_TRUE(zipFile.GetEntry("hello.txt", entry));
    size_t dataOffset = sizeof(LocalHeader) + entry.fileName.size();
    void *mmapDataPtr = const_cast<uint8_t *>(reader->GetRawData() + dataOffset);

    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    ASSERT_TRUE(zipFile.ExtractFileFromMMap("hello.txt", mmapDataPtr, dataPtr, len));
    ASSERT_EQ(len, content.size());
    EXPECT_EQ(std::string(reinterpret_cast<char *>(dataPtr.get()), len), content);
}

HWTEST_F(ExtractorTest, ExtractFileFromMMap_CoherencyFail_001, TestSize.Level1)
{
    auto data = BuildDeflatedZip("hello.txt", "abc");
    WriteUint32(data, 0, 0);  // corrupt the local header signature
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractFileFromMMap("hello.txt", nullptr, dataPtr, len));
}

HWTEST_F(ExtractorTest, ExtractToBufByName_NotFound_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractToBufByName("missing.bin", dataPtr, len));
    EXPECT_FALSE(zipFile.ExtractToBufByName("missing.map", dataPtr, len));
}

HWTEST_F(ExtractorTest, CreateFileMapper_NormalMem_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());

    auto mapper = zipFile.CreateFileMapper("a.txt", FileMapperType::NORMAL_MEM);
    ASSERT_NE(mapper, nullptr);
    EXPECT_EQ(mapper->GetFileName(), "a.txt");
    EXPECT_EQ(mapper->GetDataLen(), 1U);
    EXPECT_EQ(mapper->GetOffset(), sizeof(LocalHeader) + std::string("a.txt").size());
    EXPECT_FALSE(mapper->IsCompressed());
    ASSERT_NE(mapper->GetDataPtr(), nullptr);
    EXPECT_EQ(mapper->GetDataPtr()[0], 'a');
}

HWTEST_F(ExtractorTest, CreateFileMapper_SafeAbcCompressed_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, BuildDeflatedZip("hello.abc", "abc"));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());

    // the memory reader has no file descriptor, so the mmap based creation is expected to fail
    auto mapper = zipFile.CreateFileMapper("hello.abc", FileMapperType::SAFE_ABC);
    EXPECT_EQ(mapper, nullptr);
}

HWTEST_F(ExtractorTest, ExtractFileFromMMap_SizeExceeded_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    zipFile.entriesMap_["a.txt"].uncompressedSize = TEST_DIR_SIZE_4G;
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(zipFile.ExtractFileFromMMap("a.txt", nullptr, dataPtr, len));
}

HWTEST_F(ExtractorTest, CreateFileMapper_SizeExceeded_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, builder.Finish());
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    zipFile.entriesMap_["a.txt"].uncompressedSize = TEST_DIR_SIZE_4G;
    auto mapper = zipFile.CreateFileMapper("a.txt", FileMapperType::NORMAL_MEM);
    EXPECT_EQ(mapper, nullptr);
}

/*
 * Coverage: entry data consistency traversal.
 */
HWTEST_F(ExtractorTest, IsEntryDataConsistent_DataDescFlag_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    auto data = builder.Finish();
    WriteUint16(data, 6, TEST_FLAG_DATA_DESC);  // flags of the first local header
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    EXPECT_EQ(zipFile.IsEntryDataConsistent("b.txt"), ConsistencyResult::DATA_DESCRIPTOR_SET);
}

HWTEST_F(ExtractorTest, IsEntryDataConsistent_ReadError_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    auto data = builder.Finish();
    WriteUint32(data, 0, 0);  // corrupt the first local header signature
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    EXPECT_EQ(zipFile.IsEntryDataConsistent("b.txt"), ConsistencyResult::READ_ERROR);
}

HWTEST_F(ExtractorTest, IsEntryDataConsistent_LocalSizesFail_001, TestSize.Level1)
{
    ZipBuilder builder;
    builder.AddEntry("a.txt", 'a');
    builder.AddEntry("b.txt", 'b');
    auto data = builder.Finish();
    // first local header claims sentinel sizes but carries no zip64 extra
    WriteUint32(data, 18, UINT32_MAX);
    WriteUint32(data, 22, UINT32_MAX);
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    InitZipWithData(zipFile, reader, std::move(data));
    ASSERT_TRUE(zipFile.ParseEndDirectory());
    ASSERT_TRUE(zipFile.ParseAllEntries());
    EXPECT_EQ(zipFile.IsEntryDataConsistent("b.txt"), ConsistencyResult::READ_ERROR);
}

HWTEST_F(ExtractorTest, ReadLocalHeaderName_NameTooLong_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.nameSize = 5000;
    std::vector<uint8_t> data;
    AppendStruct(data, header);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    LocalHeader result{};
    std::string name;
    EXPECT_FALSE(zipFile.ReadLocalHeaderName(0, result, name));
}

HWTEST_F(ExtractorTest, ReadLocalHeaderName_ReadNameFail_001, TestSize.Level1)
{
    auto reader = std::make_shared<MemoryZipFileReader>();
    ZipFile zipFile("");
    LocalHeader header{};
    header.signature = TEST_LOCAL_HEADER_SIGNATURE;
    header.nameSize = 200;  // the name itself is not present in the buffer
    std::vector<uint8_t> data;
    AppendStruct(data, header);
    reader->SetData(std::move(data));
    zipFile.zipFileReader_ = reader;
    zipFile.fileLength_ = reader->GetFileLen();

    LocalHeader result{};
    std::string name;
    EXPECT_FALSE(zipFile.ReadLocalHeaderName(0, result, name));
}

/*
 * Coverage: extractor entry points (file info / unzip failure / mapper offset).
 */
HWTEST_F(ExtractorTest, GetFileInfo_001, TestSize.Level1)
{
    if (!HasTestHap(testPath_)) {
        GTEST_SKIP() << "no hap on this machine: " << testPath_;
    }
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    ASSERT_TRUE(extractor->Init());
    FileInfo info;
    ASSERT_TRUE(extractor->GetFileInfo(MODULE_JSON_PATH, info));
    EXPECT_EQ(info.fileName, MODULE_JSON_PATH);
    EXPECT_GT(info.offset, 0U);
    EXPECT_GT(info.length, 0U);
    EXPECT_FALSE(extractor->GetFileInfo(ERROR_PATH, info));
}

HWTEST_F(ExtractorTest, GetFileInfo_OffsetCorrupted_001, TestSize.Level1)
{
    if (!HasTestHap(testPath_)) {
        GTEST_SKIP() << "no hap on this machine: " << testPath_;
    }
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    ASSERT_TRUE(extractor->Init());
    auto iter = extractor->zipFile_.entriesMap_.find(MODULE_JSON_PATH);
    ASSERT_NE(iter, extractor->zipFile_.entriesMap_.end());
    iter->second.localHeaderOffset += 3;  // local header no longer starts here
    FileInfo info;
    EXPECT_FALSE(extractor->GetFileInfo(MODULE_JSON_PATH, info));
}

HWTEST_F(ExtractorTest, UnzipData_EntryRemoved_001, TestSize.Level1)
{
    if (!HasTestHap(testPath_)) {
        GTEST_SKIP() << "no hap on this machine: " << testPath_;
    }
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    ASSERT_TRUE(extractor->Init());
    auto mapper = extractor->GetData(MODULE_JSON_PATH);
    ASSERT_NE(mapper, nullptr);
    extractor->zipFile_.entriesMap_.erase(MODULE_JSON_PATH);  // force ExtractFileFromMMap to fail
    std::unique_ptr<uint8_t[]> dataPtr;
    size_t len = 0;
    EXPECT_FALSE(extractor->UnzipData(std::move(mapper), dataPtr, len));
}

HWTEST_F(ExtractorTest, GetData_OffsetExposed_001, TestSize.Level1)
{
    if (!HasTestHap(testPath_)) {
        GTEST_SKIP() << "no hap on this machine: " << testPath_;
    }
    std::shared_ptr<Extractor> extractor = std::make_shared<Extractor>(testPath_);
    ASSERT_TRUE(extractor->Init());
    auto mapper = extractor->GetData(MODULE_JSON_PATH);
    ASSERT_NE(mapper, nullptr);
    EXPECT_GT(mapper->GetOffset(), 0U);
    EXPECT_EQ(mapper->GetFileName(), MODULE_JSON_PATH);
}

}  // namespace AbilityBase
}  // namespace OHOS
