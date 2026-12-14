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

#include "zip_file.h"

#include <ostream>
#include <cstdint>
#include "ability_base_log_wrapper.h"
#include "constants.h"
#include "file_mapper.h"
#include "file_path_utils.h"
#include "hitrace_meter.h"
#include "securec.h"
#include "zip_file_reader.h"
#include "zlib.h"

namespace OHOS {
namespace AbilityBase {
namespace {
constexpr size_t MAX_SIZE_OF_CENTRAL_DIR = sizeof(CentralDirEntry) * 1000 * 10000; // sizeof(CentralDirEntry) = 46
constexpr uint32_t MAX_ENTRY_COUNT = 655350;  // spec limit of entries in one package
constexpr uint32_t MAX_FILE_NAME = 4096;
constexpr uint32_t UNZIP_BUFFER_SIZE = 1024;
constexpr uint32_t UNZIP_BUF_IN_LEN = 160 * UNZIP_BUFFER_SIZE;   // in  buffer length: 160KB
constexpr uint32_t UNZIP_BUF_OUT_LEN = 320 * UNZIP_BUFFER_SIZE;  // out buffer length: 320KB
constexpr uint64_t MAX_SINGLE_FILE_SIZE = 4uLL << 30;  // spec limit: single entry uncompressed size < 4GB
constexpr uint64_t MAX_EXTRACT_BUFFER_SIZE = 4uLL << 30;  // extract buffer limit, aligned with spec
constexpr uint32_t LOCAL_HEADER_SIGNATURE = 0x04034b50;
constexpr uint32_t CENTRAL_SIGNATURE = 0x02014b50;
constexpr uint32_t EOCD_SIGNATURE = 0x06054b50;
constexpr uint32_t DATA_DESC_SIGNATURE = 0x08074b50;
constexpr uint32_t FLAG_DATA_DESC = 0x8;
constexpr uint8_t INFLATE_ERROR_TIMES = 5;
constexpr uint8_t MAP_FILE_SUFFIX = 4;
constexpr char FILE_SEPARATOR_CHAR = '/';
constexpr const char* WRONG_FILE_SEPARATOR = "//";
constexpr uint32_t CACHE_CASE_THRESHOLD = 10000;
constexpr uint32_t ZIP64_EOCD_SIGNATURE = 0x06064b50;
constexpr uint32_t ZIP64_LOCATOR_SIGNATURE = 0x07064b50;
constexpr uint16_t ZIP64_EXTRA_ID = 0x0001;
constexpr size_t BITS_PER_BYTE = 8;
constexpr size_t EXTRA_FIELD_HEADER_SIZE = 4;
constexpr size_t EXTRA_FIELD_ID_SIZE = 2;
constexpr size_t ZIP64_FIELD_SIZE = 8;
constexpr size_t ZIP64_EOCD_FIXED_PART_SIZE = 12;

uint64_t ReadLittleEndian(const uint8_t *data, size_t length)
{
    uint64_t value = 0;
    for (size_t index = 0; index < length; ++index) {
        value |= static_cast<uint64_t>(data[index]) << (index * BITS_PER_BYTE);
    }
    return value;
}

void FindZip64Extra(const uint8_t *data, const size_t length, const uint8_t *&zip64, size_t &zip64Length)
{
    zip64 = nullptr;
    zip64Length = 0;
    size_t remain = length;
    while (remain != 0) {
        if (remain < EXTRA_FIELD_HEADER_SIZE) {
            // Packagers may leave alignment padding without a valid field header at the tail, ignore it.
            ABILITYBASE_LOGW("extra field tail ignored, offset: %{public}zu, remain: %{public}zu",
                length - remain, remain);
            break;
        }
        auto identifier = ReadLittleEndian(data, EXTRA_FIELD_ID_SIZE);
        size_t fieldLength = ReadLittleEndian(data + EXTRA_FIELD_ID_SIZE, EXTRA_FIELD_ID_SIZE);
        data += EXTRA_FIELD_HEADER_SIZE;
        remain -= EXTRA_FIELD_HEADER_SIZE;
        if (fieldLength > remain) {
            ABILITYBASE_LOGW("extra field truncated, id: %{public}llu, fieldLength: %{public}zu, "
                "remain: %{public}zu", static_cast<unsigned long long>(identifier), fieldLength, remain);
            break;
        }
        if (identifier == ZIP64_EXTRA_ID) {
            zip64 = data;
            zip64Length = fieldLength;
            return;
        }
        data += fieldLength;
        remain -= fieldLength;
    }
}

bool ParseCentralExtra(const CentralDirEntry &header, const uint8_t *extra, ZipEntry &entry)
{
    bool hasZip64UncompressedSize = header.uncompressedSize == UINT32_MAX;
    bool hasZip64CompressedSize = header.compressedSize == UINT32_MAX;
    bool hasZip64Offset = header.localHeaderOffset == UINT32_MAX;
    bool hasZip64DiskNum = header.diskNumStart == UINT16_MAX;
    if (!hasZip64UncompressedSize && !hasZip64CompressedSize && !hasZip64Offset && !hasZip64DiskNum) {
        return true;
    }
    const uint8_t *zip64 = nullptr;
    size_t length = 0;
    FindZip64Extra(extra, header.extraSize, zip64, length);
    if (zip64 == nullptr) {
        ABILITYBASE_LOGE("zip64 extra missing, extraSize: %{public}hu, uncompressedSize: %{public}u, "
            "compressedSize: %{public}u, localHeaderOffset: %{public}u", header.extraSize,
            header.uncompressedSize, header.compressedSize, header.localHeaderOffset);
        return false;
    }
    // Each sentinel value adds 8 bytes; a sentinel disk number adds 4.
    size_t requiredExtraBytes = (hasZip64UncompressedSize + hasZip64CompressedSize + hasZip64Offset) *
        sizeof(uint64_t) + (hasZip64DiskNum ? sizeof(uint32_t) : 0);
    if (length < requiredExtraBytes) {
        ABILITYBASE_LOGE("zip64 extra too short, need: %{public}zu, actual: %{public}zu",
            requiredExtraBytes, length);
        return false;
    }
    if (hasZip64UncompressedSize) {
        entry.uncompressedSize = ReadLittleEndian(zip64, ZIP64_FIELD_SIZE);
        zip64 += ZIP64_FIELD_SIZE;
    }
    if (hasZip64CompressedSize) {
        entry.compressedSize = ReadLittleEndian(zip64, ZIP64_FIELD_SIZE);
        zip64 += ZIP64_FIELD_SIZE;
    }
    if (hasZip64Offset) {
        entry.localHeaderOffset = ReadLittleEndian(zip64, ZIP64_FIELD_SIZE);
        zip64 += ZIP64_FIELD_SIZE;
    }
    entry.usesZip64Size = hasZip64UncompressedSize || hasZip64CompressedSize;
    return true;
}

// A sentinel size means the real value lives in the zip64 extra field.
bool HasZip64SizeField(const LocalHeader &header)
{
    return header.uncompressedSize == UINT32_MAX || header.compressedSize == UINT32_MAX;
}

void GetTreeFileList(std::shared_ptr<DirTreeNode> root, const std::string &rootPath,
    std::vector<std::string> &assetList)
{
    if (root == nullptr) {
        return;
    }
    if (!root->isDir && !rootPath.empty()) {
        assetList.push_back(rootPath);
    } else {
        std::string prefix = rootPath;
        if (!prefix.empty()) {
            prefix.push_back(FILE_SEPARATOR_CHAR);
        }
        for (const auto &child : root->children) {
            GetTreeFileList(child.second, prefix + child.first, assetList);
        }
    }
}

void AddEntryToTree(const std::string &fileName, std::shared_ptr<DirTreeNode> root)
{
    if (root == nullptr) {
        return;
    }
    size_t cur = 0;
    auto parent = root;
    do {
        while (cur < fileName.size() && fileName[cur] == FILE_SEPARATOR_CHAR) {
            cur++;
        }
        if (cur >= fileName.size()) {
            break;
        }
        auto next = fileName.find(FILE_SEPARATOR_CHAR, cur);
        auto nodeName = fileName.substr(cur, next - cur);
        auto it = parent->children.find(nodeName);
        if (it != parent->children.end()) {
            parent = it->second;
        } else {
            auto node = std::make_shared<DirTreeNode>();
            node->isDir = next != std::string::npos;
            parent->children.emplace(nodeName, node);
            parent = node;
        }
        cur = next;
    } while (cur != std::string::npos);
}

inline bool IsRootDir(const std::string &dirName)
{
    return dirName.size() == 1 && dirName.back() == FILE_SEPARATOR_CHAR;
}
}  // namespace

ZipEntry::ZipEntry(const CentralDirEntry &centralEntry)
{
    compressionMethod = centralEntry.compressionMethod;
    uncompressedSize = centralEntry.uncompressedSize;
    compressedSize = centralEntry.compressedSize;
    localHeaderOffset = centralEntry.localHeaderOffset;
    crc = centralEntry.crc;
    flags = centralEntry.flags;
    modifiedTime = centralEntry.modifiedTime;
    modifiedDate = centralEntry.modifiedDate;
}

ZipFile::ZipFile(const std::string &pathName) : pathName_(pathName) {}

ZipFile::~ZipFile()
{
    Close();
}

bool ZipFile::CheckEndDir(const EndDir &endDir) const
{
    if ((endDir.numDisk != 0) || (endDir.signature != EOCD_SIGNATURE) || (endDir.startDiskOfCentralDir != 0) ||
        (endDir.totalEntriesInThisDisk != endDir.totalEntries &&
        endDir.totalEntriesInThisDisk != UINT16_MAX && endDir.totalEntries != UINT16_MAX) ||
        (endDir.commentLen != 0)) {
        ABILITYBASE_LOGW("failed:fileLen: %{public}llu, signature: %{public}u, numDisk: %{public}hu, "
            "startDiskOfCentralDir: %{public}hu, totalEntriesInThisDisk: %{public}hu, totalEntries: %{public}hu, "
            "sizeOfCentralDir: %{public}u, offset: %{public}u, commentLen: %{public}hu",
            fileLength_, endDir.signature, endDir.numDisk, endDir.startDiskOfCentralDir, endDir.totalEntriesInThisDisk,
            endDir.totalEntries, endDir.sizeOfCentralDir, endDir.offset, endDir.commentLen);
        return false;
    }
    return true;
}

bool ZipFile::IsEntrySizeValid(const ZipEntry &zipEntry) const
{
    if (zipEntry.uncompressedSize >= MAX_SINGLE_FILE_SIZE) {
        ABILITYBASE_LOGE("entry[%{public}s] uncompressed size %{public}llu exceeds 4GB limit",
            zipEntry.fileName.c_str(), static_cast<unsigned long long>(zipEntry.uncompressedSize));
        return false;
    }
    return true;
}

bool ZipFile::IsRangeValid(uint64_t offset, uint64_t length) const
{
    bool valid = zipFileReader_ != nullptr && offset <= fileLength_ && length <= fileLength_ - offset &&
        fileStartPos_ <= SIZE_MAX && offset <= SIZE_MAX - fileStartPos_ &&
        fileStartPos_ + offset <= zipFileReader_->GetFileLen() &&
        length <= zipFileReader_->GetFileLen() - (fileStartPos_ + offset);
    if (!valid) {
        uint64_t readerLen = (zipFileReader_ == nullptr) ? 0 : zipFileReader_->GetFileLen();
        ABILITYBASE_LOGE("range invalid, offset: %{public}llu, length: %{public}llu, "
            "fileLength: %{public}llu, fileStartPos: %{public}llu, readerLen: %{public}llu",
            static_cast<unsigned long long>(offset), static_cast<unsigned long long>(length),
            static_cast<unsigned long long>(fileLength_), static_cast<unsigned long long>(fileStartPos_),
            static_cast<unsigned long long>(readerLen));
    }
    return valid;
}

bool ZipFile::ReadAt(uint64_t offset, void *buffer, size_t length) const
{
    if (!IsRangeValid(offset, length)) {
        return false;
    }
    if (!zipFileReader_->ReadBuffer(static_cast<uint8_t *>(buffer),
        static_cast<size_t>(fileStartPos_ + offset), length)) {
        ABILITYBASE_LOGE("read buffer failed, offset: %{public}llu, length: %{public}zu",
            static_cast<unsigned long long>(offset), length);
        return false;
    }
    return true;
}

bool ZipFile::CheckZip64Locator(const Zip64EndLocator &locator, uint64_t locatorPos) const
{
    bool valid = locator.startDisk == 0 && locator.diskCount == 1 && locator.endDirOffset <= locatorPos &&
        sizeof(Zip64EndDir) <= locatorPos - locator.endDirOffset;
    if (!valid) {
        ABILITYBASE_LOGE("bad zip64 locator, startDisk: %{public}u, diskCount: %{public}u, "
            "endDirOffset: %{public}llu, locatorPos: %{public}llu", locator.startDisk, locator.diskCount,
            static_cast<unsigned long long>(locator.endDirOffset), static_cast<unsigned long long>(locatorPos));
    }
    return valid;
}

bool ZipFile::CheckZip64EndDir(const Zip64EndDir &zip64, uint64_t endDirOffset, uint64_t locatorPos) const
{
    bool valid = zip64.signature == ZIP64_EOCD_SIGNATURE &&
        zip64.recordSize >= sizeof(zip64) - ZIP64_EOCD_FIXED_PART_SIZE &&
        zip64.recordSize == locatorPos - endDirOffset - ZIP64_EOCD_FIXED_PART_SIZE &&
        zip64.numDisk == 0 &&
        zip64.startDiskOfCentralDir == 0 && zip64.totalEntriesInThisDisk == zip64.totalEntries;
    if (!valid) {
        ABILITYBASE_LOGE("bad zip64 end dir, signature: %{public}u, recordSize: %{public}llu, "
            "expectedSize: %{public}llu, numDisk: %{public}u, entries: %{public}llu/%{public}llu",
            zip64.signature, static_cast<unsigned long long>(zip64.recordSize),
            static_cast<unsigned long long>(locatorPos - endDirOffset - ZIP64_EOCD_FIXED_PART_SIZE),
            zip64.numDisk, static_cast<unsigned long long>(zip64.totalEntriesInThisDisk),
            static_cast<unsigned long long>(zip64.totalEntries));
    }
    return valid;
}

bool ZipFile::MatchLegacyEndDir(const Zip64EndDir &zip64) const
{
    bool valid = (endDir_.totalEntries == UINT16_MAX || endDir_.totalEntries == zip64.totalEntries) &&
        (endDir_.totalEntriesInThisDisk == UINT16_MAX ||
        endDir_.totalEntriesInThisDisk == zip64.totalEntriesInThisDisk) &&
        (endDir_.sizeOfCentralDir == UINT32_MAX || endDir_.sizeOfCentralDir == zip64.sizeOfCentralDir) &&
        (endDir_.offset == UINT32_MAX || endDir_.offset == zip64.offset);
    if (!valid) {
        ABILITYBASE_LOGE("zip64 end dir conflicts with eocd, entries: %{public}u/%{public}llu, "
            "entriesInThisDisk: %{public}u/%{public}llu, sizeOfCentralDir: %{public}u/%{public}llu, "
            "offset: %{public}u/%{public}llu", endDir_.totalEntries,
            static_cast<unsigned long long>(zip64.totalEntries), endDir_.totalEntriesInThisDisk,
            static_cast<unsigned long long>(zip64.totalEntriesInThisDisk), endDir_.sizeOfCentralDir,
            static_cast<unsigned long long>(zip64.sizeOfCentralDir), endDir_.offset,
            static_cast<unsigned long long>(zip64.offset));
    }
    return valid;
}

bool ZipFile::ParseZip64EndDirectory(uint64_t eocdPos, uint64_t &directoryEnd)
{
    bool hasSentinelField = endDir_.totalEntries == UINT16_MAX ||
        endDir_.totalEntriesInThisDisk == UINT16_MAX ||
        endDir_.sizeOfCentralDir == UINT32_MAX || endDir_.offset == UINT32_MAX;
    if (!hasSentinelField) {
        return true;
    }
    Zip64EndLocator locator;
    if (eocdPos < sizeof(locator) || !ReadAt(eocdPos - sizeof(locator), &locator, sizeof(locator)) ||
        locator.signature != ZIP64_LOCATOR_SIGNATURE) {
        ABILITYBASE_LOGE("bad zip64 locator, eocdPos: %{public}llu, signature: %{public}u",
            static_cast<unsigned long long>(eocdPos), locator.signature);
        return false;
    }
    uint64_t locatorPos = eocdPos - sizeof(locator);
    Zip64EndDir zip64;
    if (!CheckZip64Locator(locator, locatorPos) || !ReadAt(locator.endDirOffset, &zip64, sizeof(zip64))) {
        ABILITYBASE_LOGE("bad zip64 locator field, endDirOffset: %{public}llu, locatorPos: %{public}llu",
            static_cast<unsigned long long>(locator.endDirOffset),
            static_cast<unsigned long long>(locatorPos));
        return false;
    }
    if (!CheckZip64EndDir(zip64, locator.endDirOffset, locatorPos)) {
        ABILITYBASE_LOGE("bad zip64 end dir, recordSize: %{public}llu, endDirOffset: %{public}llu",
            static_cast<unsigned long long>(zip64.recordSize),
            static_cast<unsigned long long>(locator.endDirOffset));
        return false;
    }
    if (!MatchLegacyEndDir(zip64)) {
        ABILITYBASE_LOGE("zip64 end dir conflicts with EOCD, entries: %{public}hu/%{public}llu, "
            "dirSize: %{public}u/%{public}llu, dirOffset: %{public}u/%{public}llu",
            endDir_.totalEntries, static_cast<unsigned long long>(zip64.totalEntries),
            endDir_.sizeOfCentralDir, static_cast<unsigned long long>(zip64.sizeOfCentralDir),
            endDir_.offset, static_cast<unsigned long long>(zip64.offset));
        return false;
    }
    centralDirectory_ = {zip64.offset, zip64.sizeOfCentralDir, zip64.totalEntries};
    directoryEnd = locator.endDirOffset;
    return true;
}

bool ZipFile::ParseEndDirectory()
{
    if (fileLength_ <= sizeof(EndDir)) {
        ABILITYBASE_LOGE("file too small for EOCD, fileLength: %{public}llu",
            static_cast<unsigned long long>(fileLength_));
        return false;
    }
    size_t eocdPos = fileLength_ - sizeof(EndDir);
    if (!ReadAt(eocdPos, &endDir_, sizeof(endDir_))) {
        ABILITYBASE_LOGE("read EOCD failed, eocdPos: %{public}llu, fileLength: %{public}llu",
            static_cast<unsigned long long>(eocdPos), static_cast<unsigned long long>(fileLength_));
        return false;
    }
    if (!CheckEndDir(endDir_)) {
        return false;
    }
    centralDirectory_ = {endDir_.offset, endDir_.sizeOfCentralDir, endDir_.totalEntries};
    uint64_t directoryEnd = eocdPos;
    if (!ParseZip64EndDirectory(eocdPos, directoryEnd)) {
        return false;
    }
    // central dir can't overlap end of central dir
    if (centralDirectory_.offset > directoryEnd ||
        centralDirectory_.size > directoryEnd - centralDirectory_.offset ||
        !IsRangeValid(centralDirectory_.offset, centralDirectory_.size)) {
        ABILITYBASE_LOGE("central dir out of range, offset: %{public}llu, size: %{public}llu, "
            "directoryEnd: %{public}llu, fileLength: %{public}llu",
            static_cast<unsigned long long>(centralDirectory_.offset),
            static_cast<unsigned long long>(centralDirectory_.size),
            static_cast<unsigned long long>(directoryEnd),
            static_cast<unsigned long long>(fileLength_));
        return false;
    }
    centralDirPos_ = fileStartPos_ + centralDirectory_.offset;
    return true;
}

bool ZipFile::ParseOneEntry(uint8_t* &entryPtr, const uint8_t* endPtr)
{
    if (entryPtr == nullptr || endPtr == nullptr || entryPtr >= endPtr) {
        ABILITYBASE_LOGE("Invalid entryPtr or endPtr");
        return false;
    }

    if (static_cast<size_t>(endPtr - entryPtr) < sizeof(CentralDirEntry)) {
        ABILITYBASE_LOGE("CentralDirEntry out of bounds");
        return false;
    }

    CentralDirEntry directoryEntry;
    if (memcpy_s(&directoryEntry, sizeof(CentralDirEntry), entryPtr, sizeof(CentralDirEntry)) != EOK) {
        ABILITYBASE_LOGE("Mem copy directory entry failed");
        return false;
    }

    if (directoryEntry.signature != CENTRAL_SIGNATURE) {
        ABILITYBASE_LOGE("check signature failed");
        return false;
    }

    entryPtr += sizeof(CentralDirEntry);
    /* 校验nameSize + extraSize + commentSize 是否超出剩余大小 */
    size_t remainingSize = endPtr - entryPtr;
    if (directoryEntry.nameSize > SIZE_MAX - directoryEntry.extraSize || (directoryEntry.nameSize +
        directoryEntry.extraSize) > SIZE_MAX - directoryEntry.commentSize) {
        ABILITYBASE_LOGE("Entry size fields too large, potential overflow");
        return false;
    }

    size_t requiredSize = directoryEntry.nameSize + directoryEntry.extraSize + directoryEntry.commentSize;
    if (requiredSize >  remainingSize) {
        ABILITYBASE_LOGE("Entry data exceeds remaining buffer");
        return false;
    }
    size_t fileLength = directoryEntry.nameSize;
    if (fileLength >= MAX_FILE_NAME) {
        ABILITYBASE_LOGW("directoryEntry.nameSize >= MAX_FILE_NAME");
        fileLength = MAX_FILE_NAME - 1;
    }
    std::string fileName(fileLength, 0);
    if (memcpy_s(&(fileName[0]), fileLength, entryPtr, fileLength) != EOK) {
        ABILITYBASE_LOGE("Mem copy file name failed");
        return false;
    }

    ZipEntry currentEntry(directoryEntry);
    if (!ParseCentralExtra(directoryEntry, entryPtr + directoryEntry.nameSize, currentEntry)) {
        return false;
    }
    currentEntry.fileName = fileName;
    entriesMap_[fileName] = currentEntry;
    entryPtr += requiredSize;
    return true;
}

std::shared_ptr<DirTreeNode> ZipFile::MakeDirTree() const
{
    ABILITYBASE_LOGI("called");
    auto root = std::make_shared<DirTreeNode>();
    root->isDir = true;
    for (const auto &[fileName, entry]: entriesMap_) {
        AddEntryToTree(fileName, root);
    }
    return root;
}

std::shared_ptr<DirTreeNode> ZipFile::GetDirRoot()
{
    if (!isOpen_) {
        return nullptr;
    }
    std::lock_guard guard(dirRootMutex_);
    if (dirRoot_ == nullptr) {
        HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, "make_dir_tree");
        dirRoot_ = MakeDirTree();
    }
    return dirRoot_;
}

bool ZipFile::ParseAllEntries()
{
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, __PRETTY_FUNCTION__);
    // If the archive contains 10 million files, an error will occur
    if (centralDirectory_.size > MAX_SIZE_OF_CENTRAL_DIR ||
        centralDirectory_.entryCount > centralDirectory_.size / sizeof(CentralDirEntry)) {
        ABILITYBASE_LOGE("sizeOfCentralDir or entryCount error, size: %{public}llu, "
            "limit: %{public}zu, entryCount: %{public}llu",
            static_cast<unsigned long long>(centralDirectory_.size), MAX_SIZE_OF_CENTRAL_DIR,
            static_cast<unsigned long long>(centralDirectory_.entryCount));
        return false;
    }
    if (centralDirectory_.entryCount > MAX_ENTRY_COUNT) {
        ABILITYBASE_LOGE("entryCount %{public}llu exceeds limit %{public}u",
            static_cast<unsigned long long>(centralDirectory_.entryCount), MAX_ENTRY_COUNT);
        return false;
    }
    auto centralData = zipFileReader_->ReadBuffer(static_cast<size_t>(centralDirPos_),
        static_cast<size_t>(centralDirectory_.size));
    if (centralData.empty()) {
        ABILITYBASE_LOGE("centralData empty for [%{public}s] failed", pathName_.c_str());
        return false;
    }

