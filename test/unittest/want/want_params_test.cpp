/*
 * Copyright (c) 2021-2025 Huawei Device Co., Ltd.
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

#include <climits>
#include <gtest/gtest.h>

#include "nlohmann/json.hpp"

#define private public
#define protected public
#include "array_wrapper.h"
#include "base_obj.h"
#include "bool_wrapper.h"
#include "byte_wrapper.h"
#include "double_wrapper.h"
#include "float_wrapper.h"
#include "int_wrapper.h"
#include "long_wrapper.h"
#include "short_wrapper.h"
#include "string_wrapper.h"
#include "want_params.h"
#include "want_params_wrapper.h"
#include "zchar_wrapper.h"
#undef private
#undef protected

using namespace testing::ext;
using namespace OHOS::AAFwk;
using OHOS::Parcel;

constexpr int TEST_BYTE_VALUE = (CHAR_MAX > 127) ? 129 : 127;

namespace OHOS {
namespace AAFwk {
class TestDeserializationObserver : public WantParamsDeserializationObserver {
public:
    explicit TestDeserializationObserver(const std::string &key) : key_(key)
    {}
    void OnDeserialized(WantParams &wantParams) override
    {
        wantParams.Remove(key_);
    }
private:
    std::string key_;
};

class WantParamsBaseTest : public testing::Test {
public:
    WantParamsBaseTest()
    {}
    ~WantParamsBaseTest()
    {
    }
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();

    std::shared_ptr<WantParams> wantParamsIn_ = nullptr;
    std::shared_ptr<WantParams> wantParamsOut_ = nullptr;
    std::shared_ptr<WantParamsDeserializationObserver> testObserver_ = nullptr;
};

void WantParamsBaseTest::SetUpTestCase(void)
{}

void WantParamsBaseTest::TearDownTestCase(void)
{}

void WantParamsBaseTest::SetUp(void)
{
    wantParamsIn_ = std::make_shared<WantParams>();
    wantParamsOut_ = std::make_shared<WantParams>();
}

void WantParamsBaseTest::TearDown(void)
{
    // Observers are stored in a process-wide static registry; unregister the
    // test observer so that it never leaks into other test cases.
    if (testObserver_ != nullptr) {
        WantParams::UnregisterDeserializationObserver(testObserver_);
        testObserver_ = nullptr;
    }
}

/**
 * @tc.number: AaFwk_WantParams_DeserializationObserver_0100
 * @tc.name: RegisterDeserializationObserver
 * @tc.desc: a registered observer is invoked after ReadFromParcel and can strip a param.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_DeserializationObserver_0100, Function | MediumTest | Level1)
{
    const std::string keyStr = "TestFilterKey";
    wantParamsIn_->SetParam(keyStr, String::Box("value"));
    testObserver_ = std::make_shared<TestDeserializationObserver>(keyStr);
    WantParams::RegisterDeserializationObserver(testObserver_);

    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> out(WantParams::Unmarshalling(in));
    ASSERT_NE(out, nullptr);
    EXPECT_FALSE(out->HasParam(keyStr));
}

/**
 * @tc.number: AaFwk_WantParams_DeserializationObserver_0200
 * @tc.name: UnregisterDeserializationObserver
 * @tc.desc: an unregistered observer no longer runs on Unmarshalling.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_DeserializationObserver_0200, Function | MediumTest | Level1)
{
    const std::string keyStr = "TestFilterKey";
    wantParamsIn_->SetParam(keyStr, String::Box("value"));
    testObserver_ = std::make_shared<TestDeserializationObserver>(keyStr);
    WantParams::RegisterDeserializationObserver(testObserver_);
    WantParams::UnregisterDeserializationObserver(testObserver_);
    testObserver_ = nullptr;

    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> out(WantParams::Unmarshalling(in));
    ASSERT_NE(out, nullptr);
    EXPECT_TRUE(out->HasParam(keyStr));
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0100
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling WantParams, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0100, Function | MediumTest | Level1)
{
    std::string keyStr = "12345667";
    std::string valueStr = "sdasdfdsffdgfdg";
    wantParamsIn_->SetParam(keyStr, String::Box(valueStr));

    Parcel in;
    if (wantParamsOut_ != nullptr) {
        wantParamsIn_->Marshalling(in);
        std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
        EXPECT_EQ(valueStr, String::Unbox(IString::Query(wantParamsOut_->GetParam(keyStr))));
    }
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0200
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling WantParams, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0200, Function | MediumTest | Level1)
{
    std::string keyStr = "12345667";
    bool valueBool = true;
    wantParamsIn_->SetParam(keyStr, Boolean::Box(valueBool));

    Parcel in;
    if (wantParamsOut_ != nullptr) {
        wantParamsIn_->Marshalling(in);
        std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
        EXPECT_EQ(valueBool, Boolean::Unbox(IBoolean::Query(wantParamsOut_->GetParam(keyStr))));
    }
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0300
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling WantParams, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0300, Function | MediumTest | Level1)
{
    std::string keyStr = "12345667";
    int valueInteger = 12345;
    wantParamsIn_->SetParam(keyStr, Integer::Box(valueInteger));
    int right = Integer::Unbox(IInteger::Query(wantParamsIn_->GetParam(keyStr)));

    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
    if (wantParamsOut_ != nullptr) {
        right = Integer::Unbox(IInteger::Query(wantParamsOut_->GetParam(keyStr)));
        EXPECT_EQ(valueInteger, right);

        wantParamsOut_ = nullptr;
    }
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0400
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling WantParams, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0400, Function | MediumTest | Level1)
{
    std::string keyStr = "12345667";
    long valueLong = 1234567;
    wantParamsIn_->SetParam(keyStr, Long::Box(valueLong));

    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
    long retLong = Long::Unbox(ILong::Query(wantParamsOut_->GetParam(keyStr)));
    EXPECT_EQ(retLong, valueLong);
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0500
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling nested WantParams inside array, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0500, Function | MediumTest | Level1)
{
    sptr<AAFwk::IArray> ao = new (std::nothrow) AAFwk::Array(2, AAFwk::g_IID_IWantParams);
    for (size_t i = 0; i < 2; i++) {
        WantParams wp;
        wp.SetParam("hello", String::Box("World"));
        ao->Set(i, AAFwk::WantParamWrapper::Box(wp));
    }
    WantParams l1;
    l1.SetParam("l1", ao);
    WantParams l2;
    l2.SetParam("l2", AAFwk::WantParamWrapper::Box(l1));
    wantParamsIn_->SetParam("l3",  AAFwk::WantParamWrapper::Box(l2));
    wantParamsIn_->DumpInfo(0);

    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
    wantParamsOut_->DumpInfo(0);

    WantParams l2Out = WantParamWrapper::Unbox(IWantParams::Query(wantParamsOut_->GetParam("l3")));
    WantParams l1Out = WantParamWrapper::Unbox(IWantParams::Query(l2Out.GetParam("l2")));

    IArray *aoOut = IArray::Query(l1Out.GetParam("l1"));
    long size;
    aoOut->GetLength(size);
    EXPECT_EQ(size, 2);
    sptr<IInterface> ww0;
    sptr<IInterface> ww1;
    aoOut->Get(0, ww0);
    aoOut->Get(1, ww1);

    WantParams wp0 = WantParamWrapper::Unbox(static_cast<IWantParams *>(ww0->Query(g_IID_IWantParams)));
    WantParams wp1 = WantParamWrapper::Unbox(static_cast<IWantParams *>(ww1->Query(g_IID_IWantParams)));

    std::string hello0(String::Unbox(IString::Query(wp0.GetParam("hello"))));
    EXPECT_EQ(hello0, "World");
    std::string hello1(String::Unbox(IString::Query(wp1.GetParam("hello"))));
    EXPECT_EQ(hello1, "World");
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0600
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling nested WantParams, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0600, Function | MediumTest | Level1)
{
    WantParams wp;

    wp.SetParam("hello", String::Box("World"));
    wp.SetParam("welcome", String::Box("NY"));

    WantParams l1;
    l1.SetParam("l1",  AAFwk::WantParamWrapper::Box(wp));
    wantParamsIn_->SetParam("l2",  AAFwk::WantParamWrapper::Box(l1));
    wantParamsIn_->DumpInfo(0);
    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
    wantParamsOut_->DumpInfo(0);
    WantParams l1Out = WantParamWrapper::Unbox(IWantParams::Query(wantParamsOut_->GetParam("l2")));
    WantParams wpOut = WantParamWrapper::Unbox(IWantParams::Query(l1.GetParam("l1")));
    std::string hello(String::Unbox(IString::Query(wpOut.GetParam("hello"))));
    EXPECT_EQ(hello, "World");
    std::string welcome(String::Unbox(IString::Query(wpOut.GetParam("welcome"))));
    EXPECT_EQ(welcome, "NY");
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0700
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: marshalling array, and then check result.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0700, Function | MediumTest | Level1)
{
    sptr<AAFwk::IArray> ao = new (std::nothrow) AAFwk::Array(2, AAFwk::g_IID_IString);

    std::string valueStr0 = "TestValue0";
    ao->Set(0, String::Box(valueStr0));
    std::string valueStr1 = "TestValue1";
    ao->Set(1, String::Box(valueStr1));

    WantParams l1;
    l1.SetParam("l1", ao);
    wantParamsIn_->SetParam("l2",  AAFwk::WantParamWrapper::Box(l1));
    wantParamsIn_->DumpInfo(0);

    Parcel in;
    wantParamsIn_->Marshalling(in);
    std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
    wantParamsOut_->DumpInfo(0);

    WantParams l1Out = WantParamWrapper::Unbox(IWantParams::Query(wantParamsOut_->GetParam("l2")));
    IArray *aoOut = IArray::Query(l1Out.GetParam("l1"));

    long size;
    aoOut->GetLength(size);
    EXPECT_EQ(size, 2);
    sptr<IInterface> str0;
    sptr<IInterface> str1;
    aoOut->Get(0, str0);
    aoOut->Get(1, str1);

    EXPECT_EQ(valueStr0, String::Unbox(IString::Query(str0)));
    EXPECT_EQ(valueStr1, String::Unbox(IString::Query(str1)));
}
/**
 * @brief Helper function to generate a wantParam with desired nested depth.
 * @param depth the desired depth.
 */
