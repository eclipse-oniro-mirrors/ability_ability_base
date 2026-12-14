/*
 * Copyright (c) 2023-2024 Huawei Device Co., Ltd.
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

#include "zip_file_reader.h"

#include <memory>
#include <cstdint>
#include <sys/stat.h>

#include "ability_base_log_wrapper.h"
#include "constants.h"
#include "hitrace_meter.h"
#include "zip_file_reader_io.h"

namespace OHOS {
namespace AbilityBase {
std::shared_ptr<ZipFileReader> ZipFileReader::CreateZipFileReader(const std::string &filePath)
{
    size_t fileSize = GetFileLen(filePath);
    if (fileSize == 0) {
        ABILITYBASE_LOGE("fileSize error: %{public}s", filePath.c_str());
        return nullptr;
    }

    std::shared_ptr<ZipFileReader> result = std::make_shared<ZipFileReaderIo>(filePath);
    if (result->init()) {
        return result;
    }
    return nullptr;
}

ZipFileReader::~ZipFileReader()
{
    if (file_ != nullptr && closable_) {
        fclose(file_);
        file_ = nullptr;
        fd_ = -1;
    }
}

size_t ZipFileReader::GetFileLen(const std::string &filePath)
{
    if (filePath.empty()) {
        return 0;
    }

    struct stat fileStat{};
    if (stat(filePath.c_str(), &fileStat) == 0) {
        if (fileStat.st_size < 0) {
            ABILITYBASE_LOGE("invalid file size: %{public}llu, path: %{public}s",
                static_cast<unsigned long long>(fileStat.st_size), filePath.c_str());
            return 0;
        }
        return static_cast<size_t>(fileStat.st_size);
    }

    ABILITYBASE_LOGE("error: %{public}s : %{public}d", filePath.c_str(), errno);
    return 0;
}

bool ZipFileReader::init()
{
    if (filePath_.empty()) {
        return false;
    }
    if (filePath_.length() > PATH_MAX) {
        ABILITYBASE_LOGE("failed:filePath_ length:%{public}u",
            static_cast<unsigned int>(filePath_.length()));
        return false;
    }
    std::string resolvePath;
    resolvePath.reserve(PATH_MAX);
    resolvePath.resize(PATH_MAX - 1);
    if (filePath_.substr(0, Constants::GetProcPrefix().size()) == Constants::GetProcPrefix()) {
        resolvePath = filePath_;
    } else {
        HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, "realpath_file");
        if (realpath(filePath_.c_str(), &(resolvePath[0])) == nullptr) {
            ABILITYBASE_LOGE("realpath error: %{public}s : %{public}d", resolvePath.c_str(), errno);
            return false;
        }
    }
    HITRACE_METER_NAME(HITRACE_TAG_ABILITY_MANAGER, "open_file");

    file_ = fopen(resolvePath.c_str(), "rb");
    if (file_ == nullptr) {
        ABILITYBASE_LOGE("fopen file error: %{public}s : %{public}d", resolvePath.c_str(), errno);
        return false;
    }
    fd_ = fileno(file_);

    struct stat fileStat{};
    if (fstat(fd_, &fileStat) != 0) {
        ABILITYBASE_LOGE("fstat error: %{public}s : %{public}d", resolvePath.c_str(), errno);
        return false;
    }
    if (fileStat.st_size < 0) {
        ABILITYBASE_LOGE("invalid file size: %{public}llu, path: %{public}s",
            static_cast<unsigned long long>(fileStat.st_size), resolvePath.c_str());
        return false;
    }
    fileLen_ = static_cast<size_t>(fileStat.st_size);

    return true;
}
}
}