    uint8_t *entryPtr = reinterpret_cast<uint8_t *>(centralData.data());
    const uint8_t *endPtr = entryPtr + centralData.size(); // 获取有效的范围终点
    for (uint32_t index = 0; index < centralDirectory_.entryCount; index++) {
        if (!ParseOneEntry(entryPtr, endPtr)) {
            ABILITYBASE_LOGE("Parse entry[%{public}u] failed", index);
            return false;
        }
    }
    if (entryPtr != endPtr) {
        ABILITYBASE_LOGE("central dir not fully consumed: declared entries %{public}llu, "
            "remaining %{public}zu bytes",
            static_cast<unsigned long long>(centralDirectory_.entryCount),
            static_cast<size_t>(endPtr - entryPtr));
        return false;
    }

    return true;
}

bool ZipFile::Open()
{
    std::lock_guard lock(openMutex_);
    if (isOpen_) {
        ABILITYBASE_LOGE("opened");
        return true;
    }

    if (pathName_.length() > PATH_MAX) {
        ABILITYBASE_LOGE("failed:path length:%{public}u",
            static_cast<unsigned int>(pathName_.length()));
        return false;
    }
    std::string realPath;
    realPath.reserve(PATH_MAX);
    realPath.resize(PATH_MAX - 1);
    if (pathName_.substr(0, Constants::GetProcPrefix().size()) == Constants::GetProcPrefix()) {
        realPath = pathName_;
    } else {
        HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, "realpath_file");
        if (realpath(pathName_.c_str(), &(realPath[0])) == nullptr) {
            ABILITYBASE_LOGW("realpath error: %{public}d, pathName: %{public}s", errno, pathName_.c_str());
            return false;
        }
    }

    zipFileReader_ = ZipFileReader::CreateZipFileReader(realPath);
    if (!zipFileReader_) {
        ABILITYBASE_LOGE("open file(%{public}s) failed", pathName_.c_str());
        return false;
    }

    if (fileLength_ == 0) {
        auto fileLength = zipFileReader_->GetFileLen();
        fileLength_ = static_cast<ZipPos>(fileLength);
        if (fileStartPos_ >= fileLength_) {
            ABILITYBASE_LOGE("pos > length");
            zipFileReader_.reset();
            return false;
        }

        fileLength_ -= fileStartPos_;
    }

    bool result = ParseEndDirectory();
    if (result) {
        result = ParseAllEntries();
    }
    if (!result) {
        ABILITYBASE_LOGE("Parse file(%{public}s) failed", pathName_.c_str());
        return false;
    }
    // it means open file success.
    isOpen_ = true;
    return true;
}

