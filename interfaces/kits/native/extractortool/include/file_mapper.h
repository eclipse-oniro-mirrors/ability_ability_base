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

#ifndef OHOS_ABILITY_BASE_FILE_MAPPER_H
#define OHOS_ABILITY_BASE_FILE_MAPPER_H

#include <cstdint>
#include <memory>
#include <string>

namespace OHOS {
namespace AbilityBase {
class ZipFileReader;
enum class FileMapperType {
    NORMAL_MEM,
    SHARED_MMAP,
    SAFE_ABC
};
class FileMapper {
public:
    FileMapper();
    FileMapper(FileMapper &) = delete;
    void operator=(FileMapper &) = delete;
    ~FileMapper();

    /**
     * @brief Map entry content from the file referenced by fd (mmap based).
     * @param fileName Indicates the entry name, used for logging.
     * @param compress Indicates whether the entry content is compressed.
     * @param fd Indicates the file descriptor of the source file.
     * @param offset Indicates the content offset in the file.
     * @param len Indicates the content length to map.
     * @param type Indicates the mapper type (SAFE_ABC / SHARED_MMAP).
     * @return Returns true if the mapper is created successfully; returns false otherwise.
     * @spec The 4GB entry size spec is enforced at ZipFile::CreateFileMapper, the unified
     *       entry point for hap entries. This overload is also used for standalone files
     *       (e.g. abc loaded by js_worker), for which the caller guarantees the size.
     * @error Returns false with error log when: state invalid ("data not empty");
     *       page align or off_t/size_t overflow checks fail; or mmap fails.
     */
    bool CreateFileMapper(const std::string &fileName, bool compress,
        int32_t fd, size_t offset, size_t len, FileMapperType type);

    /**
     * @brief Create a mapper holding a private memory copy of the entry content read via reader.
     * @param fileReader Indicates the zip file reader.
     * @param fileName Indicates the entry name, used for logging.
     * @param offset Indicates the content offset in the file.
     * @param len Indicates the content length to read.
     * @param compress Indicates whether the entry content is compressed.
     * @return Returns true if the mapper is created successfully; returns false otherwise.
     * @spec The 4GB entry size spec and the buffer limit are enforced at
     *       ZipFile::CreateFileMapper, the unified entry point for hap entries.
     * @error Returns false with error log when: fileReader is null; offset/len exceed the
     *       file range; state invalid ("data not empty"); or read io fails.
     */
    bool CreateFileMapper(std::shared_ptr<ZipFileReader> fileReader, const std::string &fileName,
        size_t offset, size_t len, bool compress);

    bool IsCompressed();
    uint8_t* GetDataPtr();
    size_t GetDataLen();
    std::string GetFileName();
    size_t GetOffset();
    void SetAutoReleaseMem(bool autoRelease)
    {
        autoReleaseMem_ = autoRelease;
    }
private:
    std::string fileName_;
    bool isCompressed = false;

    std::unique_ptr<uint8_t[]> dataPtr_ = nullptr;
    size_t dataLen_ = 0;
    size_t offset_ = 0;

    uint8_t* basePtr_ = nullptr;
    uint8_t* usePtr_ = nullptr;
    size_t baseLen_ = 0;
    bool autoReleaseMem_ = false;
};
}  // namespace AbilityBase
}  // namespace OHOS
#endif  // OHOS_ABILITY_BASE_FILE_MAPPER_H
