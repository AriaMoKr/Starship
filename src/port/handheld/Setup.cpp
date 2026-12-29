// @mobile: makes the game data out of the player's own ROM, on the device. The app asks for it before its first start (SetupActivity.java,
// in a process of its own): there's no window here, and no Ship::Context
#ifdef HANDHELD
#include <jni.h>
#include <spdlog/spdlog.h>
#include <spdlog/sinks/android_sink.h>
#include <spdlog/sinks/base_sink.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "Companion.h"

extern std::unordered_map<std::string, std::string> mGameList; // (GameExtractor.cpp: the known ROMs by their SHA-1)

namespace {

// Reading a ROM gives about 16000 pieces (sf64.o2r of the US version 1.1 holds 16032 files), and each of them a line in the log
constexpr int kPieces = 16000;

class ProgressSink : public spdlog::sinks::base_sink<std::mutex> {
  public:
    ProgressSink(JNIEnv* env, jobject screen) : mEnv(env), mScreen(screen) {
        jclass kind = env->GetObjectClass(screen);
        mTell = env->GetMethodID(kind, "progress", "(I)V");
        env->DeleteLocalRef(kind);
    }

  protected:
    void sink_it_(const spdlog::details::log_msg& line) override {
        const std::string_view words(line.payload.data(), line.payload.size());
        if (!words.starts_with("Processed ")) {
            return;
        }
        const int percent = std::min(99, ++mPieces * 100 / kPieces);
        if ((percent != mPercent) && (mTell != nullptr)) {
            mPercent = percent;
            mEnv->CallVoidMethod(mScreen, mTell, percent);
        }
    }
    void flush_() override {
    }

  private:
    JNIEnv* mEnv; // (everything happens in the thread that asked)
    jobject mScreen;
    jmethodID mTell;
    int mPieces = 0;
    int mPercent = 0;
};

// Copies of a ROM come in three byte orders: as in the cartridge (.z64), with the two bytes of each pair swapped (.v64), or with the
// four bytes of each word turned round (.n64). The first four bytes are the same in every ROM and tell which one it is
bool PutInOrder(std::vector<uint8_t>& rom) {
    if ((rom.size() < 0x1000) || (rom.size() % 4 != 0)) {
        return false;
    }
    const uint32_t first = (rom[0] << 24) | (rom[1] << 16) | (rom[2] << 8) | rom[3];
    switch (first) {
        case 0x80371240:
            return true;
        case 0x37804012:
            for (size_t i = 0; i < rom.size(); i += 2) {
                std::swap(rom[i], rom[i + 1]);
            }
            return true;
        case 0x40123780:
            for (size_t i = 0; i < rom.size(); i += 4) {
                std::swap(rom[i], rom[i + 3]);
                std::swap(rom[i + 1], rom[i + 2]);
            }
            return true;
        default:
            return false;
    }
}

std::string ReadRom(const std::string& path, const std::string& recipes, const std::string& folder) {
    std::vector<uint8_t> rom;
    {
        std::ifstream file(path, std::ios::binary);
        rom.assign(std::istreambuf_iterator<char>(file), {});
    }
    if (!PutInOrder(rom)) {
        return "unknown";
    }
    const auto known = mGameList.find(Companion::CalculateHash(rom));
    if (known == mGameList.end()) {
        return "unknown";
    }
    if (known->second.find("(U)") == std::string::npos) {
        return "region";
    }
    SPDLOG_INFO("Reading {}", known->second);
    Companion::Instance = new Companion(rom, ArchiveType::O2R, false, recipes, folder);
    Companion::Instance->Init(ExportType::Binary);
    // (without the lists nothing is written, and Companion only notes that in the log)
    return std::filesystem::exists(std::filesystem::path(folder) / "sf64.o2r") ? "" : "nothing came out of it";
}

std::string Text(JNIEnv* env, jstring text) {
    const char* words = env->GetStringUTFChars(text, nullptr);
    const std::string copy = (words != nullptr) ? words : "";
    if (words != nullptr) {
        env->ReleaseStringUTFChars(text, words);
    }
    return copy;
}

} // namespace

extern "C" JNIEXPORT jstring JNICALL Java_io_github_ariamokr_starship_mobile_SetupActivity_nativeReadRom(JNIEnv* env, jobject screen,
                                                                                                         jstring rom, jstring recipes,
                                                                                                         jstring folder) {
    auto problems = std::make_shared<spdlog::sinks::android_sink_mt>("Starship");
    problems->set_level(spdlog::level::warn);
    const spdlog::sinks_init_list sinks = { problems, std::make_shared<ProgressSink>(env, screen) };
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("rom", sinks));
    std::string wrong;
    try {
        wrong = ReadRom(Text(env, rom), Text(env, recipes), Text(env, folder));
    } catch (const std::exception& e) {
        wrong = e.what();
    }
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("after", problems)); // (the other one needs this thread)
    return wrong.empty() ? nullptr : env->NewStringUTF(wrong.c_str());
}

#endif