void ZipFile::Close()
{
    if (!isOpen_ || zipFileReader_ == nullptr) {
        ABILITYBASE_LOGD("not opened");
        return;
    }

    isOpen_ = false;
    entriesMap_.clear();
    {
        std::lock_guard guard(dirRootMutex_);
        dirRoot_.reset();
    }
    pathName_ = "";

    zipFileReader_.reset();
}

// Get all file zipEntry in this file
const ZipEntryMap &ZipFile::GetAllEntries() const
{
    return entriesMap_;
}

bool ZipFile::HasEntry(const std::string &entryName) const
{
    return entriesMap_.find(entryName) != entriesMap_.end();
}

void ZipFile::SetCacheMode(CacheMode cacheMode)
{
    std::lock_guard lock(dirRootMutex_);
    cacheMode_ = cacheMode;
    if (!UseDirCache()) {
        dirRoot_.reset();
    }
}

bool ZipFile::UseDirCache() const
{
    auto mode = cacheMode_;
    bool useCache = mode == CacheMode::CACHE_ALL;
    if (mode == CacheMode::CACHE_CASE && entriesMap_.size() >= CACHE_CASE_THRESHOLD) {
        useCache = true;
    }
    return useCache;
}

bool ZipFile::IsDirExist(const std::string &dir)
{
    if (dir.empty()) {
        ABILITYBASE_LOGE("dir empty");
        return false;
    }
    if (IsRootDir(dir)) {
        return true;
    }
    if (dir.find(WRONG_FILE_SEPARATOR) != std::string::npos) {
        ABILITYBASE_LOGD("Wrong format");
        return false;
    }
    
    std::string tmpDir;
    bool isDir = false;
    if (NormalizeAndLookupDir(dir, tmpDir, isDir)) {
        return isDir;
    }

    if (UseDirCache()) {
        return IsDirExistCache(tmpDir);
    }
    return IsDirExistNormal(tmpDir);
}

