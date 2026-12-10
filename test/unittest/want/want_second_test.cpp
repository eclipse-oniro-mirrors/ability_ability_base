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

#include <gtest/gtest.h>

#include "string_ex.h"
#include "string_wrapper.h"

#define private public
#include "operation.h"
#include "want.h"
#include "want_params.h"
#undef private

using namespace testing::ext;
using namespace OHOS::AAFwk;
using namespace OHOS;
using OHOS::Parcel;
using OHOS::AppExecFwk::ElementName;

namespace OHOS {
namespace AAFwk {
class WantSecondTest : public testing::Test {
public:
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();

    std::shared_ptr<Want> want_ = nullptr;
};

void WantSecondTest::SetUpTestCase(void)
{}

void WantSecondTest::TearDownTestCase(void)
{}

void WantSecondTest::SetUp(void)
{
    want_ = std::make_shared<Want>();
}

void WantSecondTest::TearDown(void)
{}

namespace {
constexpr int ILLEGAL_EXISTENCE_TAGS[] = {0, 2, -2, 100, -100, 2147483647, -2147483647 - 1};

bool WriteOperationUriPrefix(Parcel &parcel)
{
    return parcel.WriteString16(Str8ToStr16("abilityName")) &&
        parcel.WriteString16(Str8ToStr16("action")) &&
        parcel.WriteString16(Str8ToStr16("bundleName")) &&
        parcel.WriteString16(Str8ToStr16("deviceId")) &&
        parcel.WriteStringVector(std::vector<std::string>()) &&
        parcel.WriteUint32(0);
}
}  // namespace

/**
 * @tc.number: AaFwk_Want_Parcelable_UriTag_0100
 * @tc.name: ReadUri accepts legit existence tags
 * @tc.desc: VALUE_NULL keeps uri empty and VALUE_OBJECT loads the uri from parcel.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_UriTag_0100, Function | MediumTest | Level1)
{
    Parcel nullParcel;
    EXPECT_EQ(nullParcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(want_->ReadUri(nullParcel), true);
    EXPECT_TRUE(want_->GetUriString().empty());

    const std::string stdUri = "file:///data/storage/el2/base";
    Parcel objectParcel;
    EXPECT_EQ(objectParcel.WriteInt32(Want::VALUE_OBJECT), true);
    EXPECT_EQ(objectParcel.WriteString16(Str8ToStr16(stdUri)), true);
    EXPECT_EQ(want_->ReadUri(objectParcel), true);
    EXPECT_EQ(want_->GetUriString(), stdUri);
}

/**
 * @tc.number: AaFwk_Want_Parcelable_UriTag_0200
 * @tc.name: ReadUri rejects unknown existence tags
 * @tc.desc: tags outside VALUE_NULL/VALUE_OBJECT fail instead of being treated as no uri.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_UriTag_0200, Function | MediumTest | Level1)
{
    for (int tag : ILLEGAL_EXISTENCE_TAGS) {
        Parcel parcel;
        EXPECT_EQ(parcel.WriteInt32(tag), true);
        EXPECT_EQ(want_->ReadUri(parcel), false);
        EXPECT_TRUE(want_->GetUriString().empty());
    }
}

/**
 * @tc.number: AaFwk_Want_Parcelable_UriTag_0300
 * @tc.name: ReadUri fails on truncated parcel
 * @tc.desc: missing uri existence tag at the tail fails instead of succeeding.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_UriTag_0300, Function | MediumTest | Level1)
{
    Parcel emptyParcel;
    EXPECT_EQ(want_->ReadUri(emptyParcel), false);
}

/**
 * @tc.number: AaFwk_Want_Parcelable_UriTag_0400
 * @tc.name: Unmarshalling rejects crafted illegal uri tag
 * @tc.desc: parcel whose uri existence tag is illegal makes Unmarshalling return nullptr.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_UriTag_0400, Function | MediumTest | Level1)
{
    Parcel parcel;
    EXPECT_EQ(parcel.WriteString16(Str8ToStr16("action.test")), true);
    EXPECT_EQ(parcel.WriteInt32(0), true);
    EXPECT_EQ(Want::Unmarshalling(parcel), nullptr);
}

/**
 * @tc.number: AaFwk_Want_Parcelable_ExistTag_0500
 * @tc.name: ReadEntities handles existence tags
 * @tc.desc: legit tags round-trip entities; unknown tag and missing tag fail.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_ExistTag_0500, Function | MediumTest | Level1)
{
    Parcel nullParcel;
    EXPECT_EQ(nullParcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(want_->ReadEntities(nullParcel), true);
    EXPECT_TRUE(want_->GetEntities().empty());

    std::vector<std::u16string> entityU16 = {Str8ToStr16("entity.one")};
    Parcel objectParcel;
    EXPECT_EQ(objectParcel.WriteInt32(Want::VALUE_OBJECT), true);
    EXPECT_EQ(objectParcel.WriteString16Vector(entityU16), true);
    EXPECT_EQ(want_->ReadEntities(objectParcel), true);
    EXPECT_EQ(want_->GetEntities().size(), 1U);
    EXPECT_EQ(want_->GetEntities()[0], "entity.one");

    for (int tag : ILLEGAL_EXISTENCE_TAGS) {
        Parcel badParcel;
        EXPECT_EQ(badParcel.WriteInt32(tag), true);
        EXPECT_EQ(want_->ReadEntities(badParcel), false);
    }

    Parcel cutParcel;
    EXPECT_EQ(want_->ReadEntities(cutParcel), false);
}

/**
 * @tc.number: AaFwk_Want_Parcelable_EntityElem_0500
 * @tc.name: Unmarshalling keeps valid entities including legitimate empty string
 * @tc.desc: non-expansion parcel with a valid entity vector keeps the empty
 *           entity value distinct from decode failure.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_EntityElem_0500, Function | MediumTest | Level1)
{
    Parcel parcel;
    EXPECT_EQ(parcel.WriteString16(Str8ToStr16("action.test")), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_OBJECT), true);
    EXPECT_EQ(parcel.WriteInt32(2), true);
    EXPECT_EQ(parcel.WriteString16(Str8ToStr16("")), true);
    EXPECT_EQ(parcel.WriteString16(Str8ToStr16("entity.one")), true);
    EXPECT_EQ(parcel.WriteUint32(0), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_NULL), true);
    std::shared_ptr<Want> wantOut(Want::Unmarshalling(parcel));
    ASSERT_NE(wantOut, nullptr);
    EXPECT_EQ(wantOut->GetEntities().size(), 2U);
    EXPECT_EQ(wantOut->GetEntities()[0], "");
    EXPECT_EQ(wantOut->GetEntities()[1], "entity.one");
}

/**
 * @tc.number: AaFwk_Want_Parcelable_EntityElem_0600
 * @tc.name: Unmarshalling keeps valid entities in expansion branch
 * @tc.desc: expansion parcel with a valid entity vector keeps entity values
 *           including the legitimate empty string.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_EntityElem_0600, Function | MediumTest | Level1)
{
    Parcel parcel;
    EXPECT_EQ(parcel.WriteString16(Str8ToStr16(Want::PARAM_WANT_EXPANSION_TAG + std::string("action.test"))), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_OBJECT), true);
    std::vector<std::string> entities = {"", "entity.one"};
    EXPECT_EQ(parcel.WriteStringVector(entities), true);
    EXPECT_EQ(parcel.WriteUint32(0), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(parcel.WriteInt32(Want::VALUE_NULL), true);
    std::shared_ptr<Want> wantOut(Want::Unmarshalling(parcel));
    ASSERT_NE(wantOut, nullptr);
    EXPECT_EQ(wantOut->GetEntities().size(), 2U);
    EXPECT_EQ(wantOut->GetEntities()[0], "");
    EXPECT_EQ(wantOut->GetEntities()[1], "entity.one");
}

/**
 * @tc.number: AaFwk_Want_Parcelable_ExistTag_0600
 * @tc.name: ReadElement handles existence tags
 * @tc.desc: legit tags round-trip element; unknown tag and missing tag fail.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_ExistTag_0600, Function | MediumTest | Level1)
{
    Parcel nullParcel;
    EXPECT_EQ(nullParcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(want_->ReadElement(nullParcel), true);
    ElementName emptyElement;
    EXPECT_TRUE(want_->GetElement() == emptyElement);

    ElementName element;
    element.SetDeviceID("device");
    element.SetBundleName("bundle");
    element.SetAbilityName("ability");
    Parcel objectParcel;
    EXPECT_EQ(objectParcel.WriteInt32(Want::VALUE_OBJECT), true);
    EXPECT_EQ(objectParcel.WriteParcelable(&element), true);
    EXPECT_EQ(want_->ReadElement(objectParcel), true);
    EXPECT_TRUE(want_->GetElement() == element);

    for (int tag : ILLEGAL_EXISTENCE_TAGS) {
        Parcel badParcel;
        EXPECT_EQ(badParcel.WriteInt32(tag), true);
        EXPECT_EQ(want_->ReadElement(badParcel), false);
    }

    Parcel cutParcel;
    EXPECT_EQ(want_->ReadElement(cutParcel), false);
}

/**
 * @tc.number: AaFwk_Want_Parcelable_ExistTag_0700
 * @tc.name: ReadParameters handles existence tags
 * @tc.desc: legit tags round-trip parameters; unknown tag and missing tag fail.
 */
HWTEST_F(WantSecondTest, AaFwk_Want_Parcelable_ExistTag_0700, Function | MediumTest | Level1)
{
    Parcel nullParcel;
    EXPECT_EQ(nullParcel.WriteInt32(Want::VALUE_NULL), true);
    EXPECT_EQ(want_->ReadParameters(nullParcel), true);

    WantParams wantParams;
    wantParams.SetParam("paramKey", String::Box(std::string("paramValue")));
    Parcel objectParcel;
    EXPECT_EQ(objectParcel.WriteInt32(Want::VALUE_OBJECT), true);
    EXPECT_EQ(objectParcel.WriteParcelable(&wantParams), true);
    EXPECT_EQ(want_->ReadParameters(objectParcel), true);
    EXPECT_EQ(want_->GetStringParam("paramKey"), "paramValue");

    for (int tag : ILLEGAL_EXISTENCE_TAGS) {
        Parcel badParcel;
        EXPECT_EQ(badParcel.WriteInt32(tag), true);
        EXPECT_EQ(want_->ReadParameters(badParcel), false);
    }

    Parcel cutParcel;
    EXPECT_EQ(want_->ReadParameters(cutParcel), false);
}

/**
 * @tc.number: AaFwk_Operation_Parcelable_UriTag_0100
 * @tc.name: Operation ReadFromParcel accepts legit uri existence tags
 * @tc.desc: VALUE_NULL keeps uri empty and VALUE_OBJECT loads the Uri from parcel.
 */
HWTEST_F(WantSecondTest, AaFwk_Operation_Parcelable_UriTag_0100, Function | MediumTest | Level1)
{
    Parcel nullParcel;
    ASSERT_EQ(WriteOperationUriPrefix(nullParcel), true);
    EXPECT_EQ(nullParcel.WriteInt32(Operation::VALUE_NULL), true);
    Operation nullOperation;
    EXPECT_EQ(nullOperation.ReadFromParcel(nullParcel), true);
    EXPECT_TRUE(nullOperation.GetUri().ToString().empty());

    const std::string stdUri = "file:///data/storage/el2/base";
    Uri uri(stdUri);
    Parcel objectParcel;
    ASSERT_EQ(WriteOperationUriPrefix(objectParcel), true);
    EXPECT_EQ(objectParcel.WriteInt32(Operation::VALUE_OBJECT), true);
    EXPECT_EQ(objectParcel.WriteParcelable(&uri), true);
    Operation objectOperation;
    EXPECT_EQ(objectOperation.ReadFromParcel(objectParcel), true);
    EXPECT_EQ(objectOperation.GetUri().ToString(), stdUri);
}

/**
 * @tc.number: AaFwk_Operation_Parcelable_UriTag_0200
 * @tc.name: Operation ReadFromParcel rejects unknown uri existence tags
 * @tc.desc: tags outside VALUE_NULL/VALUE_OBJECT fail instead of being treated as no uri.
 */
HWTEST_F(WantSecondTest, AaFwk_Operation_Parcelable_UriTag_0200, Function | MediumTest | Level1)
{
    for (int tag : ILLEGAL_EXISTENCE_TAGS) {
        Parcel parcel;
        ASSERT_EQ(WriteOperationUriPrefix(parcel), true);
        EXPECT_EQ(parcel.WriteInt32(tag), true);
        Operation operation;
        EXPECT_EQ(operation.ReadFromParcel(parcel), false);
    }
}

/**
 * @tc.number: AaFwk_Operation_Parcelable_UriTag_0300
 * @tc.name: Operation ReadFromParcel fails on truncated parcels
 * @tc.desc: empty parcel, missing uri tag, and missing Uri payload all fail.
 */
HWTEST_F(WantSecondTest, AaFwk_Operation_Parcelable_UriTag_0300, Function | MediumTest | Level1)
{
    Operation operation;
    Parcel emptyParcel;
    EXPECT_EQ(operation.ReadFromParcel(emptyParcel), false);

    Parcel tagMissingParcel;
    ASSERT_EQ(WriteOperationUriPrefix(tagMissingParcel), true);
    EXPECT_EQ(operation.ReadFromParcel(tagMissingParcel), false);

    Parcel payloadMissingParcel;
    ASSERT_EQ(WriteOperationUriPrefix(payloadMissingParcel), true);
    EXPECT_EQ(payloadMissingParcel.WriteInt32(Operation::VALUE_OBJECT), true);
    EXPECT_EQ(operation.ReadFromParcel(payloadMissingParcel), false);
}

} // namespace AAFwk
} // namespace OHOS