WantParams MaliciousRecursionGenerator(int depth)
{
    WantParams wp;
    if (depth <= 1) {
        wp.SetParam("hello", String::Box("World"));
        wp.SetParam("welcome", String::Box("NY"));
        return wp;
    } else {
        wp.SetParam(std::to_string(depth), AAFwk::WantParamWrapper::Box(MaliciousRecursionGenerator(depth-1)));
    }
    return wp;
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0800
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: Test within the recursion depth limits when marshalling with nested wantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0800, Function | MediumTest | Level1)
{
    WantParams wp = MaliciousRecursionGenerator(98);
    wantParamsIn_->SetParam("l99",  AAFwk::WantParamWrapper::Box(wp));
    Parcel in;
    EXPECT_EQ(wantParamsIn_->Marshalling(in), true);
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_0900
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: Test exceeding the recursion depth limits when marshalling with nested wantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_0900, Function | MediumTest | Level1)
{
    WantParams wp = MaliciousRecursionGenerator(99);
    wantParamsIn_->SetParam("l100",  AAFwk::WantParamWrapper::Box(wp));
    Parcel in;
    EXPECT_EQ(wantParamsIn_->Marshalling(in), false);
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_1000
 * @tc.name: Marshalling/Unmarshalling
 * @tc.desc: Test exceeding the recursion depth limits when marshalling with nested wantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_1000, Function | MediumTest | Level1)
{
    WantParams wp = MaliciousRecursionGenerator(100);
    wantParamsIn_->SetParam("l101",  AAFwk::WantParamWrapper::Box(wp));
    Parcel in;
    EXPECT_EQ(wantParamsIn_->Marshalling(in), false);
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_1100
 * @tc.name: DeepCopy
 * @tc.desc: Test copy constructor of wantParam uses DeepCopy.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_1100, Function | MediumTest | Level1)
{
    WantParams wp = MaliciousRecursionGenerator(0);
    sptr<IWantParams> wrapper = AAFwk::WantParamWrapper::Box(wp);
    WantParams wp2;
    wp2.SetParam("l1",  wrapper);
    // DeepCopy
    WantParams wp3(wp2);
    // The wrapper ptr should not be the same.
    EXPECT_NE(wp3.GetParam("l1"), wp2.GetParam("l1"));
    // checks if inner values remain the same, wp1 should contain the values in wp
    WantParams wp1 = WantParamWrapper::Unbox(IWantParams::Query(wp3.GetParam("l1")));
    EXPECT_EQ(String::Unbox(IString::Query(wp1.GetParam("hello"))), "World");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0100
 * @tc.name: GetStringByType
 * @tc.desc: Test get string with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0100, Function | MediumTest | Level1)
{
    WantParams wp = MaliciousRecursionGenerator(0);
    sptr<IWantParams> wrapper = AAFwk::WantParamWrapper::Box(wp);
    std::string value = WantParams::GetStringByType(wp.GetParam("l1"), WantParams::VALUE_TYPE_NULL);
    EXPECT_EQ(value, "");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0200
 * @tc.name: GetStringByType
 * @tc.desc: Test get bool with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0200, Function | MediumTest | Level1)
{
    const std::string value = "true";
    sptr<IInterface> boolObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BOOLEAN, value);
    std::string stringVal = WantParams::GetStringByType(boolObj, WantParams::VALUE_TYPE_BOOLEAN);
    EXPECT_EQ(stringVal, "true");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0300
 * @tc.name: GetStringByType
 * @tc.desc: Test get string with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0300, Function | MediumTest | Level1)
{
    const std::string value = "string";
    sptr<IInterface> stringObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_STRING, value);
    std::string stringVal = WantParams::GetStringByType(stringObj, WantParams::VALUE_TYPE_STRING);
    EXPECT_EQ(stringVal, "string");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0400
 * @tc.name: GetStringByType
 * @tc.desc: Test get byte with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0400, Function | MediumTest | Level1)
{
    const std::string value = std::to_string(TEST_BYTE_VALUE);
    sptr<IInterface> byteObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BYTE, value);
    std::string byteVal = WantParams::GetStringByType(byteObj, WantParams::VALUE_TYPE_BYTE);
    EXPECT_EQ(byteVal, value);
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0500
 * @tc.name: GetStringByType
 * @tc.desc: Test get char with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0500, Function | MediumTest | Level1)
{
    const std::string value = "I";
    sptr<IInterface> charObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_CHAR, value);
    std::string charVal = WantParams::GetStringByType(charObj, WantParams::VALUE_TYPE_CHAR);
    EXPECT_EQ(charVal, "I");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0600
 * @tc.name: GetStringByType
 * @tc.desc: Test get short with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0600, Function | MediumTest | Level1)
{
    const std::string value = "123";
    sptr<IInterface> shortObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_SHORT, value);
    std::string shortVal = WantParams::GetStringByType(shortObj, WantParams::VALUE_TYPE_SHORT);
    EXPECT_EQ(shortVal, "123");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0700
 * @tc.name: GetStringByType
 * @tc.desc: Test get int with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0700, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> intObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_INT, value);
    std::string intVal = WantParams::GetStringByType(intObj, WantParams::VALUE_TYPE_INT);
    EXPECT_EQ(intVal, "-1");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0800
 * @tc.name: GetStringByType
 * @tc.desc: Test get long with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0800, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> longObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_LONG, value);
    std::string longVal = WantParams::GetStringByType(longObj, WantParams::VALUE_TYPE_LONG);
    EXPECT_EQ(longVal, "-1");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_0900
 * @tc.name: GetStringByType
 * @tc.desc: Test get float with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_0900, Function | MediumTest | Level1)
{
    const std::string value = "-1.0004";
    sptr<IInterface> floatObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_FLOAT, value);
    std::string floatVal = WantParams::GetStringByType(floatObj, WantParams::VALUE_TYPE_FLOAT);
    EXPECT_EQ(floatVal, "-1.000400");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_1000
 * @tc.name: GetStringByType
 * @tc.desc: Test get float with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_1000, Function | MediumTest | Level1)
{
    const std::string value = "-1.00000004";
    sptr<IInterface> doubleObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_DOUBLE, value);
    std::string doubleVal = WantParams::GetStringByType(doubleObj, WantParams::VALUE_TYPE_DOUBLE);
    EXPECT_EQ(doubleVal, "-1.000000");
}