void ZipFile::GetAllFileList(const std::string &srcPath, std::vector<std::string> &assetList)
{
    if (srcPath.empty()) {
        ABILITYBASE_LOGW("empty dir");
        return;
    }
    if (IsRootDir(srcPath)) {
        for (const auto &[fileName, fileInfo] : entriesMap_) {
            if (!fileName.empty() && fileName.back() != FILE_SEPARATOR_CHAR) {
                assetList.push_back(fileName);
            }
        }
        return;
    }
    if (srcPath.find(WRONG_FILE_SEPARATOR) != std::string::npos) {
        ABILITYBASE_LOGW("Wrong format");
        return;
    }
    
    std::string tmpDir;
    bool isDir = false;
    if (NormalizeAndLookupDir(srcPath, tmpDir, isDir)) {
        if (!isDir) {
            ABILITYBASE_LOGW("file not dir");
        }
        return;
    }

    if (UseDirCache()) {
        GetAllFileListCache(tmpDir, assetList);
    } else {
        GetAllFileListNormal(tmpDir, assetList);
    }
}

void ZipFile::GetChildNames(const std::string &srcPath, std::set<std::string> &fileSet)
{
    if (srcPath.empty()) {
        ABILITYBASE_LOGE("empty dir");
        return;
    }
    if (srcPath.find(WRONG_FILE_SEPARATOR) != std::string::npos) {
        ABILITYBASE_LOGW("Wrong input format");
        return;
    }
    auto tmpDir = srcPath;
    if (!IsRootDir(tmpDir)) {
        bool isDir = false;
        if (NormalizeAndLookupDir(srcPath, tmpDir, isDir)) {
            if (!isDir) {
                ABILITYBASE_LOGW("file not dir");
            }
            return;
        }
    }

    if (UseDirCache()) {
        GetChildNamesCache(tmpDir, fileSet);
    } else {
        GetChildNamesNormal(tmpDir, fileSet);
    }
}

