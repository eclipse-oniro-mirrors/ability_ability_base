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

#ifndef OHOS_ABILITY_BASE_EXTRACTOR_H
#define OHOS_ABILITY_BASE_EXTRACTOR_H

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "file_mapper.h"
#include "zip_file.h"

namespace OHOS {
namespace AbilityBase {
struct FileInfo {
    std::string fileName;
    uint64_t offset = 0;
    uint64_t length = 0;
    uint16_t lastModTime = 0;
    uint16_t lastModDate = 0;
};

class Extractor {
public:
    explicit Extractor(const std::string &source);
    virtual ~Extractor();

    /**
     * @brief Open compressed file.
     * @return Returns true if the file is successfully opened; returns false otherwise.
     */
    virtual bool Init();
    /**
     * @brief Deprecated, use ExtractToBufByName instead. Extract to dest stream by file name.
     * @param fileName Indicates the file name.
     * @param dest Indicates the obtained std::ostream object.
     * @return Returns true if the file extracted successfully; returns false otherwise.
     */
    bool ExtractByName(const std::string &fileName, std::ostream &dest) const;
    /**
     * @brief Get specified type names in a zip file.
     * @param fileNames Indicates the obtained file names in zip.
     * @param suffix Indicates the suffix of file.
     */
    void GetSpecifiedTypeFiles(std::vector<std::string> &fileNames, const std::string &suffix);
    /**
     * @brief Has entry by name.
     * @param entryName Indicates the entry name.
     * @return Returns true if the ZipEntry is successfully finded; returns false otherwise.
     */
    bool HasEntry(const std::string &fileName) const;
    bool IsDirExist(const std::string &dir);
    /**
     * @brief deprecated, use ExtractToBufByName instead
     */
    bool GetFileBuffer(const std::string& srcPath, std::ostringstream& dest);
    bool GetFileList(const std::string& srcPath, std::vector<std::string>& assetList);
    bool GetFileList(const std::string &srcPath, std::set<std::string> &fileSet);

    /**
     * @brief Get a FileMapper holding a private memory copy of the entry content.
     * @param fileName Indicates the entry name in the hap.
     * @return Returns the FileMapper if created successfully; returns nullptr otherwise.
     * @spec The uncompressed size of a single entry must be less than 4GB.
     * @error Returns nullptr with error log when: entry not found; entry uncompressed size
     *       exceeds 4GB spec ("entry uncompressed size ... exceeds 4GB limit"); or the mapper
       creation fails (range/limit/io).
     */
    std::unique_ptr<FileMapper> GetData(const std::string &fileName) const;
    /**
     * @brief Map the entry content from the hap file (zero copy). Do not use this method
     *       unless you exactly know what you are doing.
     * @param fileName Indicates the entry name in the hap.
     * @return Returns the FileMapper whose data pointer refers to the mmap region;
     *       returns nullptr otherwise. For compressed entries the mapper holds the
     *       compressed stream; use UnzipData to decompress.
     * @spec The uncompressed size of a single entry must be less than 4GB.
     * @error Returns nullptr with error log when: entry not found; entry uncompressed size
     *       exceeds 4GB spec; or mmap creation fails. The extractor's release must go
     *       after the returned data's.
     */
    std::unique_ptr<FileMapper> GetMmapData(const std::string &fileName);

    /**
     * @brief Decompress the content held by a FileMapper of a compressed entry.
     * @param fileMapper Indicates the FileMapper obtained from GetData/GetMmapData.
     * @param dataPtr Indicates the obtained uncompressed buffer; the caller owns it.
     * @param len Indicates the obtained uncompressed length.
     * @return Returns true if the data is decompressed successfully; returns false otherwise.
     * @spec The uncompressed size of a single entry must be less than 4GB.
     * @error Returns false with error log when: extractor not initialized ("not init");
     *       fileMapper is null; the entry is not compressed ("is not extracted"); entry
     *       uncompressed size exceeds 4GB spec; memory limit exceeded
     *       ("MemAvailable not enough ..."); or inflate fails.
     */
    bool UnzipData(std::unique_ptr<FileMapper> fileMapper, std::unique_ptr<uint8_t[]> &dataPtr, size_t &len) const;
    bool IsStageModel();

    bool GetFileInfo(const std::string &fileName, FileInfo &fileInfo) const;

    bool IsHapCompress(const std::string &fileName) const;

    /**
     * @brief Extract entry content to a memory buffer by name.
     * @param fileName Indicates the entry name in the hap.
     * @param dataPtr Indicates the obtained content buffer; the caller owns and releases it.
     * @param len Indicates the obtained length (uncompressed size for compressed entries).
     * @return Returns true if the entry is extracted successfully; returns false otherwise.
     * @spec The uncompressed size of a single entry must be less than 4GB.
     * @error Returns false with error log when: entry not found; entry uncompressed size
     *       exceeds 4GB spec ("entry uncompressed size ... exceeds 4GB limit"); local header
       inconsistent ("check coherency local header failed"); compressed data over buffer
       limit; over memory limit ("MemAvailable not enough ..."); read io failed
       ("read file failed, len[...]"); or inflate failed.
     */
    bool ExtractToBufByName(const std::string &fileName, std::unique_ptr<uint8_t[]> &dataPtr, size_t &len) const;
    /**
     * @brief Get a FileMapper for an abc entry mapped to a safe region (abc file only).
     * @param fileName Indicates the abc entry name in the hap.
     * @return Returns the FileMapper if created successfully; returns nullptr otherwise.
     *       The object is not automatically released by default; to release it, you must
     *       explicitly call FileMapper::SetAutoReleaseMem(true).
     * @spec The uncompressed size of a single entry must be less than 4GB.
     * @error Returns nullptr with error log when: the entry is not an abc file; entry not
     *       found; entry data inconsistent ("Entry data not consistent ..."); entry
     *       uncompressed size exceeds 4GB spec; or the mapper creation fails.
     */
    std::unique_ptr<FileMapper> GetSafeData(const std::string &fileName);
    void SetCacheMode(CacheMode cacheMode)
    {
        zipFile_.SetCacheMode(cacheMode);
    }

    void SetAutoCloseFd(bool autoClose)
    {
        zipFile_.SetAutoCloseFd(autoClose);
    }
private:
    ZipFile zipFile_;
    std::atomic_bool initial_ = false;
    std::string hapPath_;
    std::optional<bool> isStageModel_;
};

class ExtractorUtil {
public:
    static std::string GetLoadFilePath(const std::string &hapPath);
    static std::shared_ptr<Extractor> GetExtractor(const std::string &hapPath, bool &newCreate, bool cache = false);
    static void DeleteExtractor(const std::string &hapPath);

private:
    static std::mutex mapMutex_;
    static std::unordered_map<std::string, std::shared_ptr<Extractor>> extractorMap_;
};
}  // namespace AbilityBase
}  // namespace OHOS
#endif  // OHOS_ABILITY_BASE_EXTRACTOR_H