/**
 * @tc.number: AaFwk_WantParams_GetStringByType_1100
 * @tc.name: GetStringByType
 * @tc.desc: Test get float with invalid type in the WantParam.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringByType_1100, Function | MediumTest | Level1)
{
    const std::string value = "I5{2,3,5,7,11}";
    sptr<IInterface> arrayObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    std::string arrayVal = WantParams::GetStringByType(arrayObj, WantParams::VALUE_TYPE_ARRAY);
    EXPECT_EQ(arrayVal, "I5{2,3,5,7,11}");
}

/**
 * @tc.number: AaFwk_WantParams_NewArrayData_0100
 * @tc.name: NewArrayData
 * @tc.desc: Test NewArrayData with invalid sptr<IArray> parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_NewArrayData_0100, Function | MediumTest | Level1)
{
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(0, AAFwk::g_IID_IWantParams);
    WantParams wp;
    wp.SetParam("param1", array);
    IArray *iarray = IArray::Query(array);
    sptr<IArray> destAO = nullptr;
    bool result = wp.NewArrayData(iarray, destAO);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0100
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with invalid parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0100, Function | MediumTest | Level1)
{
    int type = WantParams::GetDataType(nullptr);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_NULL);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0200
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with bool parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0200, Function | MediumTest | Level1)
{
    const std::string value = "true";
    sptr<IInterface> boolObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BOOLEAN, value);
    int type = WantParams::GetDataType(boolObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_BOOLEAN);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0300
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with byte parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0300, Function | MediumTest | Level1)
{
    const std::string value = std::to_string(TEST_BYTE_VALUE);
    sptr<IInterface> byteObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BYTE, value);
    int type = WantParams::GetDataType(byteObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_BYTE);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0400
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with char parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0400, Function | MediumTest | Level1)
{
    const std::string value = "I";
    sptr<IInterface> charObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_CHAR, value);
    int type = WantParams::GetDataType(charObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_CHAR);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0500
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with short parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0500, Function | MediumTest | Level1)
{
    const std::string value = "123";
    sptr<IInterface> shortObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_SHORT, value);
    int type = WantParams::GetDataType(shortObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_SHORT);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0600
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with int parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0600, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> intObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_INT, value);
    int type = WantParams::GetDataType(intObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_INT);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0700
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with long parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0700, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> longObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_LONG, "-1");
    int type = WantParams::GetDataType(longObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_LONG);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0800
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with float parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0800, Function | MediumTest | Level1)
{
    const std::string value = "-1.0004";
    sptr<IInterface> floatObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_FLOAT, "-1.0004");
    int type = WantParams::GetDataType(floatObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_FLOAT);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_0900
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with double parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_0900, Function | MediumTest | Level1)
{
    const std::string value = "-1.00000004";
    sptr<IInterface> doubleObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_DOUBLE, "-1.00000004");
    int type = WantParams::GetDataType(doubleObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_DOUBLE);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_1000
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with string parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_1000, Function | MediumTest | Level1)
{
    const std::string value = "hello";
    sptr<IInterface> stringObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_STRING, "hello");
    int type = WantParams::GetDataType(stringObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_STRING);
}

/**
 * @tc.number: AaFwk_WantParams_GetDataType_1100
 * @tc.name: GetDataType
 * @tc.desc: Test GetDataType with array parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetDataType_1100, Function | MediumTest | Level1)
{
    const std::string value = "I5{2,3,5,7,11}";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    int type = WantParams::GetDataType(interfaceObj);
    EXPECT_EQ(type, WantParams::VALUE_TYPE_ARRAY);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0100
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with boolean type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0100, Function | MediumTest | Level1)
{
    const std::string value = "true";
    sptr<IInterface> boolObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BOOLEAN, value);
    EXPECT_TRUE(Boolean::Unbox(IBoolean::Query(boolObj)));
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0200
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with byte type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0200, Function | MediumTest | Level1)
{
    const std::string value = std::to_string(TEST_BYTE_VALUE);
    sptr<IInterface> byteObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BYTE, value);
    EXPECT_EQ(Byte::Unbox(IByte::Query(byteObj)), static_cast<byte>(TEST_BYTE_VALUE));
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0300
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with char type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0300, Function | MediumTest | Level1)
{
    const std::string value = "I";
    sptr<IInterface> charObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_CHAR, value);
    EXPECT_EQ(Char::Unbox(IChar::Query(charObj)), 'I');
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0400
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with short type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0400, Function | MediumTest | Level1)
{
    const std::string value = "123";
    sptr<IInterface> shortObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_SHORT, value);
    EXPECT_EQ(Short::Unbox(IShort::Query(shortObj)), 123);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0500
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with integer type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0500, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> intObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_INT, value);
    EXPECT_EQ(Integer::Unbox(IInteger::Query(intObj)), -1);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0600
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with long type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0600, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> longObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_LONG, "-1");
    EXPECT_EQ(Long::Unbox(ILong::Query(longObj)), -1);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0700
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with float type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0700, Function | MediumTest | Level1)
{
    const std::string value = "-1.0004";
    sptr<IInterface> floatObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_FLOAT, "-1.0004");
    EXPECT_FLOAT_EQ(Float::Unbox(IFloat::Query(floatObj)), -1.0004);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0800
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with double type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0800, Function | MediumTest | Level1)
{
    const std::string value = "-1.00000004";
    sptr<IInterface> doubleObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_DOUBLE, "-1.00000004");
    EXPECT_DOUBLE_EQ(Double::Unbox(IDouble::Query(doubleObj)), -1.00000004);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_0900
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with string type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_0900, Function | MediumTest | Level1)
{
    const std::string value = "hello";
    sptr<IInterface> stringObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_STRING, "hello");
    EXPECT_EQ(String::Unbox(IString::Query(stringObj)), std::string("hello"));
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_1000
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with array type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_1000, Function | MediumTest | Level1)
{
    const std::string value = "I5{2,3,5,7,11}";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    Array* arrayObj = static_cast<Array *>(IArray::Query(interfaceObj));
    sptr<IInterface> valueObj;
    arrayObj->Get(0, valueObj);
    EXPECT_EQ(Integer::Unbox(IInteger::Query(valueObj)), 2);
    arrayObj->Get(1, valueObj);
    EXPECT_EQ(Integer::Unbox(IInteger::Query(valueObj)), 3);
    arrayObj->Get(2, valueObj);
    EXPECT_EQ(Integer::Unbox(IInteger::Query(valueObj)), 5);
    arrayObj->Get(3, valueObj);
    EXPECT_EQ(Integer::Unbox(IInteger::Query(valueObj)), 7);
    arrayObj->Get(4, valueObj);
    EXPECT_EQ(Integer::Unbox(IInteger::Query(valueObj)), 11);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_1100
 * @tc.name: GetInterfaceByType
 * @tc.desc: Test GetInterfaceByType with invalid type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_1100, Function | MediumTest | Level1)
{
    const std::string value = "123";
    sptr<IInterface> arrayObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_NULL, value);
    EXPECT_EQ(arrayObj, nullptr);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0100
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with bool type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0100, Function | MediumTest | Level1)
{
    const std::string value = "true";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BOOLEAN, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_BOOLEAN);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0200
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with byte type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0200, Function | MediumTest | Level1)
{
    const std::string value = std::to_string(TEST_BYTE_VALUE);
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_BYTE, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_BYTE);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0300
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with char type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0300, Function | MediumTest | Level1)
{
    const std::string value = "I";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_CHAR, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_CHAR);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0400
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with short type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0400, Function | MediumTest | Level1)
{
    const std::string value = "123";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_SHORT, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_SHORT);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0500
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with integer type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0500, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_INT, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_INT);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0600
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with long type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0600, Function | MediumTest | Level1)
{
    const std::string value = "-1";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_LONG, "-1");
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_LONG);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0700
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with float type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0700, Function | MediumTest | Level1)
{
    const std::string value = "-1.0004";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_FLOAT, "-1.0004");
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_FLOAT);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0800
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with double type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0800, Function | MediumTest | Level1)
{
    const std::string value = "-1.00000004";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_DOUBLE, "-1.00000004");
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_DOUBLE);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_0900
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with string type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_0900, Function | MediumTest | Level1)
{
    const std::string value = "hello";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_STRING, "hello");
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_STRING);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_1000
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with array type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_1000, Function | MediumTest | Level1)
{
    const std::string value = "I5{2,3,5,7,11}";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, WantParams::VALUE_TYPE_ARRAY);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_1002
 * @tc.name: CompareInterface
 * @tc.desc: Test CompareInterface with array type.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_1002, Function | MediumTest | Level1)
{
    const std::string value = "I5{2,3,5,7,11}";
    sptr<IInterface> interfaceObj = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    bool result = WantParams::CompareInterface(interfaceObj, interfaceObj, 102);
    EXPECT_TRUE(result);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_InvalidArray_0100
 * @tc.name: GetInterfaceByType
 * @tc.desc: Verify GetInterfaceByType returns nullptr when array parsing fails
 *           due to an invalid element that ParseElement rejects.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_InvalidArray_0100, Function | MediumTest | Level1)
{
    // "Z3{true,maybe,false}" — "maybe" is not a valid Boolean.
    // Boolean::Parse("maybe") returns nullptr, ParseElement detects this,
    // ParseBoolean returns nullptr, Array::Parse returns nullptr.
    const std::string value = "Z3{true,maybe,false}";
    sptr<IInterface> result = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    EXPECT_TRUE(result == nullptr);
}

/**
 * @tc.number: AaFwk_WantParams_GetInterfaceByType_InvalidArray_0200
 * @tc.name: GetInterfaceByType
 * @tc.desc: Verify GetInterfaceByType returns nullptr for an integer array
 *           containing a non-integer element.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetInterfaceByType_InvalidArray_0200, Function | MediumTest | Level1)
{
    // "I3{2,abc,4}" — "abc" is not a valid integer.
    const std::string value = "I3{2,abc,4}";
    sptr<IInterface> result = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    EXPECT_TRUE(result == nullptr);
}

/**
 * @tc.number: AaFwk_WantParams_CompareInterface_InvalidArray_0100
 * @tc.name: CompareInterface
 * @tc.desc: Verify CompareInterface returns false when both interfaces are nullptr
 *           (GetInterfaceByType returns nullptr for invalid array, type checks fail).
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_CompareInterface_InvalidArray_0100, Function | MediumTest | Level1)
{
    // Both elements fail to parse → both are nullptr → GetDataType returns VALUE_TYPE_NULL
    // VALUE_TYPE_NULL != VALUE_TYPE_ARRAY → CompareInterface returns false
    const std::string value = "Z3{true,maybe,false}";
    sptr<IInterface> iObj1 = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    sptr<IInterface> iObj2 = WantParams::GetInterfaceByType(WantParams::VALUE_TYPE_ARRAY, value);
    bool result = WantParams::CompareInterface(iObj1, iObj2, WantParams::VALUE_TYPE_ARRAY);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelString_0100
 * @tc.name: WriteArrayToParcelString
 * @tc.desc: Test WriteArrayToParcelString string content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelString_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelString(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelBool_0100
 * @tc.name: WriteArrayToParcelBool
 * @tc.desc: Test WriteArrayToParcelBool bool content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelBool_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelBool(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelByte_0100
 * @tc.name: WriteArrayToParcelByte
 * @tc.desc: Test WriteArrayToParcelByte byte content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelByte_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelByte(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelChar_0100
 * @tc.name: WriteArrayToParcelChar
 * @tc.desc: Test WriteArrayToParcelChar char content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelChar_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelChar(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelShort_0100
 * @tc.name: WriteArrayToParcelShort
 * @tc.desc: Test WriteArrayToParcelShort short content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelShort_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelShort(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelInt_0100
 * @tc.name: WriteArrayToParcelInt
 * @tc.desc: Test WriteArrayToParcelInt int content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelInt_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelInt(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelLong_0100
 * @tc.name: WriteArrayToParcelLong
 * @tc.desc: Test WriteArrayToParcelLong long content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelLong_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelLong(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelFloat_0100
 * @tc.name: WriteArrayToParcelFloat
 * @tc.desc: Test WriteArrayToParcelFloat float content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelFloat_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelFloat(parcel, nullptr);
    EXPECT_FALSE(result);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelDouble_0100
 * @tc.name: WriteArrayToParcelDouble
 * @tc.desc: Test WriteArrayToParcelDouble double content.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelDouble_0100, Function | MediumTest | Level1)
{
    Parcel parcel;
    WantParams wp;
    bool result = wp.WriteArrayToParcelDouble(parcel, nullptr);
    EXPECT_FALSE(result);
}

class UnsupportedDataTest : public testing::Test {
public:
    UnsupportedDataTest()
    {}
    ~UnsupportedDataTest()
    {
    }
    static void SetUpTestCase(void);
    static void TearDownTestCase(void);
    void SetUp();
    void TearDown();

    std::shared_ptr<UnsupportedData> unsupportedData_ = nullptr;
};

void UnsupportedDataTest::SetUpTestCase(void)
{}

void UnsupportedDataTest::TearDownTestCase(void)
{}

void UnsupportedDataTest::SetUp(void)
{
    unsupportedData_ = std::make_shared<UnsupportedData>();
}

void UnsupportedDataTest::TearDown(void)
{
}

/**
 * @tc.number: AaFwk_WantParams_GetStringParam_1000
 * @tc.name: GetStringParam
 * @tc.desc: Test GetStringParam.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetStringParam_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    std::string key = "";
    std::string result = wantParams.GetStringParam(key);
    EXPECT_EQ(result, "");
}

/**
 * @tc.number: AaFwk_WantParams_WriteToParcelFD_1000
 * @tc.name: WriteToParcelFD
 * @tc.desc: Test WriteToParcelFD.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteToParcelFD_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    WantParams value;
    bool result = wantParams.WriteToParcelFD(parcel, "fd", value);
    EXPECT_EQ(result, false);
}

/**
 * @tc.number: AaFwk_WantParams_WriteToParcelRemoteObject_1000
 * @tc.name: WriteToParcelRemoteObject
 * @tc.desc: Test WriteToParcelRemoteObject.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteToParcelRemoteObject_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    WantParams value;
    bool result = wantParams.WriteToParcelRemoteObject(parcel, value);
    EXPECT_EQ(result, false);

    std::string keyStr = "vlan";
    std::string valueStr = "vlan";
    wantParamsIn_->SetParam(keyStr, String::Box(valueStr));
    bool result1 = wantParams.WriteToParcelRemoteObject(parcel, value);
    EXPECT_EQ(result1, false);
}

/**
 * @tc.number: AaFwk_WantParams_WriteArrayToParcelWantParams_1000
 * @tc.name: WriteArrayToParcelWantParams
 * @tc.desc: Test WriteArrayToParcelWantParams.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_WriteArrayToParcelWantParams_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    int depth = 1;
    bool result = wantParams.WriteArrayToParcelWantParams(parcel, nullptr, depth);
    EXPECT_EQ(result, false);
}

/**
 * @tc.number: AaFwk_WantParams_ReadArrayToParcel_1000
 * @tc.name: ReadArrayToParcel
 * @tc.desc: Test ReadArrayToParcel. A non-array type falls into the default branch
 *           and must fail closed instead of returning true without consuming bytes.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ReadArrayToParcel_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    int type = 1;
    sptr<IArray> destAO = nullptr;
    bool result = wantParams.ReadArrayToParcel(parcel, type, destAO, 1);
    EXPECT_EQ(result, false);
}

/**
 * @tc.number: AaFwk_WantParams_ReadFromParcelFD_1000
 * @tc.name: ReadFromParcelFD
 * @tc.desc: Test ReadFromParcelFD.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ReadFromParcelFD_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    std::string key = "this is key";
    bool result = wantParams.ReadFromParcelFD(parcel, key);
    EXPECT_EQ(result, true);
}

/**
 * @tc.number: AaFwk_WantParams_ReadFromParcelRemoteObject_1000
 * @tc.name: ReadFromParcelRemoteObject
 * @tc.desc: Test ReadFromParcelRemoteObject.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ReadFromParcelRemoteObject_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    std::string key = "this is key";
    bool result = wantParams.ReadFromParcelRemoteObject(parcel, key);
    EXPECT_EQ(result, true);
}

/**
 * @tc.number: AaFwk_WantParams_ReadUnsupportedData_1000
 * @tc.name: ReadUnsupportedData
 * @tc.desc: Test ReadUnsupportedData.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ReadUnsupportedData_1000, Function | MediumTest | Level1)
{
    WantParams wantParams;
    Parcel parcel;
    std::string key = "this is key";
    int type = 1;
    bool result = wantParams.ReadUnsupportedData(parcel, key, type);
    EXPECT_EQ(result, false);

    parcel.WriteInt32(-1);
    bool result1 = wantParams.ReadUnsupportedData(parcel, key, type);
    EXPECT_EQ(result1, false);

    int type1 = 50;
    bool result2 = wantParams.ReadFromParcelParam(parcel, key, type1, 1);
    EXPECT_EQ(result2, false);
    UnsupportedData other;
    std::shared_ptr<UnsupportedData> unsupportedData = std::make_shared<UnsupportedData>(other);
}

/**
 * @tc.number: AaFwk_WantParams_GetCachedUnsupportedData_1000
 * @tc.name: GetCachedUnsupportedData
 * @tc.desc: Test GetCachedUnsupportedData.
 * @tc.require: issueI648W6
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_GetCachedUnsupportedData_1000, Function | MediumTest | Level1)
{
    OHOS::AAFwk::WantParams wantParams;
    AAFwk::UnsupportedData data;
    data.key = Str8ToStr16("dataKey2");
    data.type = 2;
    data.size = 1;
    int32_t bufferSize = 256;
    data.buffer = new (std::nothrow) uint8_t[bufferSize];
    std::vector<AAFwk::UnsupportedData> cacheData;
    cacheData.emplace_back(std::move(data));
    wantParams.SetCachedUnsupportedData(cacheData);
    std::vector<AAFwk::UnsupportedData> getCacheData;
    wantParams.GetCachedUnsupportedData(getCacheData);
    EXPECT_EQ(1, getCacheData.size());
    for (auto item : getCacheData) {
        EXPECT_EQ(item.key, Str8ToStr16("dataKey2"));
        EXPECT_EQ(item.type, 2);
        EXPECT_EQ(item.size, 1);
    }
}

/**
 * @tc.number: AaFwk_UnsupportedData_CopyRejectsOutOfRangeSize_1000
 * @tc.name: UnsupportedData copy ctor range check
 * @tc.desc: Out-of-range size (negative or above 100 MB) must yield an empty
 *           copy instead of allocating SIZE_MAX bytes or throwing. Regression
 *           for the size validation added with the nothrow-new fix.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_UnsupportedData_CopyRejectsOutOfRangeSize_1000, Function | MediumTest | Level1)
{
    {
        AAFwk::UnsupportedData src;
        src.size = -1;
        AAFwk::UnsupportedData copy(src);
        EXPECT_EQ(copy.size, 0);
        EXPECT_EQ(copy.type, 0);
        EXPECT_TRUE(copy.key.empty());
        EXPECT_EQ(copy.buffer, nullptr);
    }
    {
        AAFwk::UnsupportedData src;
        src.size = 200 * 1024 * 1024;  // above MAX_UNSUPPORTED_DATA_SIZE (100 MB)
        AAFwk::UnsupportedData copy(src);
        EXPECT_EQ(copy.size, 0);
        EXPECT_EQ(copy.type, 0);
        EXPECT_EQ(copy.buffer, nullptr);
    }
}

/**
 * @tc.number: AaFwk_UnsupportedData_CopyDeepCopiesBuffer_1000
 * @tc.name: UnsupportedData copy ctor deep copy
 * @tc.desc: A valid source must yield an independent deep copy: distinct
 *           buffer allocation, byte-identical contents, and mutations to the
 *           source after the copy must not affect the copy.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_UnsupportedData_CopyDeepCopiesBuffer_1000, Function | MediumTest | Level1)
{
    AAFwk::UnsupportedData src;
    src.key = Str8ToStr16("copyKey");
    src.type = 7;
    src.size = 64;
    src.buffer = new (std::nothrow) uint8_t[src.size];
    ASSERT_NE(src.buffer, nullptr);
    std::fill(src.buffer, src.buffer + src.size, static_cast<uint8_t>(0xAB));

    AAFwk::UnsupportedData copy(src);
    EXPECT_EQ(copy.size, 64);
    EXPECT_EQ(copy.type, 7);
    EXPECT_EQ(copy.key, Str8ToStr16("copyKey"));
    ASSERT_NE(copy.buffer, nullptr);
    EXPECT_NE(copy.buffer, src.buffer);
    EXPECT_EQ(copy.buffer[0], 0xAB);
    EXPECT_EQ(copy.buffer[63], 0xAB);

    std::fill(src.buffer, src.buffer + src.size, static_cast<uint8_t>(0xCD));
    EXPECT_EQ(copy.buffer[0], 0xAB);
    delete[] src.buffer;
    src.buffer = nullptr;
}

/**
 * @tc.number: AaFwk_UnsupportedData_AssignmentRejectsOutOfRangeSize_1000
 * @tc.name: UnsupportedData copy assignment range check
 * @tc.desc: operator= must mirror the copy ctor's size-range rejection. An
 *           oversized source must reset scalars and leave the destination
 *           safe to destruct (~UnsupportedData runs at scope exit).
 */