bool ZipFile::NormalizeAndLookupDir(const std::string &srcPath, std::string &outDir, bool &isDir) const
{
    outDir = srcPath;
    if (outDir.front() == FILE_SEPARATOR_CHAR) {
        outDir.erase(outDir.begin());
    }
    if (outDir.back() != FILE_SEPARATOR_CHAR) {
        outDir.push_back(FILE_SEPARATOR_CHAR);
    }
    if (entriesMap_.count(outDir) > 0) {
        isDir = true;
        return true;
    }
    outDir.pop_back();
    if (entriesMap_.count(outDir) > 0) {
        ABILITYBASE_LOGW("file not dir");
        isDir = false;
        return true;
    }
    return false;
}

bool ZipFile::IsDirExistCache(const std::string &dir)
{
    auto parent = GetDirRoot();
    if (parent == nullptr) {
        ABILITYBASE_LOGE("null parent");
        return false;
    }
    size_t cur = 0;
    do {
        while (cur < dir.size() && dir[cur] == FILE_SEPARATOR_CHAR) {
            cur++;
        }
        if (cur >= dir.size()) {
            break;
        }
        auto next = dir.find(FILE_SEPARATOR_CHAR, cur);
        auto nodeName = dir.substr(cur, next - cur);
        auto it = parent->children.find(nodeName);
        if (it == parent->children.end()) {
            ABILITYBASE_LOGD("dir not found, dir : %{public}s", dir.c_str());
            return false;
        }
        parent = it->second;
        cur = next;
    } while (cur != std::string::npos);

    return true;
}

void ZipFile::GetAllFileListCache(const std::string &srcPath, std::vector<std::string> &assetList)
{
    auto parent = GetDirRoot();
    if (parent == nullptr) {
        ABILITYBASE_LOGE("null parent");
        return;
    }

    auto rootName = srcPath.back() == FILE_SEPARATOR_CHAR ?
        srcPath.substr(0, srcPath.length() - 1) : srcPath;

    size_t cur = 0;
    do {
        while (cur < rootName.size() && rootName[cur] == FILE_SEPARATOR_CHAR) {
            cur++;
        }
        if (cur >= rootName.size()) {
            break;
        }
        auto next = rootName.find(FILE_SEPARATOR_CHAR, cur);
        auto nodeName = rootName.substr(cur, next - cur);
        auto it = parent->children.find(nodeName);
        if (it == parent->children.end()) {
            ABILITYBASE_LOGE("srcPath not found: %{public}s", rootName.c_str());
            return;
        }
        parent = it->second;
        cur = next;
    } while (cur != std::string::npos);

    GetTreeFileList(parent, rootName, assetList);
}

void ZipFile::GetChildNamesCache(const std::string &srcPath, std::set<std::string> &fileSet)
{
    size_t cur = 0;
    auto parent = GetDirRoot();
    if (parent == nullptr) {
        ABILITYBASE_LOGE("null parent");
        return;
    }
    do {
        while (cur < srcPath.size() && srcPath[cur] == FILE_SEPARATOR_CHAR) {
            cur++;
        }
        if (cur >= srcPath.size()) {
            break;
        }
        auto next = srcPath.find(FILE_SEPARATOR_CHAR, cur);
        auto nodeName = srcPath.substr(cur, next - cur);
        auto it = parent->children.find(nodeName);
        if (it == parent->children.end()) {
            ABILITYBASE_LOGI("srcPath not found: %{public}s", srcPath.c_str());
            return;
        }
        parent = it->second;
        cur = next;
    } while (cur != std::string::npos);

    for (const auto &child : parent->children) {
        fileSet.insert(child.first);
    }
}

bool ZipFile::IsDirExistNormal(const std::string &dir)
{
    auto targetDir = dir;
    if (targetDir.back() != FILE_SEPARATOR_CHAR) {
        targetDir.push_back(FILE_SEPARATOR_CHAR);
    }
    for (const auto &[fileName, fileInfo] : entriesMap_) {
        if (fileName.size() > targetDir.size() && fileName.substr(0, targetDir.size()) == targetDir) {
            return true;
        }
    }
    return false;
}

void ZipFile::GetAllFileListNormal(const std::string &srcPath, std::vector<std::string> &assetList)
{
    auto targetDir = srcPath;
    if (targetDir.back() != FILE_SEPARATOR_CHAR) {
        targetDir.push_back(FILE_SEPARATOR_CHAR);
    }
    for (const auto &[fileName, fileInfo] : entriesMap_) {
        if (fileName.size() > targetDir.size() && fileName.back() != FILE_SEPARATOR_CHAR &&
            fileName.substr(0, targetDir.size()) == targetDir) {
            assetList.push_back(fileName);
        }
    }
}

void ZipFile::GetChildNamesNormal(const std::string &srcPath, std::set<std::string> &fileSet)
{
    auto targetDir = srcPath;
    if (targetDir.back() != FILE_SEPARATOR_CHAR) {
        targetDir.push_back(FILE_SEPARATOR_CHAR);
    }
    if (IsRootDir(srcPath)) {
        for (const auto &[fileName, fileInfo] : entriesMap_) {
            auto nextPos = fileName.find(FILE_SEPARATOR_CHAR);
            fileSet.insert(nextPos == std::string::npos ? fileName : fileName.substr(0, nextPos));
        }
        return;
    }
    for (const auto &[fileName, fileInfo] : entriesMap_) {
        if (fileName.size() > targetDir.size() && fileName.substr(0, targetDir.size()) == targetDir) {
            fileSet.insert(fileName.substr(targetDir.size(),
                fileName.find(FILE_SEPARATOR_CHAR, targetDir.size()) - targetDir.size()));
        }
    }
}

bool ZipFile::GetEntry(const std::string &entryName, ZipEntry &resultEntry) const
{
    auto iter = entriesMap_.find(entryName);
    if (iter != entriesMap_.end()) {
        resultEntry = iter->second;
        return true;
    }
    return false;
}

size_t ZipFile::GetLocalHeaderSize(const uint16_t nameSize, const uint16_t extraSize) const
{
    return sizeof(LocalHeader) + nameSize + extraSize;
}

bool ZipFile::ResolveLocalSizes(uint64_t offset, const LocalHeader &header, uint64_t &compressedSize,
    uint64_t &uncompressedSize) const
{
    if (!HasZip64SizeField(header)) {
        compressedSize = header.compressedSize;
        uncompressedSize = header.uncompressedSize;
        return true;
    }
    return ReadLocalZip64Sizes(offset, header, compressedSize, uncompressedSize);
}

