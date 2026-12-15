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

#include "wantfourth_fuzzer.h"

#include <cstddef>
#include <cstdint>
#include <iostream>

#define private public
#include "want.h"
#undef private
#include "securec.h"

using namespace OHOS::AAFwk;

namespace OHOS {
namespace {
constexpr size_t U32_AT_SIZE = 4;
// minimum fuzz data size that carries the second u32 word
constexpr size_t SECOND_U32_DATA_SIZE = U32_AT_SIZE + U32_AT_SIZE;
}
uint32_t GetU32Data(const char* ptr)
{
    // convert fuzz input data to an integer
    return (ptr[0] << 24) | (ptr[1] << 16) | (ptr[2] << 8) | ptr[3];
}
void FuzzWantReadFromParcelScenarios(const std::shared_ptr<Want>& want, const char* data, size_t size)
{
    Parcel tagParcel;
    // feed an attacker-controlled uri existence tag into ReadFromParcel
    (void)tagParcel.WriteString16(std::u16string());
    (void)tagParcel.WriteInt32(static_cast<int32_t>(GetU32Data(data)));
    (void)want->ReadFromParcel(tagParcel);

    Parcel entityParcel;
    // feed attacker-controlled entity vector bytes into ReadFromParcel
    (void)entityParcel.WriteString16(std::u16string());
    (void)entityParcel.WriteInt32(-1);
    (void)entityParcel.WriteInt32(1);
    (void)entityParcel.WriteInt32(static_cast<int32_t>(GetU32Data(data)));
    int32_t entityLength = static_cast<int32_t>(GetU32Data(data));
    if (size >= SECOND_U32_DATA_SIZE) {
        entityLength = static_cast<int32_t>(GetU32Data(data + U32_AT_SIZE));
    }
    (void)entityParcel.WriteInt32(entityLength);
    (void)entityParcel.WriteBuffer(data, size);
    (void)want->ReadFromParcel(entityParcel);

    Parcel elementTagParcel;
    // feed an attacker-controlled element existence tag into ReadFromParcel
    (void)elementTagParcel.WriteString16(std::u16string());
    (void)elementTagParcel.WriteInt32(-1);
    (void)elementTagParcel.WriteInt32(-1);
    (void)elementTagParcel.WriteUint32(0);
    (void)elementTagParcel.WriteInt32(static_cast<int32_t>(GetU32Data(data)));
    (void)want->ReadFromParcel(elementTagParcel);

    Parcel parametersTagParcel;
    // feed an attacker-controlled parameters existence tag into ReadFromParcel
    (void)parametersTagParcel.WriteString16(std::u16string());
    (void)parametersTagParcel.WriteInt32(-1);
    (void)parametersTagParcel.WriteInt32(-1);
    (void)parametersTagParcel.WriteUint32(0);
    (void)parametersTagParcel.WriteInt32(-1);
    uint32_t parametersTag = GetU32Data(data);
    if (size >= SECOND_U32_DATA_SIZE) {
        parametersTag = GetU32Data(data + U32_AT_SIZE);
    }
    (void)parametersTagParcel.WriteInt32(static_cast<int32_t>(parametersTag));
    (void)want->ReadFromParcel(parametersTagParcel);
}
bool DoSomethingInterestingWithMyAPI(const char* data, size_t size)
{
    std::shared_ptr<Want> want = std::make_shared<Want>();
    std::string key(data, size);
    sptr<IRemoteObject> remoteObject;
    want->SetParam(key, remoteObject);
    want->GetRemoteObject(key);
    std::vector<bool> boolValue;
    want->SetParam(key, boolValue);
    want->GetBoolArrayParam(key);
    byte byteValue = '\0';
    want->SetParam(key, byteValue);
    want->GetByteParam(key, byteValue);
    std::vector<byte> byteVector;
    want->SetParam(key, byteVector);
    want->GetByteArrayParam(key);
    zchar charValue = U'\0';
    want->SetParam(key, charValue);
    want->GetCharParam(key, charValue);
    Parcel parcel;
    want->Marshalling(parcel);
    want->ReadFromParcel(parcel);
    auto wantPtr = want->Unmarshalling(parcel);
    if (wantPtr) {
        delete wantPtr;
        wantPtr = nullptr;
    }
    FuzzWantReadFromParcelScenarios(want, data, size);
    return true;
}
}

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    if (data == nullptr) {
        std::cout << "invalid data" << std::endl;
        return 0;
    }

    /* Validate the length of size */
    if (size < OHOS::U32_AT_SIZE) {
        return 0;
    }

    char* ch = reinterpret_cast<char *>(malloc(size + 1));
    if (ch == nullptr) {
        std::cout << "malloc failed." << std::endl;
        return 0;
    }

    (void)memset_s(ch, size + 1, 0x00, size + 1);
    if (memcpy_s(ch, size, data, size) != EOK) {
        std::cout << "copy failed." << std::endl;
        free(ch);
        ch = nullptr;
        return 0;
    }

    OHOS::DoSomethingInterestingWithMyAPI(ch, size);
    free(ch);
    ch = nullptr;
    return 0;
}
