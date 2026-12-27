#include <jni.h>

#include "AudioEngine.h"

extern "C" {

JNIEXPORT jlong JNICALL
Java_com_singleear_listening_AudioController_nativeCreate(JNIEnv*, jclass) {
    return reinterpret_cast<jlong>(new AudioEngine());
}

JNIEXPORT void JNICALL
Java_com_singleear_listening_AudioController_nativeDestroy(JNIEnv*, jclass, jlong handle) {
    delete reinterpret_cast<AudioEngine*>(handle);
}

JNIEXPORT jboolean JNICALL
Java_com_singleear_listening_AudioController_nativeStart(JNIEnv*, jclass,
                                                        jlong handle, jint preferredChannels) {
    auto* engine = reinterpret_cast<AudioEngine*>(handle);
    return engine != nullptr && engine->start(preferredChannels) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_singleear_listening_AudioController_nativeStop(JNIEnv*, jclass, jlong handle) {
    auto* engine = reinterpret_cast<AudioEngine*>(handle);
    if (engine != nullptr) engine->stop();
}

JNIEXPORT void JNICALL
Java_com_singleear_listening_AudioController_nativeConfigure(
        JNIEnv*, jclass, jlong handle,
        jboolean deafSideLeft, jboolean swapInputChannels,
        jboolean outputToHealthyEarOnly, jfloat noiseReduction,
        jfloat beamStrength, jint beamDelaySamples, jfloat gainDb, jboolean vadGate) {
    auto* engine = reinterpret_cast<AudioEngine*>(handle);
    if (engine == nullptr) return;
    PipelineConfig config;
    config.deafSideLeft = deafSideLeft == JNI_TRUE;
    config.swapInputChannels = swapInputChannels == JNI_TRUE;
    config.outputToHealthyEarOnly = outputToHealthyEarOnly == JNI_TRUE;
    config.noiseReduction = noiseReduction;
    config.beamStrength = beamStrength;
    config.beamDelaySamples = beamDelaySamples;
    config.gainDb = gainDb;
    config.vadGate = vadGate == JNI_TRUE;
    engine->configure(config);
}

JNIEXPORT jfloatArray JNICALL
Java_com_singleear_listening_AudioController_nativeStats(JNIEnv* env, jclass, jlong handle) {
    auto* engine = reinterpret_cast<AudioEngine*>(handle);
    if (engine == nullptr) return nullptr;
    const std::vector<float> s = engine->stats();
    jfloatArray array = env->NewFloatArray(static_cast<jsize>(s.size()));
    if (array != nullptr) {
        env->SetFloatArrayRegion(array, 0, static_cast<jsize>(s.size()), s.data());
    }
    return array;
}

JNIEXPORT jstring JNICALL
Java_com_singleear_listening_AudioController_nativeStatus(JNIEnv* env, jclass, jlong handle) {
    auto* engine = reinterpret_cast<AudioEngine*>(handle);
    if (engine == nullptr) return nullptr;
    return env->NewStringUTF(engine->status().c_str());
}

}  // extern "C"