bool ZipFile::ReadLocalZip64Sizes(uint64_t offset, const LocalHeader &header, uint64_t &compressedSize,
    uint64_t &uncompressedSize) const
{
    if (!IsRangeValid(offset, GetLocalHeaderSize(header.nameSize, header.extraSize))) {
        ABILITYBASE_LOGE("local header out of range, offset: %{public}llu, extraSize: %{public}u",
            static_cast<unsigned long long>(offset), header.extraSize);
        return false;
    }
    if (!HasZip64SizeField(header)) {
        return true;
    }
    const bool hasZip64UncompressedSize = (header.uncompressedSize == UINT32_MAX);
    const bool hasZip64CompressedSize = (header.compressedSize == UINT32_MAX);
    if (header.extraSize == 0) {
        ABILITYBASE_LOGE("zip64 size fields need extra, but extraSize is 0");
        return false;
    }
    auto extraField = std::make_unique<uint8_t[]>(header.extraSize);
    if (!ReadAt(offset + GetLocalHeaderSize(header.nameSize, 0), extraField.get(), header.extraSize)) {
        ABILITYBASE_LOGE("read local extra failed, offset: %{public}llu, extraSize: %{public}u",
            static_cast<unsigned long long>(offset), header.extraSize);
        return false;
    }
    const uint8_t *zip64Extra = nullptr;
    size_t zip64ExtraLength = 0;
    FindZip64Extra(extraField.get(), header.extraSize, zip64Extra, zip64ExtraLength);
    // Each sentinel size adds one 8-byte value to the zip64 extra.
    size_t requiredExtraBytes = (hasZip64UncompressedSize + hasZip64CompressedSize) * sizeof(uint64_t);
    if (zip64Extra == nullptr || zip64ExtraLength < requiredExtraBytes) {
        ABILITYBASE_LOGE("zip64 extra missing or too short, offset: %{public}llu, need: %{public}zu, "
            "actual: %{public}zu", static_cast<unsigned long long>(offset), requiredExtraBytes, zip64ExtraLength);
        return false;
    }
    const uint8_t *cursor = zip64Extra;
    if (hasZip64UncompressedSize) {
        uncompressedSize = ReadLittleEndian(cursor, sizeof(uint64_t));
        cursor += sizeof(uint64_t);
    }
    if (hasZip64CompressedSize) {
        compressedSize = ReadLittleEndian(cursor, sizeof(uint64_t));
    }
    return true;
}

bool ZipFile::ReadDataDesc(const ZipEntry &zipEntry, uint64_t descPos, uint32_t &crc,
    uint64_t &compressedSize, uint64_t &uncompressedSize) const
{
    DataDesc descriptor;
    if (!ReadAt(descPos, &descriptor, sizeof(descriptor)) || descriptor.signature != DATA_DESC_SIGNATURE) {
        ABILITYBASE_LOGE("bad data descriptor, entry: %{public}s, descPos: %{public}llu",
            zipEntry.fileName.c_str(), static_cast<unsigned long long>(descPos));
        return false;
    }
    crc = descriptor.crc;
    compressedSize = descriptor.compressedSize;
    uncompressedSize = descriptor.uncompressedSize;
    return true;
}

bool ZipFile::CheckDataDesc(const ZipEntry &zipEntry, const LocalHeader &localHeader) const
{
    uint32_t crcLocal = 0;
    uint64_t compressedLocal = 0;
    uint64_t uncompressedLocal = 0;
    if (!ResolveLocalSizes(zipEntry.localHeaderOffset, localHeader, compressedLocal, uncompressedLocal)) {
        ABILITYBASE_LOGE("read local sizes failed, entry: %{public}s", zipEntry.fileName.c_str());
        return false;
    }

    // The packer never sets bit 3 on zip64 entries: their sizes come from the extra field only.
    if (localHeader.flags & FLAG_DATA_DESC) {  // use data desc
        uint64_t dataPos = zipEntry.localHeaderOffset + GetLocalHeaderSize(localHeader.nameSize, localHeader.extraSize);
        if (!IsRangeValid(dataPos, zipEntry.compressedSize)) {
            ABILITYBASE_LOGE("data descriptor out of range, entry: %{public}s, "
                "dataPos: %{public}llu, compressedSize: %{public}llu", zipEntry.fileName.c_str(),
                static_cast<unsigned long long>(dataPos),
                static_cast<unsigned long long>(zipEntry.compressedSize));
            return false;
        }
        uint64_t descPos = dataPos + zipEntry.compressedSize;
        if (!ReadDataDesc(zipEntry, descPos, crcLocal, compressedLocal, uncompressedLocal)) {
            return false;
        }
    } else {
        crcLocal = localHeader.crc;
    }

    if ((zipEntry.crc != crcLocal) || (zipEntry.compressedSize != compressedLocal) ||
        (zipEntry.uncompressedSize != uncompressedLocal)) {
        ABILITYBASE_LOGE("size corrupted, entry: %{public}s, crc: %{public}u/%{public}u, "
            "compressedSize: %{public}llu/%{public}llu, uncompressedSize: %{public}llu/%{public}llu",
            zipEntry.fileName.c_str(), zipEntry.crc, crcLocal,
            static_cast<unsigned long long>(zipEntry.compressedSize),
            static_cast<unsigned long long>(compressedLocal),
            static_cast<unsigned long long>(zipEntry.uncompressedSize),
            static_cast<unsigned long long>(uncompressedLocal));
        return false;
    }

    return true;
}

bool ZipFile::CheckCoherencyLocalHeader(const ZipEntry &zipEntry, uint16_t &extraSize) const
{
    // current only support store and Z_DEFLATED method
    if ((zipEntry.compressionMethod != Z_DEFLATED) && (zipEntry.compressionMethod != 0)) {
        ABILITYBASE_LOGE("compressionMethod(%{public}d) not support", zipEntry.compressionMethod);
        return false;
    }

    auto nameSize = zipEntry.fileName.length();
    size_t buffSize = sizeof(LocalHeader) + nameSize;
    if (!IsRangeValid(zipEntry.localHeaderOffset, buffSize)) {
        ABILITYBASE_LOGE("local header out of bounds");
        return false;
    }
    auto buff = zipFileReader_->ReadBuffer(static_cast<size_t>(fileStartPos_ + zipEntry.localHeaderOffset), buffSize);
    if (buff.size() < buffSize) {
        ABILITYBASE_LOGE("read header failed");
        return false;
    }

    LocalHeader localHeader = {0};
    if (memcpy_s(&localHeader, sizeof(LocalHeader), buff.data(), sizeof(LocalHeader)) != EOK) {
        ABILITYBASE_LOGE("memcpy localheader failed");
        return false;
    }
    if ((localHeader.signature != LOCAL_HEADER_SIGNATURE) ||
        (zipEntry.compressionMethod != localHeader.compressionMethod)) {
        ABILITYBASE_LOGE("signature or compressionMethod failed");
        return false;
    }

    // Skip nameSize check when fileName was truncated in ParseOneEntry (nameSize > MAX_FILE_NAME)
    if (localHeader.nameSize != nameSize && nameSize < MAX_FILE_NAME - 1) {
        ABILITYBASE_LOGE("name corrupted");
        return false;
    }
    std::string fileName = buff.substr(sizeof(LocalHeader));
    if (zipEntry.fileName != fileName) {
        ABILITYBASE_LOGE("name corrupted");
        return false;
    }

    if (!CheckDataDesc(zipEntry, localHeader)) {
        ABILITYBASE_LOGE("check data desc failed");
        return false;
    }

    extraSize = localHeader.extraSize;
    return true;
}

ZipPos ZipFile::GetEntryStart(const ZipEntry &zipEntry, const uint16_t extraSize) const
{
    ZipPos startOffset = zipEntry.localHeaderOffset;
    // get data offset, add signature+localheader+namesize+extrasize
    startOffset += GetLocalHeaderSize(zipEntry.fileName.length(), extraSize);
    startOffset += fileStartPos_;  // add file start relative to file stream

    return startOffset;
}

