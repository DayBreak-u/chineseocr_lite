#ifdef __JNI__
#include <memory>
#include <type_traits>
#include <OcrUtils.h>
#include "OcrResultUtils.h"

namespace {
// Conversion helpers share the native caller's JNI frame. Keep temporary
// references scoped to their last use, including on Java exceptions.
struct LocalRefDeleter {
    JNIEnv *env;
    void operator()(jobject ref) const { env->DeleteLocalRef(ref); }
};

template<typename T>
using LocalRef = std::unique_ptr<typename std::remove_pointer<T>::type, LocalRefDeleter>;
}

OcrResultUtils::OcrResultUtils(JNIEnv *env, OcrResult &ocrResult) {
    jniEnv = env;
    jOcrResult = nullptr;

    LocalRef<jclass> jOcrResultClass(env->FindClass("com/benjaminwan/ocrlibrary/OcrResult"), {env});

    if (!jOcrResultClass) {
        printf("OcrResult class is null\n");
        return;
    }

    jmethodID jOcrResultConstructor = env->GetMethodID(jOcrResultClass.get(), "<init>",
                                                       "(DLjava/util/ArrayList;DLjava/lang/String;)V");
    if (!jOcrResultConstructor) return;

    LocalRef<jobject> textBlocks(getTextBlocks(ocrResult.textBlocks), {env});
    if (!textBlocks) return;
    jdouble dbNetTime = (jdouble) ocrResult.dbNetTime;
    jdouble detectTime = (jdouble) ocrResult.detectTime;
    LocalRef<jstring> jStrRest(env->NewStringUTF(ocrResult.strRes.c_str()), {env});
    if (!jStrRest) return;

    jOcrResult = env->NewObject(jOcrResultClass.get(), jOcrResultConstructor, dbNetTime,
                                textBlocks.get(), detectTime, jStrRest.get());
}

OcrResultUtils::~OcrResultUtils() {
    jniEnv = NULL;
}

jobject OcrResultUtils::getJObject() {
    return jOcrResult;
}

jclass OcrResultUtils::newJListClass() {
    jclass clazz = jniEnv->FindClass("java/util/ArrayList");
    if (clazz == NULL) {
        printf("ArrayList class is null\n");
        return NULL;
    }
    return clazz;
}

jmethodID OcrResultUtils::getListConstructor(jclass clazz) {
    jmethodID constructor = jniEnv->GetMethodID(clazz, "<init>", "()V");
    return constructor;
}

jobject OcrResultUtils::newJPoint(cv::Point &point) {
    LocalRef<jclass> clazz(jniEnv->FindClass("com/benjaminwan/ocrlibrary/Point"), {jniEnv});
    if (!clazz) {
        printf("Point class is null\n");
        return NULL;
    }
    jmethodID constructor = jniEnv->GetMethodID(clazz.get(), "<init>", "(II)V");
    if (!constructor) return nullptr;
    return jniEnv->NewObject(clazz.get(), constructor, point.x, point.y);
}

jobject OcrResultUtils::newJBoxPoint(std::vector<cv::Point> &boxPoint) {
    LocalRef<jclass> jListClass(newJListClass(), {jniEnv});
    if (!jListClass) return nullptr;
    jmethodID jListConstructor = getListConstructor(jListClass.get());
    if (!jListConstructor) return nullptr;
    LocalRef<jobject> jList(jniEnv->NewObject(jListClass.get(), jListConstructor), {jniEnv});
    if (!jList) return nullptr;
    jmethodID jListAdd = jniEnv->GetMethodID(jListClass.get(), "add", "(Ljava/lang/Object;)Z");
    if (!jListAdd) return nullptr;

    for (auto point : boxPoint) {
        LocalRef<jobject> jPoint(newJPoint(point), {jniEnv});
        if (!jPoint) return nullptr;
        jniEnv->CallBooleanMethod(jList.get(), jListAdd, jPoint.get());
        if (jniEnv->ExceptionCheck()) return nullptr;
    }
    return jList.release();
}

jobject OcrResultUtils::getTextBlock(TextBlock &textBlock) {
    LocalRef<jobject> jBoxPint(newJBoxPoint(textBlock.boxPoint), {jniEnv});
    if (!jBoxPint) return nullptr;
    jfloat jBoxScore = (jfloat) textBlock.boxScore;
    jfloat jAngleScore = (jfloat) textBlock.angleScore;
    jdouble jAngleTime = (jdouble) textBlock.angleTime;
    LocalRef<jstring> jText(jniEnv->NewStringUTF(textBlock.text.c_str()), {jniEnv});
    if (!jText) return nullptr;
    LocalRef<jfloatArray> jCharScores(newJScoreArray(textBlock.charScores), {jniEnv});
    if (!jCharScores || jniEnv->ExceptionCheck()) return nullptr;
    jdouble jCrnnTime = (jdouble) textBlock.crnnTime;
    jdouble jBlockTime = (jdouble) textBlock.blockTime;
    LocalRef<jclass> clazz(jniEnv->FindClass("com/benjaminwan/ocrlibrary/TextBlock"), {jniEnv});
    if (!clazz) {
        printf("TextBlock class is null\n");
        return NULL;
    }
    jmethodID constructor = jniEnv->GetMethodID(clazz.get(), "<init>",
                                                "(Ljava/util/ArrayList;FIFDLjava/lang/String;[FDD)V");
    if (!constructor) return nullptr;
    return jniEnv->NewObject(clazz.get(), constructor, jBoxPint.get(), jBoxScore, textBlock.angleIndex,
                             jAngleScore, jAngleTime, jText.get(), jCharScores.get(), jCrnnTime,
                             jBlockTime);
}

jobject OcrResultUtils::getTextBlocks(std::vector<TextBlock> &textBlocks) {
    LocalRef<jclass> jListClass(newJListClass(), {jniEnv});
    if (!jListClass) return nullptr;
    jmethodID jListConstructor = getListConstructor(jListClass.get());
    if (!jListConstructor) return nullptr;
    LocalRef<jobject> jList(jniEnv->NewObject(jListClass.get(), jListConstructor), {jniEnv});
    if (!jList) return nullptr;
    jmethodID jListAdd = jniEnv->GetMethodID(jListClass.get(), "add", "(Ljava/lang/Object;)Z");
    if (!jListAdd) return nullptr;

    for (auto &textBlock : textBlocks) {
        LocalRef<jobject> jTextBlock(getTextBlock(textBlock), {jniEnv});
        if (!jTextBlock) return nullptr;
        jniEnv->CallBooleanMethod(jList.get(), jListAdd, jTextBlock.get());
        if (jniEnv->ExceptionCheck()) return nullptr;
    }
    return jList.release();
}

jfloatArray OcrResultUtils::newJScoreArray(std::vector<float> &scores) {
    jfloatArray jScores = jniEnv->NewFloatArray(scores.size());
    if (jScores && !scores.empty()) {
        jniEnv->SetFloatArrayRegion(jScores, 0, scores.size(), (jfloat *) scores.data());
    }
    return jScores;
}

#endif