HWTEST_F(WantParamsBaseTest, AaFwk_UnsupportedData_AssignmentRejectsOutOfRangeSize_1000,
    Function | MediumTest | Level1)
{
    AAFwk::UnsupportedData src;
    src.size = 200 * 1024 * 1024;  // above MAX_UNSUPPORTED_DATA_SIZE (100 MB)
    AAFwk::UnsupportedData dst;
    dst = src;
    EXPECT_EQ(dst.size, 0);
    EXPECT_EQ(dst.type, 0);
    EXPECT_TRUE(dst.key.empty());
}

/**
 * @tc.number: AaFwk_WantParams_DupAllFd_1000
 * @tc.name: DupAllFd
 * @tc.desc: Test DupAllFd.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_DupAllFd_1000, Function | MediumTest | Level1)
{
    std::string keyStr = "FD";
    std::string valueStr = "sdasdfdsffdgfdg";
    WantParams wantParams;
    wantParams.DupAllFd();
    wantParamsIn_->SetParam(keyStr, String::Box(valueStr));
    Parcel in;
    if (wantParamsOut_ != nullptr) {
        wantParamsIn_->Marshalling(in);
        std::shared_ptr<WantParams> wantParamsOut_(WantParams::Unmarshalling(in));
        EXPECT_EQ(valueStr, String::Unbox(IString::Query(wantParamsOut_->GetParam(keyStr))));
    }
}

/**
 * @tc.number: AaFwk_WantParams_ToString_Json_0100
 * @tc.name: ToString
 * @tc.desc: Verify ToString keeps public JSON serialization behavior.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ToString_Json_0100, Function | MediumTest | Level1)
{
    WantParams params;
    params.SetParam("intKey", OHOS::AAFwk::Integer::Box(123));
    params.SetParam("strKey", OHOS::AAFwk::String::Box("OpenHarmony"));
    params.SetParam("boolKey", OHOS::AAFwk::Boolean::Box(true));

    auto jsonObj = nlohmann::json::parse(params.ToString(), nullptr, false);
    ASSERT_FALSE(jsonObj.is_discarded());
    EXPECT_EQ(jsonObj["intKey"], 123);
    EXPECT_EQ(jsonObj["strKey"], "OpenHarmony");
    EXPECT_EQ(jsonObj["boolKey"], true);
}

/**
 * @tc.number: AaFwk_WantParams_ToString_Array_0100
 * @tc.name: ToString
 * @tc.desc: Verify ToString serializes array params.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ToString_Array_0100, Function | MediumTest | Level1)
{
    WantParams params;
    sptr<IArray> ao = new Array(3, g_IID_IString);
    ao->Set(0, OHOS::AAFwk::String::Box("a"));
    ao->Set(1, OHOS::AAFwk::String::Box("b"));
    ao->Set(2, OHOS::AAFwk::String::Box("c"));
    params.SetParam("arrKey", ao);

    auto jsonObj = nlohmann::json::parse(params.ToString(), nullptr, false);
    ASSERT_FALSE(jsonObj.is_discarded());
    ASSERT_TRUE(jsonObj.contains("arrKey"));
    EXPECT_EQ(jsonObj["arrKey"].size(), 3);
    EXPECT_EQ(jsonObj["arrKey"][0], "a");
    EXPECT_EQ(jsonObj["arrKey"][1], "b");
    EXPECT_EQ(jsonObj["arrKey"][2], "c");
}

/**
 * @tc.number: AaFwk_WantParams_ToString_Nested_0100
 * @tc.name: ToString
 * @tc.desc: Verify ToString serializes nested WantParams.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ToString_Nested_0100, Function | MediumTest | Level1)
{
    WantParams inner;
    inner.SetParam("innerKey", OHOS::AAFwk::String::Box("innerValue"));

    WantParams params;
    params.SetParam("nested", AAFwk::WantParamWrapper::Box(inner));

    auto jsonObj = nlohmann::json::parse(params.ToString(), nullptr, false);
    ASSERT_FALSE(jsonObj.is_discarded());
    ASSERT_TRUE(jsonObj.contains("nested"));
    ASSERT_TRUE(jsonObj["nested"].contains("innerKey"));
    EXPECT_EQ(jsonObj["nested"]["innerKey"], "innerValue");
}

/**
 * @tc.number: AaFwk_WantParams_ToString_InvalidUtf8_0100
 * @tc.name: ToString
 * @tc.desc: Verify ToString survives param values that are not valid UTF-8. The value
 *           may come from an untrusted Parcel across processes, so ToString must not
 *           throw on invalid UTF-8 bytes. In the original code, dump() uses the strict
 *           error handler and throws nlohmann::json::type_error (id 316) which, under
 *           -fno-exceptions, terminates the process. After the fix (error_handler_t::
 *           ignore), ToString returns parseable JSON with the bad bytes ignored.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ToString_InvalidUtf8_0100, Function | MediumTest | Level1)
{
    WantParams params;
    std::string invalidUtf8;
    invalidUtf8.push_back(static_cast<char>(0xFF));
    invalidUtf8.push_back(static_cast<char>(0xFE));
    invalidUtf8.push_back(static_cast<char>(0x80));
    params.SetParam("badKey", OHOS::AAFwk::String::Box(invalidUtf8));

    std::string jsonString = params.ToString();
    auto jsonObj = nlohmann::json::parse(jsonString, nullptr, false);
    ASSERT_FALSE(jsonObj.is_discarded());
    ASSERT_TRUE(jsonObj.contains("badKey"));
    EXPECT_TRUE(jsonObj["badKey"].is_string());
}

/**
 * @tc.number: AaFwk_WantParams_ToString_InvalidUtf8_0200
 * @tc.name: ToString
 * @tc.desc: Verify ToString survives invalid UTF-8 bytes embedded inside a longer
 *           string (mixed with valid multi-byte UTF-8). Guards against the same
 *           strict-error-handler throw on dump().
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_ToString_InvalidUtf8_0200, Function | MediumTest | Level1)
{
    WantParams params;
    std::string mixed = "hello";
    mixed.push_back(static_cast<char>(0xE4)); // lead byte of a 3-byte seq
    mixed.push_back(static_cast<char>(0xBD)); // continuation, but sequence truncated
    mixed.push_back(static_cast<char>(0xFF));
    mixed += "world";
    params.SetParam("mixedKey", OHOS::AAFwk::String::Box(mixed));

    std::string jsonString = params.ToString();
    auto jsonObj = nlohmann::json::parse(jsonString, nullptr, false);
    ASSERT_FALSE(jsonObj.is_discarded());
    ASSERT_TRUE(jsonObj.contains("mixedKey"));
    EXPECT_TRUE(jsonObj["mixedKey"].is_string());
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0100
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with simple string parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0100, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    std::string keyStr = "testKey";
    std::string valueStr = "testValue";
    paramsIn.SetParam(keyStr, String::Box(valueStr));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);
    EXPECT_EQ(valueStr, String::Unbox(IString::Query(paramsOut.GetParam(keyStr))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0200
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with nested WantParams.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0200, Function | MediumTest | Level1)
{
    WantParams innerParams;
    innerParams.SetParam("innerKey", String::Box("innerValue"));

    WantParams outerParams;
    outerParams.SetParam("outerKey", WantParamWrapper::Box(innerParams));

    Parcel parcel;
    outerParams.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    WantParams innerOut = WantParamWrapper::Unbox(IWantParams::Query(paramsOut.GetParam("outerKey")));
    EXPECT_EQ("innerValue", String::Unbox(IString::Query(innerOut.GetParam("innerKey"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0300
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with array parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0300, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    sptr<IArray> ao = new (std::nothrow) Array(3, g_IID_IString);
    ao->Set(0, String::Box("value0"));
    ao->Set(1, String::Box("value1"));
    ao->Set(2, String::Box("value2"));
    paramsIn.SetParam("arrayKey", ao);

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    IArray *arrayOut = IArray::Query(paramsOut.GetParam("arrayKey"));
    ASSERT_NE(arrayOut, nullptr);
    long size = 0;
    arrayOut->GetLength(size);
    EXPECT_EQ(size, 3);
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0400
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with empty WantParams.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0400, Function | MediumTest | Level1)
{
    WantParams paramsIn;

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);
    EXPECT_TRUE(paramsOut.IsEmpty());
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0500
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with multiple data types.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0500, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    paramsIn.SetParam("strKey", String::Box("stringValue"));
    paramsIn.SetParam("intKey", Integer::Box(12345));
    paramsIn.SetParam("boolKey", Boolean::Box(true));
    paramsIn.SetParam("doubleKey", Double::Box(3.14159));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    EXPECT_EQ("stringValue", String::Unbox(IString::Query(paramsOut.GetParam("strKey"))));
    EXPECT_EQ(12345, Integer::Unbox(IInteger::Query(paramsOut.GetParam("intKey"))));
    EXPECT_EQ(true, Boolean::Unbox(IBoolean::Query(paramsOut.GetParam("boolKey"))));
    EXPECT_DOUBLE_EQ(3.14159, Double::Unbox(IDouble::Query(paramsOut.GetParam("doubleKey"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0600
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with depth parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0600, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    paramsIn.SetParam("key", String::Box("value"));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel, 5);
    EXPECT_TRUE(result);
    EXPECT_EQ("value", String::Unbox(IString::Query(paramsOut.GetParam("key"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0700
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with nested array of WantParams.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0700, Function | MediumTest | Level1)
{
    sptr<IArray> ao = new (std::nothrow) Array(2, g_IID_IWantParams);
    for (size_t i = 0; i < 2; i++) {
        WantParams wp;
        wp.SetParam("hello", String::Box("World"));
        ao->Set(i, WantParamWrapper::Box(wp));
    }

    WantParams paramsIn;
    paramsIn.SetParam("arrayKey", ao);

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    IArray *arrayOut = IArray::Query(paramsOut.GetParam("arrayKey"));
    ASSERT_NE(arrayOut, nullptr);
    long size = 0;
    arrayOut->GetLength(size);
    EXPECT_EQ(size, 2);
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0800
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with float type parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0800, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    float floatValue = 2.71828f;
    paramsIn.SetParam("floatKey", Float::Box(floatValue));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);
    EXPECT_FLOAT_EQ(floatValue, Float::Unbox(IFloat::Query(paramsOut.GetParam("floatKey"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_0900
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with byte type parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_0900, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    byte byteValue = static_cast<byte>(255);
    paramsIn.SetParam("byteKey", Byte::Box(byteValue));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);
    EXPECT_EQ(byteValue, Byte::Unbox(IByte::Query(paramsOut.GetParam("byteKey"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_1000
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with short type parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_1000, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    short shortValue = 32767;
    paramsIn.SetParam("shortKey", Short::Box(shortValue));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);
    EXPECT_EQ(shortValue, Short::Unbox(IShort::Query(paramsOut.GetParam("shortKey"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_1100
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with char type parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_1100, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    zchar charValue = 'X';
    paramsIn.SetParam("charKey", Char::Box(charValue));

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);
    EXPECT_EQ(charValue, Char::Unbox(IChar::Query(paramsOut.GetParam("charKey"))));
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_1200
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with boolean array parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_1200, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    sptr<IArray> ao = new (std::nothrow) Array(3, g_IID_IBoolean);
    ao->Set(0, Boolean::Box(true));
    ao->Set(1, Boolean::Box(false));
    ao->Set(2, Boolean::Box(true));
    paramsIn.SetParam("boolArrayKey", ao);

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    IArray *arrayOut = IArray::Query(paramsOut.GetParam("boolArrayKey"));
    ASSERT_NE(arrayOut, nullptr);
    long size = 0;
    arrayOut->GetLength(size);
    EXPECT_EQ(size, 3);
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_1300
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with integer array parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_1300, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    sptr<IArray> ao = new (std::nothrow) Array(3, g_IID_IInteger);
    ao->Set(0, Integer::Box(100));
    ao->Set(1, Integer::Box(200));
    ao->Set(2, Integer::Box(300));
    paramsIn.SetParam("intArrayKey", ao);

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    IArray *arrayOut = IArray::Query(paramsOut.GetParam("intArrayKey"));
    ASSERT_NE(arrayOut, nullptr);
    long size = 0;
    arrayOut->GetLength(size);
    EXPECT_EQ(size, 3);
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_1400
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Test PublicReadFromParcel with double array parameter.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_1400, Function | MediumTest | Level1)
{
    WantParams paramsIn;
    sptr<IArray> ao = new (std::nothrow) Array(2, g_IID_IDouble);
    ao->Set(0, Double::Box(1.23));
    ao->Set(1, Double::Box(4.56));
    paramsIn.SetParam("doubleArrayKey", ao);

    Parcel parcel;
    paramsIn.Marshalling(parcel);

    WantParams paramsOut;
    bool result = paramsOut.PublicReadFromParcel(parcel);
    EXPECT_TRUE(result);

    IArray *arrayOut = IArray::Query(paramsOut.GetParam("doubleArrayKey"));
    ASSERT_NE(arrayOut, nullptr);
    long size = 0;
    arrayOut->GetLength(size);
    EXPECT_EQ(size, 2);
}

/**
 * @tc.number: AaFwk_WantParams_PublicReadFromParcel_1500
 * @tc.name: PublicReadFromParcel
 * @tc.desc: Array element with flat fd-marker shape is accepted as plain data for compatibility.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_PublicReadFromParcel_1500, Function | MediumTest | Level1)
{
    WantParams elem;
    elem.SetParam("type", String::Box("FD"));
    elem.SetParam("value", Integer::Box(7));
    sptr<IWantParams> boxed = WantParamWrapper::Box(std::move(elem));
    ASSERT_NE(boxed, nullptr);
    sptr<IArray> ao = new (std::nothrow) Array(1, g_IID_IWantParams);
    ASSERT_NE(ao, nullptr);
    ASSERT_EQ(ao->Set(0, boxed.GetRefPtr()), ERR_OK);
    WantParams paramsIn;
    paramsIn.SetParam("arr", ao.GetRefPtr());

    Parcel parcel;
    EXPECT_TRUE(paramsIn.Marshalling(parcel));

    WantParams paramsOut;
    EXPECT_TRUE(paramsOut.PublicReadFromParcel(parcel));

    IArray *arrayOut = IArray::Query(paramsOut.GetParam("arr"));
    ASSERT_NE(arrayOut, nullptr);
    long outSize = 0;
    arrayOut->GetLength(outSize);
    EXPECT_EQ(outSize, 1);
    sptr<IInterface> item;
    ASSERT_EQ(arrayOut->Get(0, item), ERR_OK);
    ASSERT_NE(item, nullptr);
    IWantParams *elemOut = IWantParams::Query(item);
    ASSERT_NE(elemOut, nullptr);
    WantParams elemParsed = WantParamWrapper::Unbox(elemOut);
    EXPECT_EQ(elemParsed.Size(), 2);
    IString *typeOut = IString::Query(elemParsed.GetParam("type"));
    ASSERT_NE(typeOut, nullptr);
    EXPECT_EQ(String::Unbox(typeOut), "FD");
    IInteger *valueOut = IInteger::Query(elemParsed.GetParam("value"));
    ASSERT_NE(valueOut, nullptr);
    EXPECT_EQ(Integer::Unbox(valueOut), 7);
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_1200
 * @tc.name: UnmarshallingUnknownTypeFailClosed
 * @tc.desc: unknown param type has no length prefix, its value bytes cannot be skipped;
 *           unmarshalling must fail closed instead of desynchronizing the read cursor.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_1200, Function | MediumTest | Level1)
{
    Parcel in;
    in.WriteInt32(2);                          // size
    in.WriteString16(u"first");                // key1
    in.WriteInt32(999);                        // type1: unknown, no length prefix
    in.WriteString16(u"second");               // key2
    in.WriteInt32(WantParams::VALUE_TYPE_INT); // type2
    in.WriteInt32(42);                         // value2

    std::shared_ptr<WantParams> out(WantParams::Unmarshalling(in));
    EXPECT_EQ(out, nullptr);
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_1300
 * @tc.name: MarshallingUnsupportedArrayFailClosed
 * @tc.desc: an array with an unrecognized element type must fail marshalling; writing
 *           nothing for it while size still counts the entry would desync the format.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_1300, Function | MediumTest | Level1)
{
    AAFwk::InterfaceID unknownId = {};
    unknownId.mData1 = 0xFFFFFFFF;
    sptr<AAFwk::IArray> array = new (std::nothrow) AAFwk::Array(0, unknownId);
    ASSERT_NE(array, nullptr);

    WantParams wp;
    wp.SetParam("param1", array);
    Parcel out;
    EXPECT_FALSE(wp.Marshalling(out));
}

/**
 * @tc.number: AaFwk_WantParams_Parcelable_1400
 * @tc.name: UnmarshallingTruncatedKeyFailClosed
 * @tc.desc: a key that cannot be read must abort unmarshalling immediately.
 */
HWTEST_F(WantParamsBaseTest, AaFwk_WantParams_Parcelable_1400, Function | MediumTest | Level1)
{
    Parcel in;
    in.WriteInt32(1);                          // size, but no key/type/value bytes follow

    std::shared_ptr<WantParams> out(WantParams::Unmarshalling(in));
    EXPECT_EQ(out, nullptr);
}
}
}