bool ZipFile::InitZStream(z_stream &zstream) const
{
    // init zlib stream
    if (memset_s(&zstream, sizeof(z_stream), 0, sizeof(z_stream))) {
        ABILITYBASE_LOGE("stream buffer init failed");
        return false;
    }
    int32_t zlibErr = inflateInit2(&zstream, -MAX_WBITS);
    if (zlibErr != Z_OK) {
        ABILITYBASE_LOGE("init failed");
        return false;
    }

    BytePtr bufOut = new (std::nothrow) Byte[UNZIP_BUF_OUT_LEN];
    if (bufOut == nullptr) {
        ABILITYBASE_LOGE("null bufOut");
        return false;
    }

    BytePtr bufIn = new (std::nothrow) Byte[UNZIP_BUF_IN_LEN];
    if (bufIn == nullptr) {
        ABILITYBASE_LOGE("null bufIn");
        delete[] bufOut;
        return false;
    }
    zstream.next_out = bufOut;
    zstream.next_in = bufIn;
    zstream.avail_out = UNZIP_BUF_OUT_LEN;
    return true;
}

ZipPos ZipFile::GetEntryDataOffset(const ZipEntry &zipEntry, const uint16_t extraSize) const
{
    // get entry data offset relative file
    ZipPos offset = zipEntry.localHeaderOffset;

    offset += GetLocalHeaderSize(zipEntry.fileName.length(), extraSize);
    offset += fileStartPos_;

    return offset;
}

bool ZipFile::GetDataOffsetRelative(const ZipEntry &zipEntry, ZipPos &offset, uint64_t &length) const
{
    uint16_t extraSize = 0;
    if (!CheckCoherencyLocalHeader(zipEntry, extraSize)) {
        ABILITYBASE_LOGE("check coherency local header failed");
        return false;
    }

    offset = GetEntryDataOffset(zipEntry, extraSize);
    length = zipEntry.compressedSize;
    if (!IsRangeValid(offset - fileStartPos_, length)) {
        ABILITYBASE_LOGE("entry data out of bounds, entry: %{public}s, offset: %{public}llu, "
            "length: %{public}llu, fileLength: %{public}llu", zipEntry.fileName.c_str(),
            static_cast<unsigned long long>(offset - fileStartPos_),
            static_cast<unsigned long long>(length), static_cast<unsigned long long>(fileLength_));
        return false;
    }
    return true;
}

bool ZipFile::ExtractFileFromMMap(const std::string &file, void *mmapDataPtr,
    std::unique_ptr<uint8_t[]> &dataPtr, size_t &len) const
{
    ZipEntry zipEntry;
    if (!GetEntry(file, zipEntry)) {
        ABILITYBASE_LOGE("not find file");
        return false;
    }
    if (!IsEntrySizeValid(zipEntry)) {
        return false;
    }

    if (!zipEntry.compressionMethod) {
        ABILITYBASE_LOGE("file[%{public}s] is not extracted", file.c_str());
        return false;
    }

    uint16_t extraSize = 0;
    if (!CheckCoherencyLocalHeader(zipEntry, extraSize)) {
        ABILITYBASE_LOGE("check coherency local header failed");
        return false;
    }

    return UnzipWithInflatedFromMMap(zipEntry, extraSize, mmapDataPtr, dataPtr, len);
}

bool ZipFile::UnzipWithInflatedFromMMap(const ZipEntry &zipEntry, const uint16_t extraSize,
    void *mmapDataPtr, std::unique_ptr<uint8_t[]> &dataPtr, size_t &len) const
{
    z_stream zstream;
    if (!InitZStream(zstream)) {
        ABILITYBASE_LOGE("Init zstream failed");
        return false;
    }

    BytePtr bufIn = zstream.next_in;
    BytePtr bufOut = zstream.next_out;

    bool ret = true;
    int32_t zlibErr = Z_OK;
    uint64_t remainCompressedSize = zipEntry.compressedSize;
    size_t inflateLen = 0;
    uint8_t errorTimes = 0;

    len = static_cast<size_t>(zipEntry.uncompressedSize);
    try {
        dataPtr = std::make_unique<uint8_t[]>(len);
    } catch (...) {
        ABILITYBASE_LOGE("dataPtr error len:%{public}zu", len);
        return false;
    }
    uint8_t *dstDataPtr = static_cast<uint8_t *>(dataPtr.get());

    while ((remainCompressedSize > 0) || (zstream.avail_in > 0)) {
        if (!ReadZStreamFromMMap(bufIn, mmapDataPtr, zstream, remainCompressedSize)) {  // cursor advanced inside
            ret = false;
            break;
        }

        zlibErr = inflate(&zstream, Z_SYNC_FLUSH);
        if ((zlibErr >= Z_OK) && (zstream.msg != nullptr)) {
            ABILITYBASE_LOGE("unzip error: %{public}d, msg: %{public}s", zlibErr, zstream.msg);
            ret = false;
            break;
        }

        inflateLen = UNZIP_BUF_OUT_LEN - zstream.avail_out;
        if (inflateLen > len - static_cast<size_t>(dstDataPtr - dataPtr.get())) {
            ABILITYBASE_LOGE("Buffer overflow detected.");
            ret = false;
            break;
        }
        if (!CopyInflateOut(zstream, inflateLen, &dstDataPtr, bufOut, errorTimes)) {
            ret = false;
            break;
        }
    }

    // free all dynamically allocated data structures except the next_in and next_out for this stream.
    zlibErr = inflateEnd(&zstream);
    if (zlibErr != Z_OK) {
        ABILITYBASE_LOGE("inflateEnd error: %{public}d", zlibErr);
        ret = false;
    }

    delete[] bufOut;
    delete[] bufIn;
    return ret;
}

bool ZipFile::CopyInflateOut(z_stream &zstream, size_t inflateLen, uint8_t** dstDataPtr,
    BytePtr bufOut, uint8_t &errorTimes) const
{
    if (inflateLen > 0) {
        if (memcpy_s(*dstDataPtr, inflateLen, bufOut, inflateLen) != EOK) {
            ABILITYBASE_LOGE("Mem copy failed");
            return false;
        }

        *dstDataPtr += inflateLen;
        zstream.next_out = bufOut;
        zstream.avail_out = UNZIP_BUF_OUT_LEN;
        errorTimes = 0;
    } else {
        errorTimes++;
    }
    if (errorTimes >= INFLATE_ERROR_TIMES) {
        ABILITYBASE_LOGE("data is abnormal");
        return false;
    }

    return true;
}

bool ZipFile::ReadZStreamFromMMap(const BytePtr &buffer, void* &dataPtr,
    z_stream &zstream, uint64_t &remainCompressedSize) const
{
    if (!dataPtr) {
        ABILITYBASE_LOGE("null dataPtr");
        return false;
    }

    uint8_t *srcDataPtr = static_cast<uint8_t *>(dataPtr);
    if (zstream.avail_in == 0) {
        size_t remainBytes = (remainCompressedSize > UNZIP_BUF_IN_LEN) ? UNZIP_BUF_IN_LEN : remainCompressedSize;
        size_t readBytes = sizeof(Byte) * remainBytes;
        if (memcpy_s(buffer, readBytes, srcDataPtr, readBytes) != EOK) {
            ABILITYBASE_LOGE("Mem copy failed");
            return false;
        }
        srcDataPtr += readBytes;
        remainCompressedSize -= remainBytes;
        zstream.avail_in = remainBytes;
        zstream.next_in = buffer;
    }
    dataPtr = srcDataPtr;
    return true;
}

std::unique_ptr<FileMapper> ZipFile::CreateFileMapper(const std::string &fileName, FileMapperType type) const
{
    ZipEntry zipEntry;
    if (!GetEntry(fileName, zipEntry)) {
        ABILITYBASE_LOGW("GetEntry from %{public}s err", fileName.c_str());
        return nullptr;
    }
    if (!IsEntrySizeValid(zipEntry)) {
        return nullptr;
    }

    ZipPos offset = 0;
    uint64_t length = 0;
    if (!GetDataOffsetRelative(zipEntry, offset, length) || length > MAX_EXTRACT_BUFFER_SIZE) {
        ABILITYBASE_LOGE("invalid entry data, entry: %{public}s, length: %{public}llu, limit: %{public}llu",
            fileName.c_str(), static_cast<unsigned long long>(length),
            static_cast<unsigned long long>(MAX_EXTRACT_BUFFER_SIZE));
        return nullptr;
    }
    bool compress = zipEntry.compressionMethod > 0;
    if (type == FileMapperType::SAFE_ABC && compress) {
        ABILITYBASE_LOGW("Entry is compressed for safe: %{public}s", fileName.c_str());
    }
    std::unique_ptr<FileMapper> fileMapper = std::make_unique<FileMapper>();
    if (zipFileReader_ == nullptr)  {
        ABILITYBASE_LOGE("zipFileReader_ is nullptr");
        return nullptr;
    }
    auto result = false;
    if (type == FileMapperType::NORMAL_MEM) {
        result = fileMapper->CreateFileMapper(zipFileReader_, fileName, offset, static_cast<size_t>(length), compress);
    } else {
        result = fileMapper->CreateFileMapper(fileName, compress, zipFileReader_->GetFd(), offset,
            static_cast<size_t>(length), type);
        if (result && type == FileMapperType::SAFE_ABC) {
            zipFileReader_->SetClosable(false);
        }
    }

    if (!result) {
        return nullptr;
    }
    return fileMapper;
}

bool ZipFile::ExtractToBufByName(const std::string &fileName, std::unique_ptr<uint8_t[]> &dataPtr,
    size_t &len) const
{
    ZipEntry zipEntry;
    if (!GetEntry(fileName, zipEntry)) {
        if (fileName.length() > MAP_FILE_SUFFIX && fileName.substr(fileName.length() - MAP_FILE_SUFFIX) != ".map") {
            ABILITYBASE_LOGW("GetEntry from %{public}s err", fileName.c_str());
        }
        return false;
    }
    if (!IsEntrySizeValid(zipEntry)) {
        return false;
    }
    uint16_t extraSize = 0;
    if (!CheckCoherencyLocalHeader(zipEntry, extraSize)) {
        ABILITYBASE_LOGE("check coherency local header failed");
        return false;
    }
    if (zipFileReader_ == nullptr)  {
        ABILITYBASE_LOGE("zipFileReader_ is nullptr");
        return false;
    }
    ZipPos offset = GetEntryDataOffset(zipEntry, extraSize);
    if (!IsRangeValid(offset - fileStartPos_, zipEntry.compressedSize) ||
        zipEntry.compressedSize > MAX_EXTRACT_BUFFER_SIZE) {
        ABILITYBASE_LOGE("invalid entry data, entry: %{public}s, compressedSize: %{public}llu, "
            "offset: %{public}llu", fileName.c_str(),
            static_cast<unsigned long long>(zipEntry.compressedSize),
            static_cast<unsigned long long>(offset - fileStartPos_));
        return false;
    }
    size_t length = static_cast<size_t>(zipEntry.compressedSize);
    std::unique_ptr<uint8_t[]> dataTmp = nullptr;
    try {
        dataTmp = std::make_unique<uint8_t[]>(length);
    } catch (...) {
        ABILITYBASE_LOGE("dataTmp error length:%{public}zu", length);
        return false;
    }
    if (!zipFileReader_->ReadBuffer(dataTmp.get(), offset, length)) {
        ABILITYBASE_LOGE("read file failed, len[%{public}zu] fileName: %{public}s, offset: %{public}zu",
            len, fileName.c_str(), (size_t)offset);
        dataTmp.reset();
        return false;
    }

    if (zipEntry.compressionMethod > 0) {
        return UnzipWithInflatedFromMMap(zipEntry, extraSize, dataTmp.get(), dataPtr, len);
    }

    len = length;
    dataPtr = std::move(dataTmp);

    return true;
}

void ZipFile::SetAutoCloseFd(bool autoClose)
{
    if (zipFileReader_ == nullptr)  {
        ABILITYBASE_LOGE("zipFileReader_ is nullptr");
        return;
    }
    zipFileReader_->SetClosable(autoClose);
}

ConsistencyResult ZipFile::IsEntryDataConsistent(const std::string &fileName) const
{
    ZipEntry zipEntry;
    if (!GetEntry(fileName, zipEntry)) {
        ABILITYBASE_LOGE("GetEntry failed for %{public}s", fileName.c_str());
        return ConsistencyResult::READ_ERROR;
    }

    if (zipEntry.localHeaderOffset == 0) {
        return ConsistencyResult::CONSISTENT;
    }

    uint64_t currentOffset = 0;
    while (currentOffset <= zipEntry.localHeaderOffset) {
        LocalHeader header = {0};
        std::string entryName;
        if (!ReadLocalHeaderName(currentOffset, header, entryName)) {
            return ConsistencyResult::READ_ERROR;
        }
        if (entryName == fileName) {
            if (currentOffset != zipEntry.localHeaderOffset) {
                ABILITYBASE_LOGE("Offset mismatch for %{public}s: "
                    "sequential=%{public}llu, centralDir=%{public}llu", fileName.c_str(),
                    static_cast<unsigned long long>(currentOffset),
                    static_cast<unsigned long long>(zipEntry.localHeaderOffset));
                return ConsistencyResult::OFFSET_MISMATCH;
            }
            return ConsistencyResult::CONSISTENT;
        }
        if (header.flags & FLAG_DATA_DESC) {
            ABILITYBASE_LOGW("Data descriptor set, skip traversal, offset: %{public}llu",
                static_cast<unsigned long long>(currentOffset));
            return ConsistencyResult::DATA_DESCRIPTOR_SET;
        }
        uint64_t compressedSize = 0;
        uint64_t uncompressedSize = 0;
        if (!ResolveLocalSizes(currentOffset, header, compressedSize, uncompressedSize)) {
            ABILITYBASE_LOGE("read local sizes failed, entry: %{public}s", fileName.c_str());
            return ConsistencyResult::READ_ERROR;
        }
        uint64_t dataOffset = currentOffset + GetLocalHeaderSize(header.nameSize, header.extraSize);
        if (!IsRangeValid(dataOffset, compressedSize)) {
            return ConsistencyResult::ENTRY_NOT_FOUND;
        }
        currentOffset = dataOffset + compressedSize;
    }

    ABILITYBASE_LOGE("Entry not found during traversal: %{public}s",
        fileName.c_str());
    return ConsistencyResult::ENTRY_NOT_FOUND;
}

bool ZipFile::ReadLocalHeaderName(uint64_t offset, LocalHeader &header,
    std::string &name) const
{
    if (zipFileReader_ == nullptr) {
        ABILITYBASE_LOGE("zipFileReader_ is nullptr");
        return false;
    }
    if (!ReadAt(offset, &header, sizeof(LocalHeader)) || header.signature != LOCAL_HEADER_SIGNATURE) {
        ABILITYBASE_LOGE("Read local header failed, offset: %{public}llu",
            static_cast<unsigned long long>(offset));
        return false;
    }

    if (header.nameSize >= MAX_FILE_NAME) {
        ABILITYBASE_LOGE("Invalid nameSize(%{public}hu), offset: %{public}llu",
            header.nameSize, static_cast<unsigned long long>(offset));
        return false;
    }

    name.resize(header.nameSize);
    if (!ReadAt(offset + sizeof(LocalHeader), name.data(), header.nameSize)) {
        ABILITYBASE_LOGE("Read file name failed, offset: %{public}llu",
            static_cast<unsigned long long>(offset));
        return false;
    }
    return true;
}
}  // namespace AbilityBase
}  // namespace OHOS
